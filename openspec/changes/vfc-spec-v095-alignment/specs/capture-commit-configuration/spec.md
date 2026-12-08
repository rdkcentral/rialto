# Spec Delta

## MODIFIED Requirements

### Requirement: Session and sink configuration order
The server SHALL create a new HAL session for the pipeline, assign the westerossink to playbin's `video-sink`, set `rdk-capture-session` to that session, and set `rdk-codec`, `rdk-resolution-width` and `rdk-resolution-height`, all before the sink changes state. `rdk-codec` SHALL be the string form of the fixed caps built for the attached video source, as given to appsrc. `rdk-resolution-width` and `rdk-resolution-height` SHALL be the pipeline's `VideoRequirements::maxWidth` and `maxHeight`.

#### Scenario: Property values
- **WHEN** an H.264 source is attached to a pipeline created with maximum size 1920x1080
- **THEN** `rdk-codec` is set to the source's `video/x-h264` caps as a string, `rdk-resolution-width` to 1920 and `rdk-resolution-height` to 1080, before the sink leaves NULL

#### Scenario: Source size unknown
- **WHEN** the attached source reports width and height 0
- **THEN** `rdk-resolution-width` and `rdk-resolution-height` are still set from `VideoRequirements`

#### Scenario: Ten-bit source
- **WHEN** an HEVC Main10 source is attached
- **THEN** `rdk-codec` carries its caps, including the bit depth and profile fields, unchanged

#### Scenario: Sink without the properties
- **WHEN** the westerossink has no `rdk-codec`, `rdk-resolution-width` or `rdk-resolution-height` property
- **THEN** `allSourcesAttached()` returns `false`, the log names the missing property, and no state change is attempted

## ADDED Requirements

### Requirement: Configured PAUSED after READY
After the sink reaches configured READY, the server SHALL drive it to PAUSED without enabling capture writes. A state change that returns `SUCCESS`, `ASYNC` or `NO_PREROLL` SHALL count as configured PAUSED; the server SHALL NOT wait for preroll, because no media flows before admission. A state change that returns `FAILURE` SHALL fail the commit.

#### Scenario: Sink prerolls asynchronously
- **WHEN** the sink's READY→PAUSED change returns `ASYNC`
- **THEN** the server continues to admission without waiting for the state change to complete

#### Scenario: Live-style sink
- **WHEN** the sink's READY→PAUSED change returns `NO_PREROLL`
- **THEN** the server continues to admission

#### Scenario: Sink rejects PAUSED
- **WHEN** the sink's READY→PAUSED change returns `FAILURE`
- **THEN** `allSourcesAttached()` returns `false`, admission is not run and everything is rolled back

#### Scenario: Order of transitions
- **WHEN** a capture commit succeeds
- **THEN** the sink is set to READY, has reached READY, and is then set to PAUSED, before the HAL `getCapabilities()` is first called
