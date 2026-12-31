# Spec Delta

## Purpose

Provides Rialto server components with a vendor-isolated capture HAL session contract and controls when the HAL library is loaded and how long it remains available.

## ADDED Requirements

### Requirement: Vendor-isolated capture session contract
The wrapper layer SHALL expose capture-session operations through a Rialto-owned interface so server components do not need to include vendor-specific HAL headers.

#### Scenario: Server uses the wrapper contract
- **WHEN** a Rialto server component uses capture-session operations
- **THEN** it SHALL depend on the wrapper interface rather than a vendor HAL header

### Requirement: Capture HAL library loads on demand
The system SHALL NOT load the capture HAL library during ordinary Rialto startup and SHALL load it only when a capture session is explicitly requested.

#### Scenario: Rialto starts without capture
- **WHEN** Rialto starts and no capture session is requested
- **THEN** the capture HAL library SHALL remain unloaded

#### Scenario: Capture session is requested
- **WHEN** a caller requests creation of a capture session
- **THEN** the wrapper SHALL attempt to load the capture HAL library and create the session

### Requirement: HAL load and session creation failures are explicit
The wrapper SHALL report failure and return no usable capture session when the HAL library cannot be loaded or the vendor cannot create a session.

#### Scenario: HAL library is unavailable
- **WHEN** capture-session creation is requested and the HAL library cannot be loaded
- **THEN** the wrapper SHALL report failure and SHALL NOT return a usable session

#### Scenario: Vendor session creation fails
- **WHEN** the HAL library loads but the vendor session cannot be created
- **THEN** the wrapper SHALL report failure and SHALL NOT return a usable session

### Requirement: HAL library lifetime covers all live sessions
The wrapper SHALL keep the HAL library loaded until every session created from it has been destroyed, and SHALL destroy each session before unloading the library.

#### Scenario: One of multiple sessions is released
- **GIVEN** multiple capture sessions were created from the loaded HAL library
- **WHEN** one session is destroyed while another remains live
- **THEN** the HAL library SHALL remain loaded for the remaining session

#### Scenario: Final session is released
- **GIVEN** no capture sessions remain live
- **WHEN** the final session is destroyed
- **THEN** the wrapper MAY unload the HAL library after the session has been destroyed
