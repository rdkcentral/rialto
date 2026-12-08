## Why

SoC spec v0.95 and the V1.1 proposal and interim header/proto at platform-architecture-docs commit d1cf732 answer most of the questions Rialto raised while building R7 and R8. Where the documents did not yet decide, Rialto shipped its own reading: the two-argument `getCapabilities(out, status)`, a sink held at configured READY, `codec`/`resolution` sink properties in the N4 shapes, and the HAL name `CAPABILITIES_NOT_AVAILABLE_YET`. The documents now decide these points differently. Rialto adopts the v0.95 API so that applications and vendors can build against the published documents.

## What Changes

- **BREAKING (public API)**: `IGLVideoFrameCapture::getCapabilities()` and `IVulkanVideoFrameCapture::getCapabilities()` take only `out` and return the `VideoFrameCaptureStatus` (interim header, proposal §3.1). The `status` out-parameter is removed. No released application uses it.
- **Wire value names** (interim proto): the `VideoFrameCaptureWireStatus` values are renamed `VIDEO_FRAME_CAPTURE_WIRE_STATUS_*`. Numbers are unchanged, so the wire is unaffected. The interim proto still declares its defaults with the old `VIDEO_FRAME_CAPTURE_STATUS_FATAL_ERROR` name, which `protoc` rejects; Rialto uses the new name in its defaults, and this is reported to the spec authors.
- **HAL status name** (SoC spec §3.1, §5.1): `CaptureStatus::CAPABILITIES_NOT_AVAILABLE_YET` becomes `SESSION_NOT_READY`. The value is still 7, so the vendor ABI is unchanged.
- **Sink properties** (proposal §3.3 step 5, SoC spec §4.3–4.4): the capture commit sets `rdk-codec` as a GStreamer caps string and `rdk-resolution-width`/`rdk-resolution-height` as unsigned integers holding `VideoRequirements::maxWidth/maxHeight`, before the sink leaves NULL. They replace `codec` (`GST_TYPE_CAPS`) and `resolution` (`"WxH"`). The proposal's `rdk-` names are used; the SoC spec text still shows unprefixed names, and this is reported to the spec authors.
- **Configured PAUSED** (proposal §3.3 steps 6–7, SoC spec §3.1, §4.4): after configured READY, the commit drives the sink to PAUSED. Because the sink is not yet linked and no media may flow before admission, a basesink cannot finish prerolling, so Rialto accepts a state change that returns `SUCCESS`, `ASYNC` or `NO_PREROLL` (the N5 definition Rialto proposed). Admission then retries the HAL's `SESSION_NOT_READY` within a PAUSED budget, `RIALTO_VIDEO_FRAME_CAPTURE_PAUSED_TIMEOUT_MS` (default 5000 ms), instead of the READY timeout.
- **Already aligned, no change**: the sink-override check is first (proposal step 1); `maxConcurrentFrames` is the admitted count; Vulkan enum values travel as `int32_t`; `SESSION_NOT_READY` for a capture that is not attached, not committed or retired.
- **Kept, because v0.95 still has no answer and removing them would break the feature**: `capture_id` in the capabilities request (A2.1); `queueFamilyIndex` and the sampler and YCbCr conversion in `VulkanImageResource` (A8); `RGBA_SEPARATE_ALPHA` never produced; a non-zero crop origin is logged and the frame delivered (A21); `maximumSlots < 2` fails admission (A3).

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `video-frame-capture-capabilities`: the query takes only `out` and returns the status; the wire status value names change.
- `capture-pool-admission`: admission follows configured PAUSED, and the not-ready retry uses the PAUSED budget and the `SESSION_NOT_READY` name.
- `capture-hal-binding`: the HAL status list names `SESSION_NOT_READY` instead of `CAPABILITIES_NOT_AVAILABLE_YET`.
- `capture-commit-configuration`: the sink properties change to `rdk-codec`, `rdk-resolution-width` and `rdk-resolution-height`, and the commit drives the sink on from READY to PAUSED. This capability is still in the open change `vfc-commit-sink-wiring` (R7), so this change archives after R7.

## Impact

- **Public header** `media/public/include/IVideoFrameCapture.h`: one-argument `getCapabilities()`.
- **Client**: `GLVideoFrameCapture`, `VulkanVideoFrameCapture`, `VideoFrameCaptureIpc` and their tests; the client component tests.
- **Proto and server IPC**: `proto/videoframecapturemodule.proto`, `VideoFrameCaptureStatus.cpp`, `VideoFrameCaptureModuleService.cpp` and every test using the old value names.
- **HAL binding**: `media/server/capture/include/ICaptureSession.h`, `CaptureAdmission.cpp`, `CaptureSessionGuard`, the fake HAL and their tests.
- **Server gstplayer**: `GstGenericPlayer::configureCaptureSinkInternal()`, the cached resolution, `IGstGenericPlayer` docs and `GstGenericPlayerCaptureSinkTest`; `CaptureConfiguration` gains the PAUSED budget; the server component tests that model the sink.
- **Not affected**: rialto-gstreamer, which never calls `getCapabilities()`; pipelines without a capture.
- **Vendors**: a vendor sink must implement the `rdk-` properties, and must answer `OK` once configured PAUSED is reached without waiting for preroll. A sink that lacks the properties fails the commit with a clear log, as before.
- **Risk**: with the sink already in PAUSED (async) when playsink later adds it to its chain, the proprietary playbin may set it back to READY or NULL. This cannot be seen in unit tests and is checked on target.
