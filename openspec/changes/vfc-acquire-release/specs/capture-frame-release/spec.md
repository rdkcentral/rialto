# Spec Delta

## Purpose

Defines server lease ownership and token-matched release so each acquired lock survives FD transfer, reconfiguration, and retirement until safely resolved.

## ADDED Requirements

### Requirement: Successful acquisition retains the original HAL lease
Each HAL-success acquisition SHALL retain one original frame record and release obligation under its capture, slot, and opaque token until successful release or explicit protocol cleanup. Non-OK HAL acquisitions SHALL create no obligation. Tokens SHALL NOT be reconstructed, reused, or inferred from FD/object identity.

#### Scenario: Frame is delivered
- **WHEN** an acquisition response is sent successfully
- **THEN** the server retains its original HAL record and token until the client finishes downstream use and releases it

#### Scenario: HAL acquisition fails atomically
- **WHEN** the HAL returns a non-OK acquisition result
- **THEN** the server creates no new lease and makes no release call for that failed HAL attempt

### Requirement: Release must match the original acquisition
The server SHALL validate the owning client/session/source, slot, token, and any required approved wire identity against one retained lease before invoking HAL release on its original record. Unknown, duplicate, stale, zero-token, or mismatched releases SHALL return the appropriate failure without releasing another lease.

#### Scenario: Matching release arrives
- **WHEN** the request matches the original capture and retained slot/token identity
- **THEN** the server invokes HAL release on that original record

#### Scenario: Slot is reused with a new token
- **WHEN** a stale request supplies an earlier token for a slot now held by another acquisition
- **THEN** the request fails without releasing the newer acquisition

#### Scenario: Duplicate or zero-token release
- **WHEN** a release repeats a successfully resolved lease or supplies a zero token
- **THEN** it is rejected without another HAL release of that lease

### Requirement: Release bookkeeping changes only after HAL success
On release `OK`, the server SHALL remove the resolved lease and its locked-range tracking exactly once. On non-OK release, it SHALL preserve the original record and outstanding obligation, map/log the failure, and prevent slot reuse through server cleanup. A failed release SHALL NOT be treated as successful cleanup.

#### Scenario: Release succeeds
- **WHEN** HAL release returns `OK` for the matching lease
- **THEN** the server removes that lease and its validation range tracking once

#### Scenario: Release fails
- **WHEN** HAL release returns a non-OK status for a retained valid lease
- **THEN** the lease remains outstanding for a later valid release or explicit cleanup resolution

### Requirement: Failed downstream delivery unwinds its acquisition
After HAL success, rejected validation or failed serialization/transfer SHALL close owned FDs and attempt serialized release of the undelivered original acquisition when it has usable release identity. Cleanup SHALL retain unresolved obligations and report errors explicitly; it SHALL NOT synthesize identity or drop state if HAL release fails.

#### Scenario: Invalid frame has usable slot and token
- **WHEN** validation rejects a successful acquisition with usable release identity
- **THEN** owned descriptors are cleaned up and its original record is submitted for release without delivering it

#### Scenario: Cleanup release fails
- **WHEN** release of an undelivered acquisition returns non-OK
- **THEN** the server logs the cleanup failure and retains the obligation for explicit lifecycle cleanup

#### Scenario: Vendor record has unusable release identity
- **WHEN** a malformed HAL-success record cannot identify a safe matching release
- **THEN** the server reports a fatal validation/cleanup error, closes owned FDs, and retains safe session ownership for explicit teardown resolution without inventing a token

### Requirement: Retirement preserves matching releases
Retirement or pipeline stopping SHALL block new acquisitions but permit matching releases for retained leases. With R10 retention, late releases SHALL remain routable by their original session/source after active pipeline destruction. Reconfiguration SHALL NOT invalidate older leases.

#### Scenario: Release follows source retirement
- **WHEN** the client releases a retained frame after its source is removed
- **THEN** the release reaches that original retired capture

#### Scenario: Release follows pipeline destruction
- **WHEN** a matching late release arrives after active pipeline destruction
- **THEN** R10's release-only route selects the original capture and retains ownership until resolution

#### Scenario: Release follows configuration change
- **WHEN** a retained older frame is released after layout or colour configuration changes
- **THEN** its original record/token is released without interpreting it through the newer frame or pool

### Requirement: HAL operations and final cleanup are serialized
Acquisition, matching release, and failed-delivery cleanup SHALL use the same per-session serialized HAL path. Concurrent release requests SHALL NOT invoke duplicate releases of one lease, and capture/session destruction SHALL NOT overlap an in-flight HAL operation.

#### Scenario: Two matching requests race
- **WHEN** concurrent requests attempt to release the same lease
- **THEN** they cannot overlap HAL release, and after one succeeds the other is rejected

#### Scenario: Cleanup overlaps teardown
- **WHEN** failed-delivery cleanup is pending during teardown
- **THEN** the session remains alive and serialized cleanup completes or is explicitly resolved before destruction
