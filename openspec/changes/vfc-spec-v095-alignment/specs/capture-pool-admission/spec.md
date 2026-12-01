# Spec Delta

## MODIFIED Requirements

### Requirement: Admission follows configured READY
For every capture commit whose sink reached configured PAUSED, the server SHALL run admission synchronously on the same `allSourcesAttached()` call, before shipping setup is scheduled. `allSourcesAttached()` SHALL return `true` only if admission succeeds.

#### Scenario: Successful admission
- **WHEN** a clear video pipeline with an attached capture calls `allSourcesAttached()` and the fake HAL reports valid capabilities
- **THEN** the HAL `createPool()` is called once and `allSourcesAttached()` returns `true`

#### Scenario: Admission refused
- **WHEN** any admission step fails
- **THEN** `allSourcesAttached()` returns `false`, the sink is returned to NULL, the HAL session is deleted afterwards and the application may call `allSourcesAttached()` again

### Requirement: Capabilities query with a retry window
Admission SHALL call the HAL `getCapabilities()`. While the HAL answers `SESSION_NOT_READY`, admission SHALL retry until the PAUSED budget expires (`RIALTO_VIDEO_FRAME_CAPTURE_PAUSED_TIMEOUT_MS`, default 5000 ms, read at each admission), and then fail with an error log that names the case. Any other non-`OK` result SHALL fail at once.

#### Scenario: HAL ready on a later try
- **WHEN** the HAL answers `SESSION_NOT_READY` twice and then `OK`
- **THEN** admission continues with the third answer

#### Scenario: HAL never ready
- **WHEN** the HAL answers `SESSION_NOT_READY` until the PAUSED budget, set to 200 ms, expires
- **THEN** admission fails after about 200 ms and the log says the HAL never became ready at configured PAUSED

#### Scenario: HAL error
- **WHEN** the HAL `getCapabilities()` returns `FATAL_ERROR`
- **THEN** admission fails without retrying and `createPool()` is not called

#### Scenario: Invalid budget
- **WHEN** `RIALTO_VIDEO_FRAME_CAPTURE_PAUSED_TIMEOUT_MS` is not a positive number of milliseconds
- **THEN** a warning is logged and the budget is 5000 ms
