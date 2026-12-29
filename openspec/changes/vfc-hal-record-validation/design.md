# Design

## Context

See [proposal.md](./proposal.md) for the motivation and [spec.md](./specs/capture-record-validation/spec.md) for the acceptance contract. R2 supplies the HAL record types. The SoC VFC specification defines the capability, pool, frame, range, FD, and color constraints; R8 and R9 will call the validator before admitting pools or returning acquired frames through IPC.

The validator must not own HAL sessions or IPC state. A malformed acquired frame can already hold a HAL slot and exported descriptors; the R9 acquisition path remains responsible for releasing that slot and cleaning up its FDs after validation fails.

## Goals / Non-Goals

**Goals:**
- Make HAL record validation independently unit-testable before the full capture flow is available.
- Apply the same validation rules at capability, pool, and acquired-frame boundaries.
- Make each failure identify the rule that rejected the record.
- Track the byte ranges of accepted frames while their slots are locked, so cross-slot isolation can be checked.

**Non-Goals:**
- Invoke HAL operations, release frames, close descriptors, or serialize IPC from the validator.
- Perform GPU-dependent format import checks.
- Change public API or protobuf structures.
- Implement capture readiness, pool admission, or acquisition/release routing owned by R8/R9.

## Decisions

### D1: Return a structured validation result

Validation returns a result containing success/failure and a stable rule identifier; frame validation may additionally report a non-zero-origin warning. Callers map failures to `FATAL_ERROR` and log the rule.

This keeps the validator independent from logging, IPC, and HAL status types while making failures actionable and test assertions specific. Returning only `bool` was rejected because it hides which contract a vendor record violated.

### D2: Separate capability, pool, and frame checks

Use distinct validation entry points for capabilities, pool layouts, and acquired frames. Capability and pool checks are record-local. Frame checks receive the admitted pool/capabilities and the active locked-range context needed for cross-slot validation.

This makes call sites align with the data's lifecycle and allows R8 and R9 to adopt the corresponding validation independently. One generic record checker was rejected because it obscures the different context and invariants of each record type.

### D3: Validate only successful HAL outputs and do not mutate valid records

Run record validation only when the corresponding HAL operation returns success. On success, the validator inspects records without rewriting their fields. Non-success HAL statuses retain their existing handling.

This avoids interpreting partially written output records as valid data and preserves the exact frame metadata that downstream serialization receives.

### D4: Use overflow-safe range arithmetic

For each plane, first require `offsetBytes <= sizeBytes`, then require `lengthBytes <= sizeBytes - offsetBytes`. Validate visible-region bounds with the equivalent subtraction form, and validate plane index/stride against the advertised DRM format.

Subtraction checks avoid wrapping untrusted unsigned offsets and lengths. Computing `offsetBytes + lengthBytes` first was rejected because it can overflow before the comparison.

### D5: Keep locked plane ranges per capture session

Track accepted frame ranges by DMA-BUF object identity and slot while acquisitions remain locked. Compare a new frame's planes only with ranges from different currently locked slots that reference the same object. Remove a slot's ranges on its matching release. When DMA-BUF identities are flushed, start a new identity generation for range comparisons while retaining outstanding release obligations separately.

This checks the overlap rule without conflating object IDs with FD numbers or slot indices. The flushed flag invalidates the current object-identity mapping, so range comparisons must not treat a reused numeric object ID as the same identity across generations.

### D6: Validate color by DRM format and tolerate visible-origin warnings

Use DRM format classification to require known matrix, range, and chroma-siting values for YUV frames; RGB frames may use unknown values. Treat an unrecognized format conservatively for color validation. A bounds-valid non-zero visible-region origin produces a warning result, not a validation failure; the session-level caller logs it once and leaves the record unchanged.

This follows the agreed R3 origin policy while preserving the record received from the HAL. Rejecting solely because the origin is non-zero was rejected; applying crop offsets by changing plane metadata is outside validation and can be incorrect for tiled or compressed layouts.

### D7: Keep cleanup and failure propagation with the caller

The validator reports a failed rule but does not release a HAL frame or close FDs. R8/R9 callers convert failed successful records to `FATAL_ERROR`, prevent invalid records from reaching successful IPC responses, and perform any required rollback or resource cleanup.

This keeps resource ownership with the code that performed the HAL operation. Having a pure validation helper perform cleanup would couple it to session and transport lifecycles.

## Risks / Trade-offs

- **A malformed record passes because a check is incomplete** → Derive checks from the SoC record contract and use table-driven boundary tests for every rule.
- **A strict color/layout check rejects a supported vendor format** → Keep format classification explicit and test all formats declared by the HAL integration.
- **A returned frame is rejected after acquiring a slot** → Ensure the R9 caller releases the slot and closes owned descriptors on validation failure.
- **A reused object ID is compared with a stale range after invalidation** → Scope range comparisons to an identity generation and keep release bookkeeping independent.

## Migration Plan

1. Add the validator and its test suite against the R2 HAL types.
2. Validate capabilities and pool records at R8 admission; reject invalid results before marking the session ready.
3. Validate acquired frames at R9 before building the success IPC response; on rejection, return `FATAL_ERROR` and clean up the acquisition.
4. Run table-driven validator tests and the affected R8/R9 integration tests before enabling the IPC path.

No client migration is needed. Rollback removes the validator calls and helper together; the HAL and IPC contracts remain unchanged.
