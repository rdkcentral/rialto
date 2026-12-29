# Spec Delta

## Purpose

Defines server capture RPC behavior and ordered delivery of complete frame metadata and DMA-BUF descriptors to the owning client.

## ADDED Requirements

### Requirement: Capture RPCs use source-scoped authorized routing
Capability, acquire, and release RPCs SHALL use the approved R4 protocol and route by the owning client, session ID, and source ID through the existing pipeline service. Unknown, wrong-session, or capture-disabled sources SHALL fail without accessing another capture. No separate capture registration lifecycle SHALL be added.

#### Scenario: Owning client targets an enabled source
- **WHEN** a valid request identifies the owning client's session and enabled video source
- **THEN** it reaches that source's capture through the pipeline service

#### Scenario: Request targets another client's session
- **WHEN** a client supplies a session it does not own
- **THEN** the request fails without invoking that session's capture

#### Scenario: Source is missing or capture-disabled
- **WHEN** a request targets an unknown, wrong-session, or disabled source
- **THEN** it fails without creating a capture or selecting another source

### Requirement: Normal results use explicit wire statuses
Normal capture results SHALL map explicitly to the approved wire status. Non-OK acquire responses SHALL contain status only, without frame metadata, descriptors, or an acquisition token. Malformed requests and transport failures SHALL use the existing RPC failure convention. Runtime capture failure SHALL NOT automatically fail otherwise usable playback.

#### Scenario: No current frame exists
- **WHEN** acquisition returns `NO_FRAME` or `NO_NEW_FRAME`
- **THEN** the response carries that status only and creates no server release obligation

#### Scenario: Session is not admitted or is retired
- **WHEN** a new acquisition targets an attached but unadmitted or retired capture
- **THEN** it returns `SESSION_NOT_READY` with no successful frame payload

#### Scenario: Capture fails while playback remains usable
- **WHEN** acquisition reports a capture-only `FATAL_ERROR`
- **THEN** the server reports/logs the capture failure and preserves valid older releases without automatically failing playback

### Requirement: Capabilities report admitted state without a pool API
A successful capability response SHALL report the HAL capability fields and Rialto's admitted slot count through the approved R4 message. Before admission it SHALL return `SESSION_NOT_READY`. Capability RPCs SHALL NOT create a pool or expose a new pool-layout operation.

#### Scenario: Admitted capability query succeeds
- **WHEN** the admitted capture returns successful capabilities
- **THEN** the response includes format/modifier, maximum dimensions, minimum/maximum slots, and admitted slots

#### Scenario: Capability query precedes admission
- **WHEN** the capture has not completed R8 admission
- **THEN** the response reports `SESSION_NOT_READY` without success-shaped capabilities

### Requirement: Successful frames are validated before serialization
The server SHALL apply R3 validation to every successful HAL acquisition before publishing it through IPC. A rejected record SHALL produce logged `FATAL_ERROR`, no successful payload, and failed-acquisition cleanup under the release contract.

#### Scenario: Valid acquired frame
- **WHEN** a HAL-success frame passes identity, descriptor, layout, bounds, isolation, and colour validation
- **THEN** the server may serialize the frame

#### Scenario: Malformed acquired frame
- **WHEN** a HAL-success frame fails validation
- **THEN** the server reports/logs `FATAL_ERROR`, publishes no metadata or FDs, and initiates cleanup of the acquisition

### Requirement: Frame responses preserve a complete atomic snapshot
An OK response SHALL carry the approved frame identity fields, slot, opaque non-zero token, timestamp, visible rectangle, backing dimensions, DRM format/modifier, ordered planes, object IDs/sizes, colour description, and invalidation flag from that acquisition. It SHALL NOT reconstruct older metadata from refreshed pool state.

#### Scenario: Frame has padded backing and shared objects
- **WHEN** an acquired frame contains a visible subrectangle and multiple planes sharing an object
- **THEN** serialization preserves its rectangle, backing dimensions, plane order/ranges/strides, and object mapping exactly

#### Scenario: Frame follows reconfiguration
- **WHEN** a frame's layout or colour differs from another retained frame
- **THEN** its response carries its own complete description without rewriting the older lease's metadata

### Requirement: Descriptor transfer follows object identity
Each OK acquisition SHALL transfer exactly one valid independently owned FD for each distinct object referenced by its planes, labelled with that object's ID. Nested/repeated FD fields SHALL use SCM_RIGHTS through R1 transport; server-local FD numbers SHALL NOT be used as receiver-side descriptors or allocation identity.

#### Scenario: Two planes share one object
- **WHEN** two planes reference one DMA-BUF object
- **THEN** the response transfers one labelled FD for that object

#### Scenario: Planes reference separate objects
- **WHEN** planes reference two distinct DMA-BUF objects
- **THEN** the response transfers two labelled FDs matched to those objects

#### Scenario: Receiver obtains different FD numbers
- **WHEN** SCM_RIGHTS installs different descriptor numbers in the client
- **THEN** object-ID mapping remains correct and each received descriptor is usable

### Requirement: Transfer completion resolves server FD ownership
The server SHALL retain owned descriptors until the transport has completed or failed the send. It SHALL then close and invalidate every remaining server-owned copy exactly once. Failed validation, serialization, or transfer SHALL close owned descriptors and trigger failed-acquisition cleanup. Closing FDs SHALL NOT by itself release a delivered frame lock.

#### Scenario: Send succeeds
- **WHEN** the transport confirms the complete acquisition response was sent
- **THEN** the server closes/invalidates its FD copies while retaining the frame lease for downstream release

#### Scenario: Send or serialization fails
- **WHEN** acquisition response construction or delivery fails after HAL success
- **THEN** owned FDs are closed/invalidated and the undelivered acquisition enters cleanup

### Requirement: Acquisition delivery preserves order and pending invalidation
The server SHALL preserve acquisition order through delivery for each capture. DMA-BUF invalidation SHALL remain pending across failed validation, serialization, or send and non-OK acquisitions, and SHALL be included in the next successful frame delivery even if its HAL flag is false. No acknowledgement RPC SHALL be added.

#### Scenario: Invalidating frame cannot be delivered
- **WHEN** a successful HAL acquisition reports invalidation but its response fails
- **THEN** the next successful delivery reports invalidation even if its HAL record does not

#### Scenario: No-frame result follows a failed invalidating delivery
- **WHEN** a pending invalidation is followed by `NO_FRAME` or `NO_NEW_FRAME`
- **THEN** the status-only response does not consume pending invalidation

#### Scenario: Concurrent acquisitions finish response work out of order
- **WHEN** multiple acquisitions have response work pending for one capture
- **THEN** delivered frames retain acquisition order and invalidation is consumed only by successful delivery
