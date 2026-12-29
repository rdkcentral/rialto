## Context

R4 supplies `IVideoFrameCapture` and `videoframecapturemodule.proto`; R2 supplies the HAL `ICaptureSession` wrapper. R5 adds the server object behind that interface and the routing that reaches it. The Rialto server already routes pipeline RPCs through `*ModuleService` -> `MediaPipelineService` -> `MediaPipelineServerInternal`, and runs long-lived server objects on the main thread via `IMainThread`. R5 reuses both.

Constraints from the SDD:

- Capture is found by `(session_id, source_id)`; there are no create/destroy/`getPool` RPCs and no connection-scoped capture registry.
- The IPC module owns no capture state.
- Release must stay routable after source retirement and `destroySession()`.
- R5 supplies the skeleton; R6-R10 fill in attach, admission, serialization and retirement.

## Goals / Non-Goals

**Goals:**

- Implement `VideoFrameCaptureServerInternal` against the R4 public interface, serialized on the main thread.
- Provide source-scoped lookup, registration and retirement in the pipeline.
- Provide capture routing and a retired-release registry in `MediaPipelineService`.
- Provide a thin, registered `VideoFrameCaptureModuleService`.

**Non-Goals:**

- Proto changes (R4) and the `video_frame_capture` attach field (R6).
- Sink wiring and pool admission (R7, R8).
- FD transfer, frame serialization and token-matched release (R9).
- Retirement retention rules (R10).
- Client code (R11-R13).

## Decisions

### D1: Class and interface split

`VideoFrameCaptureServerInternal` implements the public `IVideoFrameCapture` and the new `IVideoFrameCaptureServerInternal`. The internal interface carries only server operations that are not in R4: conditional sink-session access, pool admission, retirement, and release handling. `getCapture(sourceId)` returns the public interface; server components that need the internal operations hold the internal one.

Alternative considered: extending the public interface. Rejected because it would change R4 signatures.

### D2: MainThread dependency

The constructor takes `const std::shared_ptr<IMainThreadFactory> &`, gets `m_mainThread`, throws `std::runtime_error("Failed to get the main thread")` when null, and stores `m_mainThreadClientId = m_mainThread->registerClient()`. Public methods wrap a private `...Internal` method in a task and call `enqueueTaskAndWait(m_mainThreadClientId, task)`. The destructor releases the HAL session and calls `unregisterClient` inside a task, as `MediaKeysServerInternal` does.

This serializes all HAL calls per capture and matches the existing server threading model. Methods must not be called from main-thread tasks, because `enqueueTaskAndWait` would deadlock. R8's worker-path admission therefore calls the internal interface from the GStreamer worker, never from within a main-thread task.

### D3: Status mapping

A single mapping function converts `capture::CaptureStatus` to `VideoFrameCaptureStatus` with an explicit switch and a defined fallback for unknown values. Numeric equivalence is not assumed. Failed calls leave output parameters unchanged.

### D4: Capabilities before admission

`getCapabilities()` returns `SESSION_NOT_READY` until the internal admission operation marks the pool created. After admission it returns the mapped HAL capabilities plus Rialto's `admittedSlots`. R5 provides the state and the check; R8 drives the transition.

### D5: Pipeline registry and routing

`MediaPipelineServerInternal` keeps a map of source ID to capture. It exposes `getCapture(sourceId)`, which returns null for unknown or non-capture sources, and a retire operation that removes the entry and hands the capture to the service. `MediaPipelineService` exposes `getVideoFrameCaptureCapabilities`, `acquireCurrentFrame` and `releaseFrame`, each taking `(session_id, source_id)`. It keeps a retired registry keyed by `(session_id, source_id)` that only `releaseFrame` can reach, so acquisition and capabilities fail after retirement while release still works. R10 defines when retired entries are erased.

### D6: Thin IPC module

`VideoFrameCaptureModuleService` is created through the existing IPC factory, registered in `SessionManagementServer`, and implements the three RPCs by calling `MediaPipelineService`. It checks that the client owns the session, maps service results to controller failures versus status results, and holds no capture pointers.

## Risks / Trade-offs

- [Deadlock if a capture method is called from a main-thread task] -> Document the rule; test that the pipeline and service paths call from IPC threads only.
- [Registry races between retirement and in-flight release] -> Mutate registries under the service's existing locking; release looks up the live registry first, then the retired one.
- [R5 merges before R6-R10, leaving unused paths] -> Interfaces are covered by unit tests with mocks, and nothing is registered with a client-visible effect until attach is enabled.
- [Proto not yet available] -> R5 builds on R4; if R4 is not merged, branch from the R4 contract.

## Migration Plan

Additive. Without R6's attach flag, no capture is created and existing pipelines behave unchanged. Rollback is reverting the module registration.

## Open Questions

- Whether `getCapture` returns the public or internal interface to `MediaPipelineService`, which needs both. The default is to return the internal interface, which derives from the public one.
