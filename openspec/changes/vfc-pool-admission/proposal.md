# VFC Pool Admission (R8)

## Why

A capture-enabled source is not ready merely because its pipeline reaches generic READY. Rialto must query configured HAL limits and admit a validated pool within a bounded setup window before reporting capture readiness or permitting frame acquisition.

## What Changes

- Preserve the configured NULL-to-READY event through the GStreamer dispatcher and handle admission on the worker path, using R7's source/sink configuration gate.
- Query HAL capabilities through the R5 capture implementation and validate successful records with R3.
- Retry only `CAPABILITIES_NOT_AVAILABLE_YET` within one finite READY budget, without blocking the worker or restarting the deadline on duplicate events.
- Request exactly `maximumSlots`, including when minimum and maximum are equal, and call `createPool()` once for the capture's admission attempt.
- Validate and cache the returned FD-free pool and admitted count in server-owned capture state; publish readiness only after complete successful admission.
- Keep pre-admission public capability/acquire operations at `SESSION_NOT_READY`; after admission, report HAL limits plus Rialto's admitted slot count through the existing public contract.
- On timeout, invalid records, or non-retryable setup failure, log, roll back partial setup, and notify `PlaybackState::FAILURE` after successful attach.
- Cancel stale admission work on retirement/stop/teardown and retain existing frame-lifetime obligations.

## Capabilities

### New Capabilities

- `capture-pool-admission`: Defines configured-READY admission, bounded capability retries, maximum-slot reservation, validated pool publication, and setup failure behavior.

### Modified Capabilities

None. This checkout has no existing main OpenSpec specifications.

## Impact

Affected areas include `GstDispatcherThread`, generic `HandleBusMessage`, `GstGenericPlayer` worker/timer plumbing, and R5's server capture/internal interface and state, with associated factories, mocks, and tests. Reuse the existing timer factory and R3 validators.

R8 depends on R2's HAL types/ownership, R3 validation, R4/R5 capture contracts, R6 lifecycle, and R7's configured sink association. R9 consumes admitted state for acquisition; R10 retains sessions through teardown and late release. No public pool getter, pool IPC, new public interface, or extra HAL loader is introduced.
