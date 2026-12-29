# Spec Delta

## Purpose

Defines how Rialto validates capability, pool, and acquired-frame records returned by the capture HAL before using or exposing them through capture IPC.

## ADDED Requirements

### Requirement: Capability records are validated
Rialto SHALL accept a successful capability record only when its size is at least the record definition size Rialto was built against, `1 <= minimumSlots <= maximumSlots`, and both maximum-content dimensions are non-zero.

#### Scenario: Valid capability limits
- **WHEN** the HAL reports non-zero maximum-content dimensions and `1 <= minimumSlots <= maximumSlots`
- **THEN** Rialto accepts the capability record, including when the two slot limits are equal

#### Scenario: Invalid capability record size
- **WHEN** the HAL reports a record size smaller than Rialto's known capability record
- **THEN** Rialto rejects the record

#### Scenario: Invalid capability limits or dimensions
- **WHEN** the HAL reports a zero minimum, a minimum greater than the maximum, or a zero maximum-content dimension
- **THEN** Rialto rejects the record

### Requirement: Pool records are validated
Rialto SHALL accept a successful pool record only when its layout count equals the requested slot count, each slot index equals its position, each backing size is within the reported maximum, and all template plane object IDs are zero.

#### Scenario: Valid pool record
- **WHEN** the HAL returns the requested number of ordered slot layouts with in-range backing sizes and unbound object IDs
- **THEN** Rialto accepts the pool record

#### Scenario: Invalid pool count or slot index
- **WHEN** the returned layout count differs from the request or a slot index differs from its position
- **THEN** Rialto rejects the pool record

#### Scenario: Invalid pool backing or template identity
- **WHEN** a slot backing size exceeds the capability maximum or a template plane has a non-zero object ID
- **THEN** Rialto rejects the pool record

### Requirement: Frame identity and exported descriptors are consistent
Rialto SHALL accept a successful frame only when its slot is admitted, its acquisition token and object IDs are non-zero, each plane references a listed object, and the exported descriptors contain exactly one valid descriptor for each distinct referenced object without duplicates or unrelated descriptors.

#### Scenario: Multiple planes share one object
- **WHEN** two planes reference the same listed object and exactly one valid descriptor is exported for it
- **THEN** Rialto accepts the frame identity and descriptor mapping

#### Scenario: Planes reference separate objects
- **WHEN** each plane references a distinct listed object and exactly one valid descriptor is exported for each object
- **THEN** Rialto accepts the frame identity and descriptor mapping

#### Scenario: Descriptor mapping is incomplete or inconsistent
- **WHEN** an object descriptor is missing, duplicated, invalid, or unrelated to every plane
- **THEN** Rialto rejects the frame

#### Scenario: Invalid slot, token, or object identity
- **WHEN** the slot is outside the admitted pool or the acquisition token or a referenced object ID is zero
- **THEN** Rialto rejects the frame

### Requirement: Plane layout and ranges are valid
Rialto SHALL validate each frame plane's index and stride against the advertised DRM format and verify its byte range is inside the referenced object without arithmetic overflow.

#### Scenario: Plane range ends at object boundary
- **WHEN** a plane has `offsetBytes <= sizeBytes` and `lengthBytes == sizeBytes - offsetBytes`
- **THEN** Rialto accepts the plane range

#### Scenario: Plane range exceeds object bounds
- **WHEN** the plane offset or length extends beyond its referenced object, including a range that would overflow
- **THEN** Rialto rejects the frame

#### Scenario: Plane index or stride conflicts with format
- **WHEN** a plane index or stride does not conform to the advertised DRM format layout
- **THEN** Rialto rejects the frame

### Requirement: Locked slots have isolated contents
Rialto SHALL reject a frame whose plane range overlaps a plane from a different currently locked slot when both planes reference the same DMA-BUF object.

#### Scenario: Different slots use non-overlapping ranges
- **WHEN** concurrently locked slots share an object but their plane ranges do not overlap
- **THEN** Rialto accepts the frame

#### Scenario: Different slots overlap in one object
- **WHEN** a new frame's plane range overlaps a plane range held by another currently locked slot in the same object
- **THEN** Rialto rejects the frame

### Requirement: Visible region is bounded and non-zero origin is tolerated
Rialto SHALL reject a visible region outside its backing dimensions using overflow-safe checks, but SHALL accept an otherwise valid non-zero origin and log that condition at most once per capture session.

#### Scenario: Visible region is within backing
- **WHEN** the visible region's origin and dimensions fit within the backing dimensions
- **THEN** Rialto accepts the visible region

#### Scenario: Visible region exceeds backing
- **WHEN** the visible region's origin or dimensions extend beyond the backing dimensions
- **THEN** Rialto rejects the frame

#### Scenario: First non-zero visible origin
- **WHEN** an otherwise valid frame in a session has a non-zero visible-region origin
- **THEN** Rialto accepts the frame and logs the condition for that session

#### Scenario: Repeated non-zero visible origin
- **WHEN** another frame in the same session has a non-zero visible-region origin
- **THEN** Rialto accepts the frame without logging the condition again

### Requirement: YUV frames have complete color metadata
Rialto SHALL reject a YUV frame if any required color matrix, sample range, or horizontal or vertical chroma-siting field is unknown; RGB frames MAY report unknown color fields.

#### Scenario: YUV frame has unknown color metadata
- **WHEN** a YUV frame reports an unknown matrix, range, or chroma-siting field
- **THEN** Rialto rejects the frame

#### Scenario: YUV frame has complete color metadata
- **WHEN** a YUV frame reports a known matrix, range, and both chroma-siting values
- **THEN** Rialto accepts the color metadata

#### Scenario: RGB frame has unknown color metadata
- **WHEN** an RGB frame reports unknown color fields
- **THEN** Rialto accepts the color metadata

### Requirement: Invalid HAL records are not exposed as successful capture data
Rialto SHALL report a validation failure as `FATAL_ERROR`, log the failed rule, and SHALL NOT expose the invalid record as successful capture IPC data.

#### Scenario: Invalid capability or pool record
- **WHEN** a successful HAL capability or pool result fails validation
- **THEN** Rialto reports `FATAL_ERROR`, logs the failed rule, and does not report the record as valid

#### Scenario: Invalid acquired frame
- **WHEN** an acquired frame fails validation before IPC serialization
- **THEN** Rialto reports `FATAL_ERROR`, logs the failed rule, and does not include the frame metadata or descriptors in a successful IPC response
