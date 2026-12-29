# Design

## Context

See [proposal.md](./proposal.md) and [the admission specification](./specs/capture-pool-admission/spec.md).

References:

- [VideoFrameCaptureServerDesign.md](../../../../../RDKEMW--30008/origin/docs/VideoFrameCaptureServerDesign.md), sections 2, 4.2, 6-9.
- [SoC capture specification](../../../../../RDKEMW-28972/platform-architecture-docs/working/rialto/soc-specifications/SPECIFICATION-soc-video-frame-capture.md), sections 3.1, 3.2, 4.4, and 7.
- [R3 validation design](../../../../../RDKEMW-30011/rialto/openspec/changes/vfc-hal-record-validation/design.md).
- [R7 sink-wiring design](../../../../../RDKEMW-30015/rialto/openspec/changes/vfc-sink-wiring/design.md).

The current dispatcher forwards pipeline state messages with an owned message reference and suppresses non-pipeline state changes. It does not filter out pipeline READY, so R8 must preserve that behavior rather than forward all child-element events. Generic `HandleBusMessage` currently handles READY by stopping playback-info reporting; it contains no admission logic. The worker's state handler already receives old/new/pending states.

The checkout has no VFC implementation yet. R5 supplies server capture state, R6 source lifetime/identity, R7 configured sink proof, and R3 record validation. Existing `ITimerFactory` supports cancellable one-shot timers. No capture READY budget or retry cadence is established in the current GStreamer headers.

## Goals / Non-Goals

**Goals**

- Admit a validated maximum-sized pool after the configured milestone.
- Bound retries without monopolizing the worker or making HAL calls from timer/bus threads.
- Publish pool/count/readiness as one consistent state transition.
- Make failure and cancellation safe across asynchronous events and retirement.

**Non-Goals**

- Reimplement sink configuration, capture routing, HAL loading, or validation.
- Add pool RPCs/getters, client retry loops, frame serialization, or a new capture business service.
- Retry pool creation, reduce slot counts, or recreate a pool after successful HAL creation.
- Add a HAL cancellation ABI or claim a timer can forcibly interrupt a vendor HAL call.

## Decisions

### D1: Qualify the event with R7 configuration and source identity

Preserve pipeline NULL-to-READY forwarding in `GstDispatcherThread`, including the existing message-ref ownership and unrelated-element filter. Generic `HandleBusMessage` checks `oldState == NULL`, `newState == READY`, the current source/capture identity, and R7's configured sink milestone before requesting admission through the player/capture path. Do not require `pending == VOID_PENDING`: a legitimate upward transition may have PAUSED or PLAYING pending.

An initial unconfigured READY is not sufficient. R7 must arrange a qualifying configured transition/milestone that reaches the worker; an isolated child READY discarded by the current dispatcher cannot substitute for it without an explicit R7/R8 handoff. Do not create a second state trigger based on PAUSED or PLAYING.

Alternative: admit on every READY or forward every child event. Rejected because initial and downward READY events are not setup completion and broad forwarding burdens the worker.

### D2: Keep admission ownership in the existing capture object

Extend R5's server-internal capture state with one admission attempt per capture: waiting/in-progress, admitted, or failed/cancelled, with a pool-call-started marker. Retain validated admission capabilities, the pool, admitted count, deadline, and attempt identity with that capture. The worker coordinates execution; the IPC module owns none of it.

Use R5's serialized HAL path for both capability and pool calls. Guard retirement and state publication with the same capture synchronization. Do not hold registry locks across HAL calls or call back into a locked service.

Alternative: cache pool state in `HandleBusMessage` or a media-type global. Rejected because routing, lifetime, and public readiness belong to the source's capture.

### D3: Use a fixed monotonic budget with one scheduled retry

Use a finite configured budget `T` and positive retry cadence `d`. Record the qualifying milestone time and fix `deadline = start + T` once; count queue/scheduling delay rather than resetting the deadline on worker receipt or duplicate events. R7/event handoff must preserve the attempt identity and timing needed to reject older unconfigured events.

Check `now >= deadline` before every HAL call and before committing admission. On `CAPABILITIES_NOT_AVAILABLE_YET`, schedule one one-shot retry no later than the deadline. Its callback only enqueues the matching worker task; it never accesses the HAL or mutates capture state directly. The worker rechecks deadline, attempt identity, and retirement. Reuse `ITimerFactory`; no busy loop, worker sleep, or new timer service.

Numerical `T`/`d` values are policy tuning not specified by the SDD. Use approved platform settings and validate finite positive values; do not borrow playback-reporting intervals or invent a new configuration subsystem. Tests supply deterministic clock/timer values and assert exact deadline behavior.

Alternative: a fixed retry count or a deadline restarted by each event. Rejected because neither bounds elapsed setup time reliably.

### D4: Validate capabilities and request exactly maximumSlots

Interpret records only after HAL `OK`. Apply R3 validation before using capability limits. `CAPABILITIES_NOT_AVAILABLE_YET` is the only retryable capability result for this path; other statuses terminate setup.

Pass validated `maximumSlots` to `createPool()`, not a policy cap, minimum, FD count, or allocation count. Equal bounds are valid. Mark the pool call started before invoking the HAL so duplicate tasks cannot repeat it.

The SoC specification permits retrying some transient resource failures before successful creation, but the SDD's R8 path specifies one pool call. This design uses that conservative path: any pool failure ends this capture's attempt; it does not retry or reduce the count.

Alternative: decrease the requested capacity on `NO_RESOURCES`. Rejected because the reported maximum is explicitly the supported retention count that preserves normal playback resources.

### D5: Validate then commit pool, count, and readiness atomically

Build temporary output records and apply R3 pool validation after HAL success: exact requested layout count, ordered slot indices, backing sizes within capability maximums, and zero template object IDs. Under capture synchronization, recheck attempt/lifecycle/deadline and publish the validated pool, admission capabilities, admitted count, and ready state together.

A successful HAL pool call is irreversible through another `createPool()` call, even if its output is invalid or the attempt expires. Keep the pool-call marker and fail/roll back rather than retry. Never expose a partially populated count or mark ready before validation.

Retain the initial FD-free layout server-side; it is not a client pool API. Later public `getCapabilities()` remains the R5 HAL/status adapter with the admitted count added, not a cache-only replacement for the specified HAL query. Keep admission metadata separate from new configuration records so older acquired frames retain their descriptions.

Alternative: publish capabilities before pool validation or use initial cached capabilities for every later query. Rejected because admission readiness and current HAL capability reporting are distinct.

### D6: Treat timeout and terminal errors as asynchronous setup failure

On expiry, invalid successful records, terminal HAL errors, or failed retry scheduling, end the attempt once, cancel pending timers, log the stage/status or R3 failed rule, and invoke the existing worker/player rollback path toward NULL. Notify `PlaybackState::FAILURE` if attach already succeeded. Do not authorize writes or return success-shaped admitted state.

HAL calls are synchronous and the ABI offers no cancellation. The deadline bounds scheduling and acceptance, not the execution time of an unresponsive vendor call. If a call returns after expiry, discard readiness publication and safely roll back; do not destroy a session still in use by the call.

Alternative: silently remain `SESSION_NOT_READY` forever or destroy the HAL session from a timeout callback. Rejected for observability and lifetime safety.

### D7: Cancel with identity guards, not timer cancellation alone

On source retirement, pipeline stop, setup failure, or teardown, cancel the timer and invalidate the attempt. Queued callbacks may still run, so each task must verify the original capture/attempt identity and lifecycle before a HAL call or commit. Avoid callbacks holding raw player/context pointers after destruction.

Duplicate events during waiting or after success are no-ops for admission. Later playback or supported resolution changes cannot restart pool creation. Preserve R6/R10's session/lease obligations; cancelled admission does not invalidate matching outstanding releases.

Alternative: trust `cancel()` to remove already queued work or look up a retry by media type. Rejected because a replacement video source could receive stale work.

## Risks / Trade-offs

- **R7's sink milestone does not produce a qualifying pipeline event:** integrate and test an explicit configured-event handoff; never admit on old generic READY.
- **Vendor HAL call blocks beyond the budget:** require the paired HAL's responsiveness; detect expiry on return without claiming forced cancellation.
- **Successful but malformed pool already committed in HAL:** mark the session failed and roll back once; never issue a second pool request.
- **Cancellation races queued retries or results:** use capture/attempt identity and lifecycle guards in addition to timer cancellation.
- **Policy values are deployment-specific:** agree finite budget/cadence values before enabling the feature; boundary tests are parameterized and deterministic.

## Migration Plan

1. Integrate R2-R7 prerequisites and agree finite READY budget/retry cadence with the platform.
2. Add worker admission, timers, validation, atomic publication, and failure/cancellation handling with focused tests.
3. Integrate R9/R10 and verify real frame acquisition/late release and rollback with the paired sink/HAL.
4. Roll back by disabling opt-in and draining existing capture obligations; do not clear admitted pools while frames depend on them.
