# Spec Delta

## MODIFIED Requirements

### Requirement: Session and sink configuration order
The server SHALL create a new HAL session for the pipeline, assign the westerossink to playbin's `video-sink`, set `capture-session` to that session, and set `capture-codec`, `capture-width` and `capture-height`, all before the sink changes state. `capture-codec` SHALL be the string form of the fixed caps built for the attached video source, as given to appsrc. `capture-width` and `capture-height` SHALL be the pipeline's `VideoRequirements::maxWidth` and `maxHeight`.

#### Scenario: Property values
- **WHEN** an H.264 source is attached to a pipeline created with maximum size 1920x1080
- **THEN** `capture-codec` is set to the source's `video/x-h264` caps as a string, `capture-width` to 1920 and `capture-height` to 1080, before the sink leaves NULL

#### Scenario: Source size unknown
- **WHEN** the attached source reports width and height 0
- **THEN** `capture-width` and `capture-height` are still set from `VideoRequirements`

#### Scenario: Ten-bit source
- **WHEN** an HEVC Main10 source is attached
- **THEN** `capture-codec` carries its caps, including the bit depth and profile fields, unchanged

#### Scenario: Sink without the properties
- **WHEN** the westerossink has no `capture-codec`, `capture-width` or `capture-height` property
- **THEN** `allSourcesAttached()` returns `false`, the log names the missing property, and no state change is attempted
