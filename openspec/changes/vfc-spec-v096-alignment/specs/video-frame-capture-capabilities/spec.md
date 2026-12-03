# Spec Delta

## MODIFIED Requirements

### Requirement: Capabilities request names the capture
The capabilities request SHALL carry the capture ID as field 1 and the graphics API as field 2. A request for an unknown capture, or one whose API differs from the capture's own, SHALL be answered `INVALID_ARGUMENT`. The wire status values SHALL be named `VIDEO_FRAME_CAPTURE_WIRE_STATUS_<STATUS>` and SHALL keep their numbers, with `SESSION_NOT_READY` = 7, so the encoded messages are unchanged.

#### Scenario: Unknown capture
- **WHEN** a client sends a capabilities request for a capture ID it never created
- **THEN** the reply status is `INVALID_ARGUMENT`

#### Scenario: Wrong API
- **WHEN** a client sends a Vulkan capabilities request for a GL capture
- **THEN** the reply status is `INVALID_ARGUMENT`

#### Scenario: Wire numbers unchanged
- **WHEN** a reply carries `VIDEO_FRAME_CAPTURE_WIRE_STATUS_SESSION_NOT_READY`
- **THEN** its encoded status field is 7, as before the rename

#### Scenario: Request field numbers
- **WHEN** a client encodes a request for capture 5 and the Vulkan API
- **THEN** the encoded message is field 1 holding 5 followed by field 2 holding 2
