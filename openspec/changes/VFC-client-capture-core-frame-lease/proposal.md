# Proposal: Video Frame Capture - client capture core and Framelease

## Why

For GL/Vulkan adapters, raw capture frames exist as interface (IVideoFrame), but nothing concrete implements them. without it, the GL and Vulkan adapters have no frame to import and no way to release the capture slot.

## What Changes

- Add a concrete client `VideoFrame` that implements the public `IVideoFrame` interface and holds the frame metadata (slot, timestamp, backing size, visible region, DRM format and modifier, colour description, DMA-BUF objects and planes).
- Add a `FrameLease` as a member owned by each concrete `VideoFrame`. When the last `std::shared_ptr<IVideoFrame>` is dropped, the `VideoFrame` is destroyed and its lease sends the release IPC exactly once. This is automatic lifetime-based release, not a public `IVideoFrame::release()` API. Release works from any thread and needs no graphics context.
- Create the client capture through `IVideoFrameCaptureFactory::getFactory()->createVideoFrameCapture()` and attach the resulting `std::shared_ptr<IVideoFrameCapture>` to its `MediaSourceVideo` with `attachVideoFrameCapture()`. `attachSource(std::unique_ptr<MediaSourceVideo>)` transfers ownership of the source and its attached capture to the pipeline. The client sends only a capture-enabled flag in `AttachSourceRequest`; the C++ capture object is not sent over IPC. The server creates and owns its separate server-side capture object when it receives that flag.
- Bind the client capture to the returned `sourceId` when source attachment succeeds. The source ID is the correlation key for pool readiness and capture operations within the pipeline; the client and server may keep any registry or capture ID mapping internal. A capture may be bound to only one logical source. `MediaSourceVideo::copy()` copies the `shared_ptr`, so internal copies of the same logical source retain the same capture object; this does not create another capture. Copies must not be used to bind that capture to a different source. Removing the source or tearing down the pipeline ends the association, so a separate public detach API is not required.
- Add a client capture core that implements `IVideoFrameCapture`:
  - `getCapabilities()` reports the raw format and size capabilities, slot limits, and admitted slot count.
  - `acquireCurrentFrame()` acquires the current frame over IPC, builds a `VideoFrame` with its lease, and returns the matching `VideoFrameCaptureStatus`.
- Keep `getPool()` as an internal client IPC operation, not an application API. HAL `getCapabilities()` reports format/size and minimum/maximum slot limits; Rialto chooses the admitted count and creates the pool after configured PAUSED. `getPool()` returns the admitted pool ID and structural slot layouts; the count of those layouts is the admitted capacity. The client uses this internal result to populate `admittedSlots` and bound its import cache. It does not use the pool template instead of the per-frame description returned by acquisition.
- Treat capture readiness as asynchronous. The server queries the HAL at configured PAUSED, chooses the admitted count, creates the pool, then notifies the client using the source ID. The client then queries capabilities and pool details through internal capture IPC. Until the pool exists, the application-facing `getCapabilities()` and `acquireCurrentFrame()` report `SESSION_NOT_READY`; they continue to report `SESSION_NOT_READY` after the source is stopped or removed.
- Follow the SoC specification's failure behavior. The server-side HAL `getCapabilities()` call returns `SESSION_NOT_READY` before configured PAUSED; Middleware may retry within the configured setup budget. If pool creation fails, partial setup is rolled back, capture writes do not start, and the pipeline returns to NULL. A runtime capture `FATAL_ERROR` disables capture for that session while matching releases for older frames remain valid. The specification does not require `notifyPlaybackError(FAIL)` for a capture-only runtime failure; Rialto maps setup failure to the existing attach/commit result and reports capture operation statuses through the capture API.
- Transfer each received DMA-BUF FD into an internal RAII owner held by the concrete `VideoFrame`, following the ownership pattern of `ControlIpc::getSharedMemory()` transferring its received FD to `SharedMemoryHandle`. The RAII owner closes the FD exactly once on frame destruction or construction-failure unwinding. `DmaBufObject::fd` remains a borrowed integer view, valid only while the `VideoFrame` is retained; consumers must not close it. This clarifies ownership without changing the R4 field type.
- Share lease state between the capture core and its frames, so a frame can still release its slot after the capture has been destroyed.
- When `removeSource()` retires capture, reject new acquisition and capability queries as `SESSION_NOT_READY`, but keep the server-side release path valid for every outstanding frame lease. Retain the server capture session until the sink is at NULL, in-flight operations are complete, and all acquired frame locks are released (or explicitly abandoned after client disconnection).
- Let the GL and Vulkan adapters keep a `shared_ptr<IVideoFrame>` in their frames. The raw frame, its lease, and its FDs remain alive while an adapted frame retains that pointer; dropping the last reference to the raw frame triggers lease release and FD closure. The adapters need no slot-release logic of their own.
## Capabilities

### New Capabilities
- `video-frame-capture-client`: Client-side acquisition of raw capture frames and release of their capture slots.

### Modified Capabilities

None.

## Impact

Affected areas are the Rialto client library (the R4 factory and `MediaSourceVideo` attachment flow, new `VideoFrame`, `FrameLease` and capture core under `media/client/main`, plus its CMake sources) and the client IPC code that sends acquire/release requests and receives pool-readiness notification.

Dependencies:
- R4 (RDKEMW-30012): the unchanged public factory, raw-frame contract, and `MediaSourceVideo::attachVideoFrameCapture()` API. The `DmaBufObject::fd` documentation must state that the concrete raw frame owns/closes the descriptor and consumers borrow it.
- The acquire/release IPC calls, pool-readiness notification, and corresponding protos (R1, R4, R9). Unit tests can mock the IPC until the server-side capture path (R5-R10) is available.

Out of scope:
- GL/EGL and Vulkan import, and the graphics-resource owners for textures and images (R12, R13).
- Server capture service, pool admission and teardown (R5 to R10).

Required tests: unit tests for exactly-once release on `VideoFrame` destruction, including when the last reference is held by an adapted frame; safe late release after source/capture teardown; binding one capture to one logical source while preserving it across internal source copies; `SESSION_NOT_READY` before pool readiness and after source removal; internal `getPool()` slot-count/cache-bound handling; release from another thread; FD closure on frame destruction and construction failure; and acquire/setup status mapping for all applicable `VideoFrameCaptureStatus` values. Component tests follow once the server side exists.

Ticket: RDKEMW-30019 (R11).
