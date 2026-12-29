# Spec Delta

## Purpose

Defines server-side admission of a capture pool after configured READY, with bounded capability retries and validated publication before capture becomes available.

## ADDED Requirements

### Requirement: Admission follows configured NULL-to-READY
The server SHALL begin admission only for an enabled, non-retired capture whose source codec/resolution and sink-session binding were completed before its configured NULL-to-READY transition. Generic unconfigured READY, unrelated element events, and PAUSED-to-READY SHALL NOT begin admission.

#### Scenario: Configured transition arrives
- **WHEN** a matching NULL-to-READY event arrives after source configuration and sink binding
- **THEN** the server starts admission for that source's capture

#### Scenario: Initial unconfigured READY
- **WHEN** the pipeline reaches READY before the enabled source's sink configuration is complete
- **THEN** no capture admission starts

#### Scenario: Unrelated or downward transition
- **WHEN** an unrelated element changes state or the pipeline moves from PAUSED to READY
- **THEN** that event does not start capture admission

### Requirement: HAL admission runs on the worker path
The dispatcher SHALL preserve and forward the qualifying event without querying capabilities or creating a pool. Admission HAL calls SHALL execute through the worker path and SHALL be serialized with other operations on the same capture session.

#### Scenario: Dispatcher receives configured READY
- **WHEN** the dispatcher receives the qualifying event
- **THEN** it forwards work without invoking an admission HAL operation on the bus-dispatch thread

#### Scenario: Worker handles admission
- **WHEN** the queued admission work executes
- **THEN** capability and pool calls use the matching capture's serialized HAL path

### Requirement: Capability retries share one finite READY budget
The server SHALL retry `CAPABILITIES_NOT_AVAILABLE_YET` only before a fixed monotonic deadline for the admission attempt. Duplicate events SHALL NOT extend the budget. Retry scheduling SHALL yield the worker, and no new admission HAL call SHALL start at or after the deadline.

#### Scenario: Capabilities become available before the deadline
- **WHEN** an initial capability query returns `CAPABILITIES_NOT_AVAILABLE_YET` and a scheduled retry returns valid capabilities before the deadline
- **THEN** admission proceeds without resetting the deadline

#### Scenario: Deadline is reached
- **WHEN** the budget expires before admission completes
- **THEN** setup fails and no further capability or pool call starts

#### Scenario: Retry becomes due exactly at the deadline
- **WHEN** a retry executes at the deadline
- **THEN** it fails the expired attempt without querying the HAL

#### Scenario: Another READY notification arrives while waiting
- **WHEN** a duplicate event arrives during capability retry
- **THEN** the existing deadline and single scheduled retry remain unchanged

### Requirement: Non-retryable capability failures stop admission
A capability result other than `OK` or `CAPABILITIES_NOT_AVAILABLE_YET` SHALL terminate admission without pool creation. Only successful outputs SHALL be interpreted or cached.

#### Scenario: Capability query returns a terminal error
- **WHEN** the HAL returns a non-retryable capability status
- **THEN** admission fails without a pool request or successful capability publication

### Requirement: Successful capability records are validated
The server SHALL apply R3 capability validation before requesting a pool, including record size, non-zero maximum-content dimensions, and `1 <= minimumSlots <= maximumSlots`. Invalid successful records SHALL produce a logged `FATAL_ERROR` admission failure.

#### Scenario: Valid capability limits
- **WHEN** a successful capability record satisfies the validation contract
- **THEN** it is accepted for the pool request

#### Scenario: Malformed successful capabilities
- **WHEN** a successful record has an invalid size, zero dimension, or invalid slot range
- **THEN** the server fails admission with `FATAL_ERROR` and does not call pool creation

### Requirement: Admission requests the maximum slot count once
The server SHALL request exactly `maximumSlots` from validated configured capabilities and SHALL make at most one pool-creation call for that capture's admission attempt. It SHALL NOT silently reduce the count, retry a failed pool request, or recreate a successfully created pool.

#### Scenario: Capability range has distinct endpoints
- **WHEN** validated capabilities report a minimum less than the maximum
- **THEN** the pool request uses the maximum

#### Scenario: Capability range has equal endpoints
- **WHEN** validated capabilities report equal minimum and maximum slot counts
- **THEN** the server requests that count

#### Scenario: Pool creation fails
- **WHEN** pool creation returns a non-OK result
- **THEN** admission fails without another pool request or a smaller-count fallback

#### Scenario: Duplicate event after pool creation
- **WHEN** a READY notification repeats after a successful pool call
- **THEN** no further pool call is made for that session

### Requirement: Validated pool state is published atomically
The server SHALL validate a successful pool against the requested count and capabilities before caching it with the admitted count and publishing readiness. Invalid or failed outputs SHALL NOT become admitted state. Pool-creation success followed by validation failure SHALL NOT permit another pool call.

#### Scenario: Pool record is valid
- **WHEN** the successful pool has the requested layout count, ordered slots, valid backing dimensions, and unbound template object IDs
- **THEN** the server caches the pool and admitted count together and marks admission successful

#### Scenario: Pool record is malformed
- **WHEN** a successful pool fails R3 validation
- **THEN** admission fails with logged `FATAL_ERROR`, no admitted state is published, and pool creation is not retried

#### Scenario: HAL output arrives after the deadline
- **WHEN** an admission HAL call completes after the budget has expired
- **THEN** its output does not publish capture readiness and the server rolls back setup

### Requirement: Public capture readiness depends on admission
Before admission succeeds, public capability/acquire operations SHALL return `SESSION_NOT_READY`. After admission, a successful public capability result SHALL report HAL limits plus the admitted slot count. A capability query SHALL NOT allocate a pool, and no public pool getter or pool-layout IPC SHALL be added.

#### Scenario: Query while waiting for capabilities
- **WHEN** a client queries capabilities or acquires a frame during admission
- **THEN** it receives `SESSION_NOT_READY` without successful capture data

#### Scenario: Query after admission
- **WHEN** a public capability query succeeds after validated admission
- **THEN** its result contains the HAL limits and the admitted count equal to the requested maximum

### Requirement: Setup failure rolls back and notifies playback failure
Timeout, invalid records, pool failure, or retry-scheduling failure SHALL terminate admission, cancel pending retries, log the reason, and safely roll back setup without authorizing capture writes. If attach already succeeded, the server SHALL notify `PlaybackState::FAILURE`.

#### Scenario: READY budget expires after attach
- **WHEN** admission times out after successful attachment
- **THEN** the client receives playback failure and partial setup is rolled back

#### Scenario: Retry cannot be scheduled
- **WHEN** the server cannot schedule a required capability retry
- **THEN** it reports setup failure rather than remaining indefinitely not ready

### Requirement: Lifecycle changes invalidate pending admission work
Retirement, stop, or teardown SHALL cancel pending admission and prevent stale events, retries, or in-flight results from publishing readiness or acting on a replacement source. Cancellation SHALL preserve existing session and frame-release lifetime obligations.

#### Scenario: Source is removed while retry is pending
- **WHEN** an enabled source is retired before its scheduled retry executes
- **THEN** the retry performs no HAL work and cannot admit that capture or a replacement source

#### Scenario: Result arrives after retirement
- **WHEN** an in-flight admission call completes after its capture was retired
- **THEN** the result does not publish readiness or invalidate outstanding release obligations

### Requirement: Successful admission is durable and source-scoped
An admitted pool SHALL remain server-owned for its capture session, independent of duplicate events, later playback transitions, or supported configuration changes. Admission state SHALL NOT be shared between pipelines or overwrite metadata required by retained frames.

#### Scenario: Playback resumes or configuration changes
- **WHEN** an already-admitted capture undergoes later playback transitions or a supported configuration change
- **THEN** it retains its admitted count without repeating pool creation or overwriting older retained-frame metadata

#### Scenario: Two pipelines are admitted
- **WHEN** two enabled sources in different pipelines reach configured READY
- **THEN** each uses its own HAL capabilities, pool, deadline, and admitted state

### Requirement: Capture-disabled playback does not perform admission
The server SHALL preserve existing playback state handling for capture-disabled pipelines without capability queries, admission timers, or pool creation.

#### Scenario: Ordinary pipeline reaches READY
- **WHEN** a pipeline without enabled capture reaches READY
- **THEN** existing READY handling proceeds with no capture admission work
