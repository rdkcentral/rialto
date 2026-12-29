# VFC Sink Wiring (R7)

## Why

Capture requires the platform video sink to have the source's codec, resolution, and HAL session before its configured NULL-to-READY transition. The existing asynchronous element setup path does not guarantee this ordering, so setting a property in a queued task alone cannot establish a valid capture association.

## What Changes

- Consume the R6 source identity and owning capture sidecar in the video setup path.
- Configure the actual westerossink instance with the source codec and resolution and set `rdk-capture-session` to the borrowed `ICaptureSession *`.
- Establish explicit ordering so configuration completes before that sink transitions from NULL to READY; do not treat an earlier unconfigured playbin READY as capture readiness.
- Retain the capture owner while the sink can use the borrowed handle and preserve R10's longer lifetime for outstanding frame leases.
- Detect missing/incompatible properties, invalid source configuration or session handles, and native association/transition failures; log and roll back setup, notifying `PlaybackState::FAILURE` when attach already succeeded.
- Preserve capture-disabled playback, sink controls, secondary-video behavior, and independent per-pipeline associations.

## Capabilities

### New Capabilities

- `capture-sink-binding`: Defines configured-READY ordering, source-specific sink/session binding, ownership, compatibility, and setup failure behavior.

### Modified Capabilities

None. This checkout has no existing main OpenSpec specifications.

## Impact

The primary changes are in `media/server/gstplayer/source/GstGenericPlayer.cpp`, `tasks/generic/SetupElement.cpp`, and their interfaces, context, task factories, mocks, and tests. The R6 attach task/`StreamInfo` sidecar supplies source identity, configuration, and capture ownership; extend only directly dependent plumbing if required.

R7 depends on R2's wrapper-owned HAL session and R4/R5/R6's capture and source contracts. R8 owns configured-READY event handling, HAL capability queries, retries, and pool admission. R9 owns frame acquisition/release, and R10 owns final teardown/late-release cleanup. No new public getter, capture API, protobuf field, pool operation, or pkg-config file is introduced.
