# Spec Delta

## MODIFIED Requirements

### Requirement: HAL interface matches the SoC specification
Rialto SHALL use the capture HAL interface exactly as the SoC capture specification defines it: `ICaptureSession` with `getCapabilities`, `createPool`, `acquireCurrentFrame` and `releaseFrame`, a virtual destructor, and the `CaptureStatus` values `OK`, `NO_NEW_FRAME`, `UNSUPPORTED`, `INVALID_ARGUMENT`, `NO_RESOURCES`, `NO_FRAME`, `FATAL_ERROR` and `SESSION_NOT_READY`, with the same value types and field layout.

#### Scenario: Vendor library built against the interface
- **WHEN** a vendor library is compiled against Rialto's capture HAL header
- **THEN** Rialto can call every operation of a session that library creates and receives each `CaptureStatus` value unchanged

#### Scenario: Not-ready value keeps its number
- **WHEN** a vendor library built against the v0.94 or later header returns `SESSION_NOT_READY`
- **THEN** Rialto receives the value 7, the same value the earlier `CAPABILITIES_NOT_AVAILABLE_YET` name had
