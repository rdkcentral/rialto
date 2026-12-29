# Spec Delta

## Purpose

Defines the server capture object, its main-thread execution, source-scoped lookup and routing, and the thin IPC module that exposes capture RPCs.

## ADDED Requirements

### Requirement: Capture object runs on the main thread
`VideoFrameCaptureServerInternal` SHALL obtain the main thread from `IMainThreadFactory`, register a client at construction, run every public operation as a main-thread task, and unregister during destruction. Construction SHALL fail if no main thread is available.

#### Scenario: Public call is serialized
- **WHEN** a public capture method is called from an IPC thread
- **THEN** its implementation runs as a main-thread task for the capture's client ID and the caller waits for the result

#### Scenario: Main thread unavailable
- **WHEN** the factory returns no main thread
- **THEN** construction throws and no capture is created

### Requirement: Capabilities are gated on admission
The capture SHALL return `SESSION_NOT_READY` from `getCapabilities()` until pool admission completes, and afterwards SHALL return mapped HAL capabilities including the admitted slot count. HAL and public statuses SHALL be mapped explicitly, and outputs SHALL be unchanged on failure.

#### Scenario: Query before admission
- **WHEN** capabilities are requested before admission
- **THEN** the result is `SESSION_NOT_READY`

### Requirement: Captures are found by session and source
The server SHALL locate a capture by `(session_id, source_id)` through the pipeline and service. Unknown sessions, unknown sources, non-video sources, and sources without capture enabled SHALL be rejected, and one pipeline SHALL NOT reach another pipeline's capture.

#### Scenario: Source without capture
- **WHEN** a request names a source with capture disabled
- **THEN** it is rejected and no capture is created

### Requirement: Release survives retirement
After a source is retired or its session destroyed, `MediaPipelineService` SHALL keep release reachable by `(session_id, source_id)` while rejecting new capabilities and acquire requests.

#### Scenario: Late release
- **WHEN** a release request arrives after the pipeline was destroyed
- **THEN** it is routed to the retired capture

### Requirement: IPC module is a transport adapter
`VideoFrameCaptureModuleService` SHALL be registered through the existing session-management path, serve only `getCapabilities`, `acquireCurrentFrame` and `releaseFrame`, delegate to `MediaPipelineService`, and own no capture state. It SHALL verify the client owns the session and report IPC failures separately from capture statuses.

#### Scenario: Wrong client
- **WHEN** a client that does not own the session sends a capture request
- **THEN** the module fails the request without calling the capture
