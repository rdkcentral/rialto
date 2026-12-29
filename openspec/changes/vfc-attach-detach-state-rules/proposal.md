# VFC Attach/Detach and State Rules (R6)

## Why

Video frame capture must be explicitly enabled for a video source without changing ordinary playback. Source attachment and removal must preserve the identity and lifetime of that capture so removal cannot admit new frames or invalidate outstanding releases.

## What Changes

- Add `optional bool video_frame_capture = 14 [default = false]` to `AttachSourceRequest`, preserving requests that omit or disable it.
- Accept capture only for video configurations, including Dolby Vision; reject malformed non-video opt-in requests and capture-enabled source switching.
- Create one server capture through the injected R5 factory for an enabled attach, associate it with the assigned source ID, and pass the same object through the internal attach sidecar.
- Fail attachment explicitly if capture creation or synchronous attachment fails; clean up partial state and return no valid source ID.
- Retire the associated capture on successful source removal or pipeline stopping: reject new capability/acquire operations while preserving token-matched release obligations.
- Hand retired captures to the R10 lifetime/late-release mechanism before active routing is discarded. Do not implement a second registry in the IPC module.

## Capabilities

### New Capabilities

- `capture-source-lifecycle`: Defines opt-in attachment, source-scoped capture association, attach failure behavior, and retirement rules.

### Modified Capabilities

None. This checkout has no existing main OpenSpec specifications.

## Impact

Affected areas are `proto/mediapipelinemodule.proto`, `MediaPipelineModuleService`, the `MediaPipelineService` and `MediaPipelineServerInternal` attach/remove/stop paths, and the GStreamer attach sidecar/`StreamInfo` plumbing, with related mocks and unit tests.

R6 depends on the R2 HAL wrapper and R4/R5 capture contracts and factory. R7 consumes the sidecar for sink binding, R8 owns configured-READY admission, R9 owns acquire/release execution, and R10 owns final destruction, disconnect cleanup, and the release-only registry across session destruction. R11 coordinates client-side opt-in serialization. This proposal adds no public capture getter, capture RPC, separate capture service, or pool getter.
