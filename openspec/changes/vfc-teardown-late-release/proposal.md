# VFC Teardown and Late Release (R10)

## Why

Source removal and playback teardown must not destroy a HAL session still borrowed by a sink or protecting acquired frame contents. Active pipeline destruction currently removes the routing owner, so retired captures need independent ownership and an authorized release-only route until every teardown obligation is resolved.

## What Changes

- Retire captures before removing active ownership, blocking new capability/acquire operations while preserving matching releases.
- Retain captures in the existing pipeline service under original `(session_id, source_id)` identity, with client ownership recorded independently of active playback sessions.
- Transfer ownership before `destroySession()` or bulk pipeline clearing discards active routing; do not retain an entire playback pipeline merely to release a frame.
- Confirm actual sink NULL/native disconnection rather than treating a state-change request or GStreamer object unref as completion.
- Cancel and drain admission retries, queued work, in-flight HAL calls, response/FD transactions, and callbacks before final destruction.
- Explicitly abandon any unconsumed final acquisition opportunity on retirement; do not add a post-retirement acquire API.
- Destroy the wrapper-owned HAL session only after sink disconnection, resolved locks/work, and completed owned-FD cleanup; keep its library loaded through deletion.
- Apply the selected disconnect policy: retain leases until explicit cleanup confirms downstream use ended; never force release solely because of disconnect or timeout.
- Log teardown/release failures and retain unresolved ownership rather than reporting successful cleanup.

## Capabilities

### New Capabilities

- `capture-retirement-lifetime`: Defines release-only retention, authorized late routing, teardown completion, disconnect cleanup, and final HAL/library destruction.

### Modified Capabilities

None. This checkout has no existing main OpenSpec specifications. R9's frame-release contract remains unchanged; this capability supplies its retirement lifetime.

## Impact

Affected areas are `MediaPipelineService` and its internal interface, `MediaPipelineServerInternal`, GStreamer stop/termination completion, capture lifecycle state, and session-management/client-disconnect integration, with corresponding mocks and tests.

R10 depends on R2 wrapper ownership, R5 routing/capture state, R6 retirement, R7 sink binding, R8 cancellation, and R9 lease/send completion. R1 transport ownership must remain valid while pending replies drain. The IPC module remains a transport adapter, not a second capture registry. No public API, wire acknowledgement, capture destroy RPC, or pool getter is introduced.
