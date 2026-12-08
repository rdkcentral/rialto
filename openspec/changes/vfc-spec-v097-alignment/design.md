# Design

## Context

After v0.96 alignment (`vfc-spec-v096-alignment`), the server set four properties before the sink left NULL: `capture-session`, `capture-codec` (the source's appsrc caps as a string), and `capture-width`/`capture-height` (from `VideoRequirements`). v0.97 removes the last three from the contract.

## Decisions

### D1. Remove the properties, with no transitional "set if present"

The server looks up and sets only `capture-session`. *Alternative:* keep setting the three properties when the sink happens to have them, so today's brcm sink keeps working. Rejected (the user's decision): it keeps code that the contract no longer defines, and the brcm sink is updated separately.

### D2. Drop the video source from `configureCaptureSink()`

Its only use was building the codec caps. `CaptureCommit` keeps the source for its protection check.

### D3. Size validation stays in admission

v0.97 keeps "validate `VideoRequirements::maxWidth/maxHeight` against the capture capabilities" as step 7, after configured PAUSED. `CaptureAdmission` already does this, so nothing changes there.

## Risks

- [A vendor sink that still requires the removed properties] → Its NULL→READY fails. The commit rolls back as for any READY failure, and the log says READY failed.
