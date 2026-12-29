# Spec Delta

## Purpose

Defines opt-in video capture attachment and source retirement so normal playback stays compatible and outstanding frame releases retain their original capture identity.

## ADDED Requirements

### Requirement: Capture attachment is explicitly opt-in
The attach protocol SHALL expose an optional boolean `video_frame_capture` field at tag 14 with default `false`. An absent or false field SHALL preserve existing attachment and playback behavior without creating a capture session.

#### Scenario: Legacy request omits capture
- **WHEN** a client attaches a source without `video_frame_capture`
- **THEN** the server follows the existing attachment path without creating a capture session

#### Scenario: Capture is explicitly disabled
- **WHEN** a client attaches a source with `video_frame_capture = false`
- **THEN** the server follows the existing attachment path without creating a capture session

### Requirement: Only video sources can opt in
The server SHALL accept capture opt-in only for supported video configurations, including Dolby Vision. It SHALL reject an enabled request for audio, subtitle, or unknown configurations before creating a capture session or attaching a source.

#### Scenario: Video source opts in
- **WHEN** an otherwise valid video attach request enables capture
- **THEN** the server attempts capture-enabled attachment

#### Scenario: Dolby Vision source opts in
- **WHEN** an otherwise valid Dolby Vision attach request enables capture
- **THEN** the server attempts capture-enabled attachment

#### Scenario: Non-video request opts in
- **WHEN** an audio, subtitle, or unknown configuration enables capture
- **THEN** the server fails the RPC and neither creates a capture session nor attaches a source

### Requirement: Capture is not enabled through source switching
The server SHALL reject requests combining capture opt-in with source switching. Requests with capture absent or disabled SHALL retain the existing source-switch behavior.

#### Scenario: Capture-enabled switch is requested
- **WHEN** an attach request sets both `video_frame_capture` and `switch_source` to true
- **THEN** the server fails the RPC without creating, replacing, or retiring a capture

#### Scenario: Ordinary audio switch
- **WHEN** a valid audio switch request omits or disables capture
- **THEN** the server follows the existing audio source-switch path

### Requirement: Successful attachment establishes one source association
A successful capture-enabled attach SHALL associate exactly one server capture with the assigned source ID within its owning session. Subsequent capture operations SHALL use that association and SHALL NOT select a capture by media type alone or share it with a newly attached source.

#### Scenario: Capture-enabled attach succeeds
- **WHEN** capture creation and synchronous source attachment succeed
- **THEN** the response contains the assigned source ID and that source resolves to its capture

#### Scenario: New source follows a removed source
- **WHEN** a new capture-enabled source is attached after an earlier source was removed with outstanding frames
- **THEN** the new source has a distinct association and its operations cannot reach the earlier capture

### Requirement: Routing preserves session and source ownership
Capture routing SHALL require the owning client's session and the matching source ID. An unknown, wrong-session, or capture-disabled source SHALL fail according to the RPC contract without invoking another source's capture.

#### Scenario: Source belongs to a different session
- **WHEN** a capture operation supplies a source ID that is not associated with the supplied session
- **THEN** the operation fails without invoking a capture in another session

#### Scenario: Source has no capture
- **WHEN** a capture operation targets a source attached without capture
- **THEN** the operation fails without creating a capture or selecting another source's capture

### Requirement: Synchronous attach failure is explicit and atomic
If requested capture creation or synchronous source attachment fails, the server SHALL log the failure, fail the attach RPC, and return no valid source ID. It SHALL remove partial capture associations and safely relinquish partial capture ownership rather than silently attaching without capture.

#### Scenario: HAL session cannot be created
- **WHEN** capture creation fails during an enabled attach
- **THEN** the RPC fails, the client attachment returns false, and no source or capture association is published

#### Scenario: Attachment fails after capture creation
- **WHEN** the server creates a capture but synchronous source attachment fails
- **THEN** the RPC fails, no valid source ID is returned, and no partial capture association remains

#### Scenario: Duplicate video attach is rejected
- **WHEN** a capture-enabled attach is rejected because the video source is already attached
- **THEN** the existing capture remains unchanged and the rejected request leaves no new association

### Requirement: Capture operations respect setup state
Capability and acquire operations SHALL return `SESSION_NOT_READY` before configured-READY pool admission succeeds. If sink binding or admission fails after attach succeeds, the server SHALL roll back partial setup and notify `PlaybackState::FAILURE` rather than retrospectively changing the attach result.

#### Scenario: Attach succeeds before admission
- **WHEN** an attached capture receives a capability or acquire request before successful pool admission
- **THEN** it returns `SESSION_NOT_READY` without exposing successful capture data

#### Scenario: Later setup fails
- **WHEN** sink binding or pool admission fails after a successful attach response
- **THEN** the client receives `PlaybackState::FAILURE` and partial setup is rolled back without starting capture writes

### Requirement: Removal retires only the matching capture
Successful source removal SHALL retire that source's capture. A removal rejected without changing the source SHALL leave its capture association unchanged. Retirement SHALL block new capability/acquire operations with `SESSION_NOT_READY` while keeping outstanding matching releases routable.

#### Scenario: Capture source is removed
- **WHEN** removal of a capture-enabled source succeeds
- **THEN** that capture is retired and new capability/acquire operations return `SESSION_NOT_READY`

#### Scenario: Removal is rejected
- **WHEN** source removal fails without changing the source
- **THEN** its capture association and state remain unchanged

#### Scenario: Another source remains attached
- **WHEN** one capture source is removed
- **THEN** the operation does not retire or change a capture belonging to another source or session

### Requirement: Pipeline stopping preserves outstanding frame obligations
Pipeline stopping SHALL prevent new capture operations and stop further capture writes without invalidating acquired frames. Retirement SHALL preserve the original capture, HAL session, library, frame contents, and matching release route until sink teardown and outstanding lease resolution permit destruction.

#### Scenario: Stop with an outstanding frame
- **WHEN** a pipeline stops while a client holds an acquired frame
- **THEN** new capability/acquire operations return `SESSION_NOT_READY` and the frame remains valid for matching release even after the sink reaches NULL

#### Scenario: Release arrives after source removal
- **WHEN** an outstanding frame is released with its original session ID, source ID, slot, and acquisition token after removal
- **THEN** the release is routed to the original retired capture, not a subsequently attached capture

### Requirement: Session destruction does not discard retirement obligations
Before an active pipeline is discarded, retired captures with outstanding leases SHALL be handed to the session/source-keyed release-only lifetime mechanism. Only matching releases SHALL remain accepted; final destruction SHALL wait for sink teardown and lease resolution or explicit protocol disconnect cleanup.

#### Scenario: Session is destroyed with outstanding frames
- **WHEN** session destruction removes the active pipeline while capture leases remain
- **THEN** those captures retain release-only routing for the owning client and no new acquisitions are permitted

#### Scenario: Wrong token targets a retired capture
- **WHEN** a release supplies a slot/token pair that does not match an outstanding acquisition
- **THEN** the release fails without releasing another lease or changing a different capture
