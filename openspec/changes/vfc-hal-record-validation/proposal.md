# VFC-HAL-Record-Validation (R3)

## Why

Capture HAL records are vendor-provided and can contain invalid limits, layout ranges, object identities, or exported descriptors. Rialto must validate those records before capture data is serialized to IPC so malformed metadata or backing references cannot reach client-side graphics import.

## What Changes

- Validate successful capability records for ABI record size, slot-limit ordering, and non-zero maximum content dimensions.
- Validate pool records against the requested slot count and capabilities, including slot ordering, backing dimensions, and unbound template object IDs.
- Validate each successful acquired-frame record before IPC for slot/token identity, object/plane/FD mapping, plane and visible-region bounds, cross-slot isolation, and required color metadata.
- Report malformed records as `FATAL_ERROR` and log the failed validation rule.
- Accept an otherwise in-bounds non-zero visible-region origin, log it once per capture session, and continue the frame through the existing capture path.
- Keep HAL calls, IPC serialization, graphics import, and failed-acquisition resource cleanup in their owning R2/R8/R9 tasks.

## Capabilities

### New Capabilities

- `capture-record-validation`: Defines which capability, pool, and frame records Rialto accepts from the HAL before using or exposing them, and the failure behavior for invalid records.

### Modified Capabilities

None.

## Impact

The change adds a server-side validation component and focused unit tests using the HAL record types supplied by R2. The R8 pool-admission and R9 acquire/IPC paths consume the validation results. No public API or protobuf changes are required.
