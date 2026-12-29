# Spec Delta

## Purpose

Defines how an opted-in video source is configured and associated with its platform sink before configured READY, without compromising playback compatibility or borrowed-session lifetime.

## ADDED Requirements

### Requirement: Configuration targets the actual platform sink
For capture-enabled video, the server SHALL configure the actual westerossink instance used by that pipeline. It SHALL NOT treat setting capture properties on playbin, an automatic sink container, or another output's sink as successful binding.

#### Scenario: Direct platform sink
- **WHEN** a capture-enabled video source is prepared for playback
- **THEN** its codec, resolution, and session properties are set on that pipeline's actual westerossink instance

#### Scenario: Output uses a sink container
- **WHEN** a capture-enabled output is represented by a container
- **THEN** binding succeeds only on its actual platform sink before that sink's configured NULL-to-READY transition

### Requirement: Sink configuration represents the attached video source
Before configured READY, the server SHALL set the sink's `codec` and `resolution` properties from the attached source using the platform's documented property types and encodings. It SHALL NOT substitute display geometry, pipeline maximum dimensions, or invented codec values for source configuration.

#### Scenario: Video source has valid configuration
- **WHEN** a supported video source supplies valid codec and resolution information
- **THEN** the sink receives that source's codec and resolution in the platform-required representation

#### Scenario: Dolby Vision source
- **WHEN** a supported Dolby Vision source is attached with capture
- **THEN** sink configuration preserves the video-derived codec information required by the platform

#### Scenario: Configuration cannot be represented
- **WHEN** the source's codec or resolution cannot be represented by the required sink contract
- **THEN** capture setup fails explicitly without claiming configured READY

### Requirement: Sink receives a borrowed HAL session
The server SHALL set `rdk-capture-session` as a `G_TYPE_POINTER` carrying the source's non-null borrowed `ICaptureSession *`. It SHALL NOT pass the public capture object, transfer ownership, or create a second HAL session for the sink.

#### Scenario: Valid HAL handle is bound
- **WHEN** the attached capture exposes its valid HAL-session handle
- **THEN** the sink receives that exact handle as a borrowed pointer

#### Scenario: No valid handle is available
- **WHEN** capture was enabled but its HAL-session handle is null or unavailable
- **THEN** capture setup fails without setting a null capture-session property or silently disabling capture

### Requirement: Binding completes before configured NULL-to-READY
The server SHALL complete codec, resolution, and session-property configuration before the actual capture sink's NULL-to-READY transition. Enqueuing setup or observing an earlier generic READY SHALL NOT count as completion. Failure to establish the ordering SHALL fail capture setup.

#### Scenario: Setup is queued
- **WHEN** setup work has been queued but has not completed
- **THEN** the capture sink is not permitted to make its configured NULL-to-READY transition

#### Scenario: Pipeline previously reached unconfigured READY
- **WHEN** playbin reached READY before capture source configuration was available
- **THEN** that event does not establish capture readiness or permit capture admission

#### Scenario: Configuration is complete
- **WHEN** the actual sink has the source codec, resolution, and borrowed session
- **THEN** the server permits its configured NULL-to-READY transition

### Requirement: Each sink has one independent capture association
A capture-enabled sink SHALL be associated only with the capture session of its attached source and pipeline. Reapplying the same session pointer SHALL be idempotent; replacing it with a different session or binding it to another pipeline SHALL fail rather than reassociate a live sink.

#### Scenario: Two pipelines capture independently
- **WHEN** two pipelines each have a capture-enabled video source
- **THEN** each sink receives only its own source's HAL session

#### Scenario: Setup repeats for the same sink
- **WHEN** setup reapplies the same session to an already-associated sink
- **THEN** the association remains unchanged without creating another session

#### Scenario: A different session targets an associated sink
- **WHEN** setup attempts to replace an existing sink's session with another session
- **THEN** setup fails without altering the original association

### Requirement: Borrowed-session lifetime covers sink use
The capture owner SHALL retain the HAL session and its library while the sink can access the borrowed pointer. Sink teardown SHALL NOT invalidate outstanding frame leases; final session destruction SHALL wait for teardown and the longer capture-lifetime obligations.

#### Scenario: Caller releases its attach-side reference
- **WHEN** attach has completed and the caller relinquishes its temporary capture reference
- **THEN** the sink's session remains valid through retained server capture ownership

#### Scenario: Sink is torn down with outstanding frames
- **WHEN** the sink reaches NULL while acquired frames remain outstanding
- **THEN** the session and library remain valid for their matching releases

### Requirement: Setup errors are explicit and follow attach timing
Missing or incompatible required properties, invalid binding, or a failed native NULL-to-READY association SHALL fail capture setup, be logged, and trigger safe rollback without capture writes. After successful attach, the server SHALL notify `PlaybackState::FAILURE` rather than silently continue without requested capture.

#### Scenario: Required property is unavailable or incompatible
- **WHEN** the selected sink lacks a required property or exposes an incompatible property type
- **THEN** capture setup fails with a logged reason and no successful binding is reported

#### Scenario: Native association rejects the session
- **WHEN** the sink rejects native association during NULL-to-READY after attach succeeded
- **THEN** the server rolls back setup and notifies the client with `PlaybackState::FAILURE`

#### Scenario: Setter returns without an acceptance result
- **WHEN** a property setter returns without reporting native association success
- **THEN** the server does not treat that return alone as proof of successful configured READY

### Requirement: Sink binding does not perform pool admission
Sink binding SHALL NOT query HAL capabilities, create a capture pool, or enable capture writes/publication. Those operations SHALL follow successful configured READY through the separate admission path, and public capture operations SHALL remain `SESSION_NOT_READY` until admission succeeds.

#### Scenario: Session property is installed
- **WHEN** configuration and session-property installation complete
- **THEN** no capability query or pool creation is performed by sink setup

#### Scenario: Configured READY completes before admission
- **WHEN** the sink completes configured READY but pool admission is incomplete
- **THEN** capability/acquire operations remain `SESSION_NOT_READY` and capture writes remain disabled

### Requirement: Capture-disabled playback remains compatible
For capture-disabled sources, the server SHALL preserve existing sink selection, configuration, playback controls, and state-transition behavior without requiring capture properties or a HAL session. Capture-enabled setup SHALL preserve unrelated sink controls and platform presentation behavior.

#### Scenario: Ordinary sink lacks capture properties
- **WHEN** a source does not enable capture and its playback sink lacks capture properties
- **THEN** ordinary playback setup proceeds without a capture-property failure

#### Scenario: Playback controls coexist with capture
- **WHEN** capture is enabled with video geometry, immediate-output, or secondary-video settings
- **THEN** binding preserves those controls and the pipeline's existing presentation behavior
