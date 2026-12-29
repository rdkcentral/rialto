# Tasks

## 1. Prerequisites and configured event

- [ ] 1.1 Integrate R2-R7's capture session, validators, source sidecar, retirement gate, and configured sink milestone; agree finite READY budget/cadence values and verify the dependent interfaces/mocks compile without duplicate capture contracts.
- [ ] 1.2 Preserve pipeline NULL-to-READY delivery and message-reference ownership in `GstDispatcherThread`; extend dispatcher tests for configured READY forwarding, no bus-thread HAL calls, unchanged child-event filtering, and message lifetime.
- [ ] 1.3 Qualify admission in generic `HandleBusMessage` using old/new states and R7's current configured source identity; extend existing task tests for initial unconfigured READY, PAUSED-to-READY, stale/wrong-source events, capture-disabled playback, and a valid upward transition with PAUSED pending.
- [ ] 1.4 Document the configured event/identity/timing handoff in directly related internal interfaces; verify the dispatcher-to-worker test demonstrates that R7 configuration completes before admission begins.

## 2. Bounded capability queries

- [ ] 2.1 Add admission attempt/deadline state to R5's server capture and execute queries through its serialized HAL path; add focused server main/GStreamer tests proving correct source/session selection and no overlapping HAL calls.
- [ ] 2.2 Reuse `ITimerFactory` for one-shot retries whose callbacks enqueue worker work only; add deterministic tests for delayed capability success, one pending retry, positive cadence, duplicate events not resetting the deadline, and no worker blocking.
- [ ] 2.3 Enforce monotonic budget checks before calls and result publication; test immediately before, exactly at, and after expiry, including queue delay and a HAL result returned after expiry.
- [ ] 2.4 Consume only `OK` outputs, apply R3 capability validation, and stop on other terminal statuses; add tests for equal valid limits, invalid size/limits/dimensions, unchanged failure outputs, and no pool call after rejection.
- [ ] 2.5 Update internal budget/retry documentation to state approved values and synchronous HAL timeout limitations; verify tests exercise the actual configured thresholds rather than a retry-count proxy.

## 3. Pool creation and publication

- [ ] 3.1 Call `createPool(maximumSlots)` once with a pre-call guard; add capture tests for unequal/equal bounds, duplicate tasks, terminal pool failure including `NO_RESOURCES`, and no smaller-count fallback or retry.
- [ ] 3.2 Validate successful pool outputs with R3 and atomically cache pool/capabilities/count before ready publication; add tests for exact layouts/order/backing/template IDs and invalid successful pools never becoming ready or causing another pool call.
- [ ] 3.3 Add admitted count to the existing R5 public capability result while preserving HAL status/query behavior; test pre-admission `SESSION_NOT_READY`, successful admitted reporting, and no pool getter/IPC or capability-triggered allocation.
- [ ] 3.4 Preserve durable admission across duplicate events and supported configuration changes without overwriting retained-frame metadata; add tests for no repeated pool creation and independent state in two pipelines.
- [ ] 3.5 Update capture-internal ownership/readiness comments; verify no observable ready state contains an unvalidated pool or partial admitted count.

## 4. Failure, cancellation, and teardown coordination

- [ ] 4.1 Roll back terminal setup failures and notify `PlaybackState::FAILURE` after attach, using precise status/rule logging; add tests for budget expiry, pool failure, malformed records, timer creation/enqueue failure, and one terminal failure action without capture writes.
- [ ] 4.2 Cancel and invalidate admission on retire/stop/teardown and guard queued work/results by capture/attempt identity; add tests for timer cancellation, late callbacks, in-flight completion, and remove/re-attach without acting on a replacement source.
- [ ] 4.3 Preserve R6/R10 ownership until native use and outstanding leases end; add lifecycle tests proving timeout/cancellation does not destroy an in-use HAL session or invalidate a matching release obligation, and document the handoff at changed interfaces.

## 5. Integration verification

- [ ] 5.1 Run `./build_ut.py -s servergstplayer servermain` with existing build prerequisites; verify affected dispatcher/task/admission tests and unchanged disabled-playback state tests pass.
- [ ] 5.2 With the paired sink/HAL and R7 integrated, verify configured NULL-to-READY precedes capability queries, delayed capabilities succeed within the approved budget, persistent delay fails at the deadline, and the pool is requested at the exact maximum once.
- [ ] 5.3 With R9/R10 integrated, verify admitted capture acquisition, asynchronous admission rollback, two-pipeline isolation, and retirement/late-release lifetime using existing component suites.
- [ ] 5.4 Run `openspec validate vfc-pool-admission --type change --strict --no-interactive` and verify all artifacts remain consistent with R8 scope.

## Workflow follow-up

- R9 consumes the admitted pool/count for validated acquisition and release; R10 completes teardown and disconnect cleanup.
- Enable client opt-in only after the configured milestone, finite timing policy, and downstream lifetime paths are integrated.
- Archive after implementation and required review, not after planning validation alone.
