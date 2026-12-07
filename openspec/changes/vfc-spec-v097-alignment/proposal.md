## Why

SoC spec v0.97 (platform-architecture-docs commit d18a4b7) removes the westerossink `codec`, `capture-width` and `capture-height` properties from the capture contract. It updates the V1.1 and V2 proposals so that capability admission relies on configured PAUSED alone: the vendor integration learns the native codec and size itself by then. Rialto follows them.

## What Changes

- **Sink properties** (proposal §3.3 step 4, SoC spec §4.3–4.4): the server sets only `capture-session` before the sink leaves NULL. It no longer looks up or sets `capture-codec`, `capture-width` or `capture-height`, and no longer refuses a sink that lacks them.
- **Proposal §3.3 renumbering**: READY is step 5, PAUSED is step 6, size validation is step 7, the pool is step 8 and the record is step 9. Code comments follow.
- `IGstGenericPlayer::configureCaptureSink()` drops its video-source parameter, which only fed the codec caps.
- Unchanged: `VideoRequirements::maxWidth/maxHeight` are still checked against the capabilities after configured PAUSED (`CaptureAdmission`), as v0.97 step 7 requires.

## Capabilities

### New Capabilities

None.

### Modified Capabilities

- `capture-commit-configuration`: only the session property is set.

## Impact

- **Server gstplayer**: `GstGenericPlayer::configureCaptureSink()` and `configureCaptureSinkInternal()`, `IGstGenericPlayer`, their mocks and tests, `GlibWrapperMock` and the server component-test fixture.
- **Server main**: the `CaptureCommit` call site.
- **Vendors**: a westerossink needs only `capture-session`. A sink that still *requires* `capture-codec`/`capture-width`/`capture-height` before NULL→READY (the brcm sink at westeros-sink 2538142) now fails the commit at READY until it is updated to v0.97.
- **Not affected**: the public headers, the protos, the capture HAL binding and rialto-gstreamer.
