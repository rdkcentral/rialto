# Spec Delta

## Purpose

Defines retirement ownership and release-only routing so HAL sessions and acquired contents survive source and pipeline teardown until native access, downstream use, and cleanup are safely resolved.

## ADDED Requirements

### Requirement: Retirement blocks new work without revoking leases
Retirement SHALL prevent new capability/acquire operations with `SESSION_NOT_READY`, cancel admission eligibility, and preserve existing acquired contents and matching releases. An unconsumed final acquisition opportunity SHALL be explicitly abandoned rather than exposed through a new retired-acquire path.

#### Scenario: Source is retired with a retained frame
- **WHEN** a capture source is removed or its pipeline starts stopping
- **THEN** new capability/acquire operations return `SESSION_NOT_READY` while the retained frame and its matching release remain valid

#### Scenario: Final selection was never acquired
- **WHEN** retirement leaves an unconsumed final HAL selection
- **THEN** the server abandons that acquisition opportunity without creating another lock

### Requirement: Active routing is replaced without an ownership gap
Before active capture routing is discarded, the server SHALL retain captures with unresolved sink, work, FD, or lease obligations under their original session/source identity. Release routing SHALL have no ownership gap during handoff, and SHALL NOT require retaining the entire playback pipeline.

#### Scenario: Session is destroyed with outstanding leases
- **WHEN** active session destruction removes its pipeline
- **THEN** matching releases remain routable to the original retained capture

#### Scenario: No leases remain but sink teardown is pending
- **WHEN** active pipeline ownership is removed before native sink disconnection completes
- **THEN** the capture remains retained until sink teardown and other obligations complete

#### Scenario: Bulk pipeline clearing occurs
- **WHEN** the server clears active media pipelines
- **THEN** unresolved capture obligations are retained rather than erased with the active map

### Requirement: Late routing retains original client authorization
Release-only routing SHALL validate the original owning client connection and session/source identity even after active session metadata is removed. New or unrelated clients and replacement sources SHALL NOT gain access to retired leases through numeric ID reuse.

#### Scenario: Owner releases after destroying its session
- **WHEN** the still-connected original client submits a matching late release
- **THEN** authorization uses retained ownership and the original capture handles the release

#### Scenario: Another client uses the same IDs
- **WHEN** an unrelated or reconnected client submits old numeric identifiers
- **THEN** the request fails without invoking the retired capture

#### Scenario: Replacement source is attached
- **WHEN** a new source is attached while an earlier capture remains retired
- **THEN** the new source's requests cannot replace or release the earlier association

### Requirement: Sink completion means confirmed native disconnection
The server SHALL retain the capture while the sink can access its borrowed HAL pointer. A request to change state to NULL or release a GStreamer reference SHALL NOT alone prove disconnection. Transition failure or timeout SHALL be logged and SHALL NOT mark teardown complete.

#### Scenario: NULL is requested asynchronously
- **WHEN** the server requests NULL but native teardown has not completed
- **THEN** capture ownership remains retained

#### Scenario: Sink teardown is confirmed
- **WHEN** the state/teardown contract confirms NULL, stopped native writes, and disconnection
- **THEN** the sink-access obligation is resolved, independently of outstanding frame locks

#### Scenario: Teardown fails or times out
- **WHEN** NULL/native disconnection cannot be confirmed
- **THEN** the server reports the teardown error and preserves capture ownership

### Requirement: Pending work cannot outlive its safe owner
Retirement SHALL cancel retry scheduling and invalidate stale work, while retaining ownership until already queued callbacks, HAL calls, and response/FD transactions finish or are safely cancelled. Destruction SHALL NOT overlap native access or an in-flight HAL operation.

#### Scenario: Admission retry arrives after retirement
- **WHEN** an already queued retry runs after cancellation
- **THEN** it observes the retired attempt identity and performs no new HAL admission

#### Scenario: Send completion arrives after pipeline destruction
- **WHEN** an acquisition response completes after its active pipeline was removed
- **THEN** retained capture ownership permits FD cleanup and lease resolution without accessing a destroyed player

### Requirement: Lease and FD obligations are resolved independently
Sink NULL, FD closure, or client disconnection SHALL NOT themselves release a delivered frame lock. Original R9 slot/token-matched release SHALL resolve each lease only on HAL success. Owned descriptors SHALL separately be closed or have completed ownership transfer before final destruction.

#### Scenario: Sink reaches NULL while a frame is held
- **WHEN** native teardown completes with an outstanding client frame
- **THEN** its contents, HAL session, and library remain valid until matching release

#### Scenario: Release fails
- **WHEN** a valid retained lease receives a non-OK HAL release result
- **THEN** the server logs the failure and keeps the original release obligation

### Requirement: Disconnect cleanup requires downstream completion evidence
On client disconnect the server SHALL retire that client's active and already-retired captures, cancel new work, and retain delivered leases until explicit cleanup confirms downstream use has ended. Neither disconnect nor timeout alone SHALL authorize release. Proven-safe cleanup SHALL use the original records and serialized R9 release path.

#### Scenario: Client disconnects with delivered leases
- **WHEN** the connection closes without downstream completion evidence
- **THEN** the server retains the leases and reports pending cleanup rather than force-releasing them

#### Scenario: Explicit cleanup confirms downstream use ended
- **WHEN** trusted lifecycle cleanup confirms no downstream access remains for the original leases
- **THEN** the server attempts their serialized release and retains any non-OK obligations

#### Scenario: Client already destroyed its session before disconnecting
- **WHEN** a client with only retained release-only captures disconnects
- **THEN** cleanup still finds those captures without relying on an active-session list

### Requirement: Final destruction requires all obligations to be clear
A retired capture SHALL be eligible for destruction only after confirmed sink disconnection, resolved or abandoned final acquisition, zero outstanding leases, completed owned-FD cleanup, and no work or native/HAL access in progress. HAL-session deletion SHALL complete before its library is unloaded.

#### Scenario: Final release precedes sink teardown
- **WHEN** the last lease is released while sink disconnection is pending
- **THEN** the capture remains retained

#### Scenario: Sink teardown precedes final release
- **WHEN** the sink is disconnected but a lease or cleanup transaction remains
- **THEN** the capture remains retained

#### Scenario: All obligations complete
- **WHEN** the retired capture has confirmed disconnection and no lease, FD, final-acquisition, or work obligations
- **THEN** it is removed once, the HAL session is deleted safely, and its library can unload only afterward

### Requirement: Teardown is idempotent and preserves ordinary playback cleanup
Repeated stop, removal, disconnect, and completion notifications SHALL NOT duplicate lease release or HAL destruction. Capture-disabled pipelines SHALL retain existing cleanup behavior without a capture registry entry.

#### Scenario: Teardown triggers race
- **WHEN** stop, session destruction, and disconnect target the same capture
- **THEN** they converge on one retirement lifecycle without duplicate release or destruction

#### Scenario: Ordinary pipeline is destroyed
- **WHEN** a capture-disabled pipeline is destroyed
- **THEN** its existing cleanup proceeds without capture retention
