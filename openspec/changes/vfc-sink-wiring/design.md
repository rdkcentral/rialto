# Design

## Context

See [proposal.md](./proposal.md) and [the binding specification](./specs/capture-sink-binding/spec.md).

References:

- [VideoFrameCaptureServerDesign.md](../../../../../RDKEMW--30008/origin/docs/VideoFrameCaptureServerDesign.md), sections 2, 4.2, 5, 6, and 9.
- [SoC capture specification](../../../../../RDKEMW-28972/platform-architecture-docs/working/rialto/soc-specifications/SPECIFICATION-soc-video-frame-capture.md), sections 4.1-4.4.

This checkout does not contain VFC contracts yet. The existing attach task copies the media source and stores appsrc/DRM information in `StreamInfo`. R6 supplies the owning capture sidecar and source identity; R7 must consume the same object rather than recover capture through a new public getter.

`GstGenericPlayer::initMsePipeline()` currently requests playbin READY before source attachment. `setupElement()` references the element and enqueues `SetupElement` on the worker. Its `execute()` video-sink branch configures existing playback controls. A queued callback therefore cannot, by itself, prove configuration preceded a sink's transition. The existing immediate-output callback shows a timing-sensitive property precedent, but does not solve capture ownership or complete configuration ordering.

`setWesterossinkSecondaryVideo()` already creates an explicit platform sink and sets `res-usage`; capture wiring must preserve that resource choice rather than replace it with an unrelated second sink.

## Goals / Non-Goals

**Goals**

- Configure the real sink with source-specific codec/resolution and the borrowed HAL session.
- Establish and test a pre-transition ordering boundary.
- Preserve source identity, capture ownership, sink controls, and asynchronous failure reporting.

**Non-Goals**

- Implement HAL loading, capture creation, opt-in protocol, or source retirement owned by R2/R5/R6.
- Add pool operations, capabilities retries, bus-event admission, or acquire/release serialization owned by R8/R9.
- Implement vendor sink internals or R10's final destruction/late-release registry.
- Use PAUSED as the setup milestone or add public capture getters.

## Decisions

### D1: Use one explicitly controlled platform sink for enabled capture

For the enabled path, resolve or create the actual westerossink while it is still NULL, configure it, and assign that same instance to playbin's `video-sink`. Reuse the selected secondary-video sink where applicable and retain its `res-usage`/ERM settings. Do not bind only the auto-sink container. A compatible container path is valid only if its actual child can be controlled before the child's transition; otherwise fail enabled setup explicitly.

Disabled playback keeps its current sink selection and override behavior. If an enabled override selects an incompatible output, report setup failure rather than silently selecting a different presentation target.

Alternative: rely on automatic sink discovery after READY. Rejected because child creation and asynchronous setup can occur too late for native capture association.

### D2: Retain source configuration and capture ownership through R6's sidecar

Consume source ID, source codec/configuration, width/height, and the owning capture reference in the video `StreamInfo` setup path. Carry enough typed configuration to represent supported video-derived sources, including Dolby Vision. Reuse existing source/caps conversion helpers where they match the platform codec contract; do not duplicate mappings or derive resolution from display geometry.

Use the R5 server-internal borrowed-session accessor backed by R2 ownership. Pass `ICaptureSession *`, not `IVideoFrameCapture *`. A missing enabled sidecar or handle is an error, not a disabled-capture fallback.

Alternative: create a new HAL session in element setup or add a public source getter. Rejected because the sink must use exactly the capture created for that source.

### D3: Configure through the existing video-sink setup branch before state advancement

Keep the binding logic in `SetupElement::execute()`'s `isVideoSink()` branch, factoring a small shared helper only if required to reuse that logic. For capture-enabled graph preparation, run the setup on the controlled sink to completion on the worker before advancing or synchronizing that sink to READY. Use a setup result that the graph owner can inspect; a void task that merely logs and continues is insufficient for this path.

Do not assume the existing fire-and-forget `setupElement()` enqueue creates a barrier. Do not wait on the worker's own queue from the worker. A later element notification can reuse the same idempotent setup logic, but is not the first binding point.

The existing initial playbin READY may be unconfigured and is not the capture milestone. Preparing the enabled sink while NULL must happen before inserting/synchronizing it into a state that advances it. If the selected sink already transitioned without configuration, safely roll back graph setup before configuring it; do not retrofit the handle into a live sink or assume negotiated caps exist at generic READY.

Alternative: set properties only in a delayed callback or use PAUSED/preroll. Rejected because the contract requires native association during configured NULL-to-READY.

### D4: Validate property ABI without inventing representations or success signals

The SoC contract fixes `rdk-capture-session` as a writable `G_TYPE_POINTER` with a non-null `ICaptureSession *`. Check required property availability/type using existing GLib wrappers and set it on the real sink.

The reference names `codec` and `resolution` but does not define their value types or codec encodings. Use the paired platform's documented property declarations and runtime `GParamSpec` checks; do not guess integer enum values, strings, structures, or varargs types. Confirm and document those representations as an implementation prerequisite. An unsupported contract fails explicitly.

`gObjectSet` has no boolean native-acceptance result. Property checks and assignment establish configured inputs; actual NULL-to-READY success and GStreamer errors establish association success. Do not invent a readback guarantee or silently treat a setter return as successful native setup.

Alternative: hard-code speculative codec/resolution encodings or equate property assignment with native acceptance. Rejected for ABI safety and accurate error reporting.

### D5: Make association idempotent and preserve lifetime

Track the configured sink/source/session association in server-internal state. Repeated setup of that same association is harmless; a different session cannot replace it. Keep an owning capture reference while the sink may use the pointer, including queued tasks and teardown. The pipeline's source-ID registry remains authoritative for capture routing; no process-global sink/session cache is introduced.

R10 coordinates final lifetime beyond sink NULL when frames remain outstanding. Do not clear the session property by assigning null: the SoC contract rejects null. Stop and tear down the sink according to its contract before releasing binding ownership.

Alternative: keep only a raw handle or destroy the capture when `StreamInfo` is erased. Rejected because sink teardown and frame leases can outlive source removal.

### D6: Report failures through the existing playback path and leave admission to R8

Missing properties, invalid source/session data, native binding errors, and transition failures log their precise setup stage and safely roll back toward NULL. Retain capture ownership until native use ends. When attach has already succeeded, notify `PlaybackState::FAILURE` through the existing worker/player/client path; do not attempt to mutate the completed attach RPC.

Successful binding establishes `SinkBound`, not pool readiness. R8 handles configured-state events, queries capabilities, retries within its READY budget, and creates the pool. No HAL capabilities/pool call runs in `SetupElement` or on the bus-dispatch thread. R7 supplies the configured sink identity/milestone so R8 cannot admit based on an earlier unconfigured READY.

Alternative: continue playback without requested capture or perform admission in the property setter path. Rejected by the SDD's explicit failure and task ownership rules.

## Risks / Trade-offs

- **Provider-specific codec/resolution ABI is absent from the reference:** verify paired sink declarations before implementation; never guess property representations.
- **Initial playbin READY precedes attachment:** control the enabled sink while NULL and test actual configuration/transition order, not just queue order.
- **Callback/worker reentrancy:** execute pre-transition setup without a self-queue wait and keep other callback behavior unchanged.
- **Platform overrides or secondary video select an incompatible sink:** preserve presentation/resource choices and fail explicitly for enabled capture.
- **Borrowed handle outlives local setup:** retain the capture owner until teardown and defer final lease cleanup to R10.

## Migration Plan

1. Integrate R2/R4/R5/R6 and verify the paired platform property ABI.
2. Add enabled sink preparation, ordered setup, ownership, and failure handling with focused tests; leave disabled playback unchanged.
3. Integrate R8 and verify only configured READY triggers admission; complete teardown verification with R10.
4. Roll back by disabling capture opt-in and draining sink/session obligations before removing wiring. Do not detach a live sink from its session by clearing the pointer.
