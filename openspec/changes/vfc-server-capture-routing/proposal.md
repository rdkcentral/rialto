# VFC Server Capture Implementation and Routing (R5)

## Why

R4 defines the public capture API and protocol, and R2 provides the HAL capture session wrapper. The server still has no object that implements `IVideoFrameCapture`, no way to find a capture by `(session_id, source_id)`, and no IPC module serving the capture RPCs. R5 adds these without introducing a second capture service or a connection-scoped capture registry.

## What Changes

- Add `IVideoFrameCaptureServerInternal` for server-only operations that are not part of R4: conditional sink-session access, pool admission, retirement, and release handling. No second public `IVideoFrameCapture` is added.
- Add `VideoFrameCaptureServerInternal`, implementing the R4 `IVideoFrameCapture`. It owns the `wrappers::CaptureSessionPtr`, admitted capability/pool state, and per-frame release bookkeeping. It maps `capture::CaptureStatus` to `VideoFrameCaptureStatus` explicitly, without relying on numeric enum equivalence, and reports `SESSION_NOT_READY` before admission.
- Give `VideoFrameCaptureServerInternal` an `IMainThreadFactory` dependency, following `MediaPipelineServerInternal` and `MediaKeysServerInternal`:
  - the constructor obtains `m_mainThread` from the factory, throws `std::runtime_error` if it is null, and stores `m_mainThreadClientId` from `registerClient()`;
  - each public method runs its `...Internal` implementation through `enqueueTaskAndWait(m_mainThreadClientId, task)`, which serializes HAL calls;
  - the destructor releases state and calls `unregisterClient` inside a task.
- Add `IMediaPipelineServerInternal::getCapture(sourceId)` and per-source registration and retirement in `MediaPipelineServerInternal`.
- Add capture routing methods and a retired-release registry to `MediaPipelineService`, keyed by `(session_id, source_id)`. Retired captures stay reachable for release across `destroySession()` until their last lease is released (the retention policy itself is R10).
- Add `IVideoFrameCaptureModuleService` and `VideoFrameCaptureModuleService`, registered through `SessionManagementServer` and the existing IPC factory path. The module is a transport adapter: it delegates `getCapabilities`, `acquireCurrentFrame` and `releaseFrame` to `MediaPipelineService` and owns no capture state.
- Validate client ownership of the session and that the source is an enabled video capture. Report IPC/controller failures separately from `VideoFrameCaptureStatus` results.
- Add CMake, mock and unit-test entries for the new classes.

## Capabilities

### New Capabilities

- `capture-server-routing`: Defines the server capture object, its main-thread execution model, source-scoped lookup and retirement, service routing, and the thin IPC module.

### Modified Capabilities

None. This checkout has no existing main OpenSpec specifications.

## Impact

Affected areas:

- `media/server/main`: `IVideoFrameCaptureServerInternal.h`, `VideoFrameCaptureServerInternal.h/.cpp`, `IMediaPipelineServerInternal.h`, and `MediaPipelineServerInternal`.
- `media/server/service`: `IMediaPipelineService.h` and `MediaPipelineService`.
- `media/server/ipc`: `VideoFrameCaptureModuleService` and the `SessionManagementServer` registration.
- Related build files, mocks and tests.

Dependencies:

- R2 provides the HAL header and session ownership.
- R4 provides the public interface and `videoframecapturemodule.proto`.
- R6 owns attach/detach and the `video_frame_capture` field.
- R7 and R8 own sink wiring and pool admission.
- R9 owns frame serialization, FD handling and token-matched release.
- R10 owns retirement lifetime.

R5 only provides the routing and object skeleton they build on. The proto file is not changed here. No create/destroy capture RPC, `getPool`, extra capture service, or graphics import is added.
