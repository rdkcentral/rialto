# Proposal: Video Frame Capture - client capture core and Framelease

## Why

For GL/Vulkan adapters, raw capture frames exist as interface (IVideoFrame), but nothing concrete implements them. without it, the GL and Vulkan adapters have no frame to import and no way to release the capture slot.

## What Changes

- Add a concrete client `VideoFrame` that implements the public `IVideoFrame` interface and holds the frame metadata (slot, timestamp, backing size, visible region, DRM format and modifier, colour description, DMA-BUF objects and planes).
- Add a `FrameLease` owned by each `VideoFrame`. It releases the capture slot through the release IPC exactly once, either when the frame is destroyed or when `release()` is called first. Release works from any thread and needs no graphics context.
- Add a client capture core that implements `IVideoFrameCapture`:
  - `getCapabilities()` reports the raw capture capabilities, including the admitted slot count.
  - `acquireCurrentFrame()` acquires the current frame over IPC, builds a `VideoFrame` with its lease, and returns the matching `VideoFrameCaptureStatus` (`OK`, `NO_NEW_FRAME`, `NO_FRAME`, `SESSION_NOT_READY`, `NO_RESOURCES`, `FATAL_ERROR`).
- Handle DMA-BUF file descriptors the same way the existing shared-memory path does (`ControlIpc::getSharedMemory()` hands the received raw FD to `SharedMemoryHandle`). The IPC layer passes the received raw FDs to the `VideoFrame`, which takes ownership and closes each one exactly once when the frame is destroyed. The raw `DmaBufObject::fd` that the frame exposes is a borrowed view, valid while the frame is alive. Slot lease and FD lifetime stay separate, and both end with the last reference to the frame.
- Share lease state between the capture core and its frames, so a frame can still release its slot after the capture has been destroyed.
- Implement `IVideoFrameCaptureFactory` so the application can create a capture instance.
- Let the GL and Vulkan adapters keep a `shared_ptr<IVideoFrame>` in their frames. The slot is then released automatically when the last adapted frame is dropped, and the adapters need no release logic of their own.
- The change is additive. It does not alter the public API defined in R4.

## Capabilities

### New Capabilities
- `video-frame-capture-client`: Client-side acquisition of raw capture frames and release of their capture slots.

### Modified Capabilities

None.

## Impact

Affected areas are the Rialto client library (new `VideoFrame`, `FrameLease` and capture core under `media/client/main`, plus its CMake sources) and the client IPC code that sends the acquire and release requests.

Dependencies:
- R4 (RDKEMW-30012): the public `IVideoFrameCapture`, `IVideoFrame` and `IVideoFrameCaptureFactory` headers.
- The acquire and release IPC calls and protos (R1, R4). Unit tests can mock the IPC until the server side (R5, R9, R10) is available.

Out of scope:
- GL/EGL and Vulkan import, and the graphics-resource owners for textures and images (R12, R13).
- Server capture service, pool admission and teardown (R5 to R10).
- Whether the client needs the internal `getPool` IPC call, or can take the slot count from the capture capabilities, is a design question to settle in `design.md`. It is not part of the public API either way.

Required tests: unit tests for exactly-once release (destructor and `release()`), late release after the capture is gone, release from another thread, and each acquire status mapping. Component tests follow once the server side exists.

Ticket: RDKEMW-30019 (R11).
