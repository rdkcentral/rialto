# Proposal: Video Frame Capture - client capture core and Framelease

## Why

For GL/Vulkan adapters, raw capture frames exist as interface (IVideoFrame), but nothing concrete implements them. without it, the GL and Vulkan adapters have no frame to import and no way to release the capture slot.

## What Changes

- Add a concrete client `VideoFrame` that implements the public `IVideoFrame` interface and holds the frame metadata (slot, timestamp, backing size, visible region, DRM format and modifier, colour description, DMA-BUF objects and planes).
- Add a `FrameLease` as a member owned by each concrete `VideoFrame`. When the last `std::shared_ptr<IVideoFrame>` is dropped, the `VideoFrame` is destroyed and its lease sends the release IPC exactly once. This is automatic lifetime-based release, not a public `IVideoFrame::release()` API. Release works from any thread and needs no graphics context.
- Associate one raw capture with each `MediaSourceVideo`. `MediaSourceVideo::createVideoFrameCapture()` creates and retains the capture object and returns a `std::shared_ptr<IVideoFrameCapture>`; it takes no EGL or Vulkan arguments. `attachSource(std::unique_ptr<MediaSourceVideo>)` transfers ownership of the source and its capture to the pipeline. Removing the source or tearing down the pipeline ends that association, so a separate capture-detach API is not required.
- Add a client capture core that implements `IVideoFrameCapture`:
  - `getCapabilities()` reports the raw capture capabilities, including the admitted slot count.
  - `acquireCurrentFrame()` acquires the current frame over IPC, builds a `VideoFrame` with its lease, and returns the matching `VideoFrameCaptureStatus` (`OK`, `NO_NEW_FRAME`, `NO_FRAME`, `SESSION_NOT_READY`, `NO_RESOURCES`, `FATAL_ERROR`).
- Treat capture readiness as asynchronous. The server configures capture for the attached source and creates/adopts its pool at the agreed commit/configured-PAUSED point. Until the client receives pool-ready notification and has the admitted capabilities, `getCapabilities()` and `acquireCurrentFrame()` report `SESSION_NOT_READY`. They continue to report `SESSION_NOT_READY` after the source is stopped or removed. Capture setup failures are reported through the capture status/notification path; they do not fail playback unless capture is explicitly required by the product contract.
- Handle DMA-BUF file descriptors the same way the existing shared-memory path does (`ControlIpc::getSharedMemory()` hands the received raw FD to `SharedMemoryHandle`). The concrete `VideoFrame` takes ownership of the received FDs and closes them exactly once when it is destroyed; the raw `DmaBufObject::fd` exposed to consumers is borrowed and valid while the frame is retained. The frame owns the slot lease and the FDs, but they have independent cleanup: destruction releases the slot through the lease and closes the FDs.
- Share lease state between the capture core and its frames, so a frame can still release its slot after the capture has been destroyed.
- Let the GL and Vulkan adapters keep a `shared_ptr<IVideoFrame>` in their frames. The raw frame, its lease, and its FDs remain alive while an adapted frame retains that pointer; dropping the last reference to the raw frame triggers lease release and FD closure. The adapters need no slot-release logic of their own.
- Align the R4 public contract with source-owned creation: expose capture creation through `MediaSourceVideo` and remove the separate capture factory/attach API if it is no longer needed. This is a public API adjustment that must be agreed before implementation.

## Capabilities

### New Capabilities
- `video-frame-capture-client`: Client-side acquisition of raw capture frames and release of their capture slots.

### Modified Capabilities

None.

## Impact

Affected areas are the Rialto client library (source-owned capture creation, new `VideoFrame`, `FrameLease` and capture core under `media/client/main`, plus its CMake sources) and the client IPC code that sends acquire/release requests and receives pool-readiness notification.

Dependencies:
- R4 (RDKEMW-30012): the public raw-frame contract and the agreed source-owned capture-creation API. The `DmaBufObject::fd` documentation must state that the concrete raw frame owns/closes the descriptor and consumers borrow it.
- The acquire/release IPC calls, pool-readiness notification, and corresponding protos (R1, R4, R9). Unit tests can mock the IPC until the server-side capture path (R5-R10) is available.

Out of scope:
- GL/EGL and Vulkan import, and the graphics-resource owners for textures and images (R12, R13).
- Server capture service, pool admission and teardown (R5 to R10).
- Whether the client needs the internal `getPool` IPC call, or can take the slot count from the capture capabilities, is a design question to settle in `design.md`. It is not part of the public API either way.

Required tests: unit tests for exactly-once release on `VideoFrame` destruction, including when the last reference is held by an adapted frame; safe late release after source/capture teardown; `SESSION_NOT_READY` before pool readiness and after source removal; release from another thread; FD closure on frame destruction; and each acquire status mapping. Component tests follow once the server side exists.

Ticket: RDKEMW-30019 (R11).
