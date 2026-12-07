# Spec Delta

## MODIFIED Requirements

### Requirement: Session and sink configuration order
The server SHALL create a new HAL session for the pipeline, assign the westerossink to playbin's `video-sink`, and set `capture-session` to that session, all before the sink changes state. The server SHALL NOT set codec or resolution properties (`capture-codec`, `capture-width`, `capture-height`) on the sink. The vendor integration learns the native codec and resolution by configured PAUSED (SoC spec v0.97 §4.4).

#### Scenario: Only the session is set
- **WHEN** an H.264 source is attached to a pipeline created with maximum size 1920x1080 and the commit runs
- **THEN** `capture-session` is set before the sink leaves NULL, and no codec, width or height property is looked up or set

#### Scenario: Sink without codec or size properties
- **WHEN** the westerossink has `capture-session` but no `capture-codec`, `capture-width` or `capture-height` property
- **THEN** the sink is configured and driven to READY and configured PAUSED as usual

#### Scenario: Sink without the session property
- **WHEN** the westerossink has no `capture-session` property
- **THEN** `allSourcesAttached()` returns `false`, the log names `capture-session`, and no state change is attempted
