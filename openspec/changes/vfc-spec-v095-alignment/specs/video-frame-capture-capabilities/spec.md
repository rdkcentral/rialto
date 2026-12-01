# Spec Delta

## ADDED Requirements

### Requirement: Capabilities query returns its status
`IGLVideoFrameCapture` and `IVulkanVideoFrameCapture` SHALL provide `getCapabilities(out)`, which returns a `VideoFrameCaptureStatus` and has no status out-parameter. On any non-`OK` result, `out` SHALL be left unchanged. Calling it SHALL allocate no frame slots and create no graphics resources.

#### Scenario: Status is the return value
- **WHEN** an application calls `getCapabilities(out)` on a capture that was never attached
- **THEN** the call returns `SESSION_NOT_READY`

#### Scenario: Failure leaves the record untouched
- **WHEN** the query returns a non-`OK` status
- **THEN** every field of `out` keeps the value it had before the call

## MODIFIED Requirements

### Requirement: Capabilities request names the capture
The capabilities request SHALL carry the capture ID as well as the graphics API. A request for an unknown capture, or one whose API differs from the capture's own, SHALL be answered `INVALID_ARGUMENT`. The wire status values SHALL be named `VIDEO_FRAME_CAPTURE_WIRE_STATUS_<STATUS>` and SHALL keep their numbers, with `SESSION_NOT_READY` = 7, so the encoded messages are unchanged.

#### Scenario: Unknown capture
- **WHEN** a client sends a capabilities request for a capture ID it never created
- **THEN** the reply status is `INVALID_ARGUMENT`

#### Scenario: Wrong API
- **WHEN** a client sends a Vulkan capabilities request for a GL capture
- **THEN** the reply status is `INVALID_ARGUMENT`

#### Scenario: Wire numbers unchanged
- **WHEN** a reply carries `VIDEO_FRAME_CAPTURE_WIRE_STATUS_SESSION_NOT_READY`
- **THEN** its encoded status field is 7, as before the rename

## REMOVED Requirements

### Requirement: Status-returning capabilities query
**Reason**: The V1.1 interim header at docs commit d1cf732 drops the `status` out-parameter; the status is only returned.
**Migration**: Call `getCapabilities(out)` and use its return value. Replaced by "Capabilities query returns its status".
