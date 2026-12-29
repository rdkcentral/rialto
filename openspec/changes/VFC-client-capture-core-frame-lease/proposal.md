# Proposal: Video Frame Capture - client capture core and Framelease

## Why

For GL/Vulkan adapters, raw capture frames exist as interface (IVideoFrame), but nothing concrete implements them. without it, the GL and Vulkan adapters have no frame to import and no way to release the capture slot.

## What Changes

- Add a concrete client `VideoFrame` that implements the public `IVideoFrame` interface and holds the frame metadata (slot, timestamp, backing size, visible region, DRM format and modifier, colour description, DMA-BUF objects and planes).
- Add a `FrameLease` as a member owned by each concrete `VideoFrame`. When the last `std::shared_ptr<IVideoFrame>` is dropped, the `VideoFrame` is destroyed and its lease sends the release IPC exactly once. This is automatic lifetime-based release, not a public `IVideoFrame::release()` API. Release works from any thread and needs no graphics context.
- Create the client capture through `IVideoFrameCaptureFactory::getFactory()->createVideoFrameCapture()` and attach the resulting `std::shared_ptr<IVideoFrameCapture>` to its `MediaSourceVideo` with `attachVideoFrameCapture()`. The existing `attachSource(const std::unique_ptr<MediaSource> &)` signature does not transfer the caller's source ownership; the pipeline retains the capture association separately on success. The client sends only a capture-enabled flag in `AttachSourceRequest`; the C++ capture object is not sent over IPC. The server creates and owns its separate server-side capture object when it receives that flag.
- Bind the client capture to the returned `sourceId` when source attachment succeeds. The source ID is the correlation key for pool readiness and capture operations within the pipeline; the client and server may keep any registry or capture ID mapping internal. A capture may be bound to only one logical source. `MediaSourceVideo::copy()` copies the `shared_ptr`, so internal copies of the same logical source retain the same capture object; this does not create another capture. Copies must not be used to bind that capture to a different source. Removing the source or tearing down the pipeline ends the association, so a separate public detach API is not required.
- Add a client capture core that implements `IVideoFrameCapture`:
  - `getCapabilities()` reports the raw format and size capabilities, slot limits, and admitted slot count.
  - `acquireCurrentFrame()` acquires the current frame over IPC, builds a `VideoFrame` with its lease, and returns the matching `VideoFrameCaptureStatus`.
- Do not add `getPool()` or a pool-readiness notification. The server admits the pool after configured NULL-to-READY. The existing capability response includes `admittedSlots`; the client obtains this count internally to bound downstream import caches without requiring an application capability call. Each acquired frame supplies its own complete layout.
- Treat capture readiness as asynchronous. Query capabilities after existing playback notifications reach PAUSED or PLAYING, or on demand before acquisition when the admitted count is not known. An early server response is `SESSION_NOT_READY`; do not busy-retry it. Until admission succeeds, and after stop/removal, public capability/acquire operations report `SESSION_NOT_READY`. PAUSED/PLAYING are client query opportunities, not server admission milestones.
- Follow the SDD failure timing. The HAL can return `CAPABILITIES_NOT_AVAILABLE_YET` during configured READY setup; R8 retries within its READY budget. Requested HAL-session creation failure during attach fails that RPC; later asynchronous sink/admission failure notifies `PlaybackState::FAILURE`. Runtime capture `FATAL_ERROR` disables capture while older releases remain valid and does not automatically fail otherwise usable playback.
- Transfer each received DMA-BUF FD into an internal RAII owner held by the concrete `VideoFrame`, following the ownership pattern of `ControlIpc::getSharedMemory()` transferring its received FD to `SharedMemoryHandle`. The RAII owner closes the FD exactly once on frame destruction or construction-failure unwinding. `DmaBufObject::fd` remains a borrowed integer view, valid only while the `VideoFrame` is retained; consumers must not close it. This clarifies ownership without changing the R4 field type.
- Share lease state between the capture core and its frames, so a frame can still release its slot after the capture has been destroyed.
- When successful removal, stopping, or pipeline teardown retires capture, reject new acquisition and capability queries as `SESSION_NOT_READY`, but preserve every outstanding frame's original release route. R10 retains the server session until confirmed sink NULL, completed work/FD cleanup, and resolved frame locks. Disconnect or timeout alone never authorizes forced lease release; explicit cleanup must confirm downstream use has ended.
- Let the GL and Vulkan adapters keep a `shared_ptr<IVideoFrame>` in their frames. The raw frame, its lease, and its FDs remain alive while an adapted frame retains that pointer; dropping the last reference to the raw frame triggers lease release and FD closure. The adapters need no slot-release logic of their own.
## Capabilities

### New Capabilities
- `video-frame-capture-client`: Client-side acquisition of raw capture frames and release of their capture slots.

### Modified Capabilities

None.

## Impact

Affected areas are the Rialto client library (the R4 factory and `MediaSourceVideo` attachment flow, new `VideoFrame`, `FrameLease` and capture core under `media/client/main`, plus its CMake sources) and the client IPC code for capability/acquire/release requests. Use existing playback notifications for query opportunities; add no pool-readiness event.

Dependencies:
- R4 (RDKEMW-30012): the unchanged public factory, raw-frame contract, and `MediaSourceVideo::attachVideoFrameCapture()` API. The `DmaBufObject::fd` documentation must state that the concrete raw frame owns/closes the descriptor and consumers borrow it.
- The capability/acquire/release IPC calls and corresponding protos (R1, R4, R9), R6's opt-in field, R8's admitted count, and R10's retained release route. Unit tests can mock IPC until the server-side capture path is available.

Out of scope:
- GL/EGL and Vulkan import, and the graphics-resource owners for textures and images (R12, R13).
- Server capture service, pool admission and teardown (R5 to R10).

Required tests: unit tests for one release submission on final `VideoFrame` destruction, including when the last reference is held by an adapted-frame stand-in; safe late release after source/capture teardown; one-logical-source binding across internal copies; `SESSION_NOT_READY` before admission and after retirement; internal admitted-count discovery without an application query; release from another thread; FD closure and lease rollback on construction failure; and all applicable status mappings. Also test release failure/disconnect diagnostics and no replay of old leases onto a new connection. Component tests follow once the server side exists.

Ticket: RDKEMW-30019 (R11).
