# Design

## Context

See [proposal.md](./proposal.md) and [lifetime requirements](./specs/capture-retirement-lifetime/spec.md).

References:

- [Server SDD](../../../../../RDKEMW--30008/origin/docs/VideoFrameCaptureServerDesign.md), sections 4.5, 5, 6, and 9.
- [SoC specification](../../../../../RDKEMW-28972/platform-architecture-docs/working/rialto/soc-specifications/SPECIFICATION-soc-video-frame-capture.md), sections 4.6, 6.1, and 7.4.
- [R9 acquire/release design](../../../../../RDKEMW-30017/rialto/openspec/changes/vfc-acquire-release/design.md).

Currently `MediaPipelineService::destroySession()` erases the pipeline under its registry mutex and `clearMediaPipelines()` clears the map. The IPC module removes session ownership metadata after explicit destruction; its disconnect path iterates only active client sessions. Neither is sufficient for retired captures.

`Stop::execute()` requests NULL and logs that it was requested. `termPipeline()` executes stop and then releases pipeline/sink references. A capture implementation must establish native teardown completion separately; a request is not a completion barrier.

The user selected a conservative disconnect policy: retain delivered leases until explicit cleanup confirms downstream use ended; never release solely on disconnect or timeout. The available protocol defines no GPU-completion evidence for disconnect.

## Goals / Non-Goals

**Goals**

- Separate active playback lifetime from capture obligations.
- Preserve authorized release routing through pipeline destruction.
- Combine native, queued-work, FD, and lease completion into a safe destruction gate.
- Make unresolved disconnect/teardown failures visible rather than silently dropping ownership.

**Non-Goals**

- Reimplement R9 token matching, frame transport, or HAL release.
- Add retired acquisition, a capture destroy RPC, public pool APIs, or client acknowledgements.
- Invent a platform GPU-completion signal or use timeout as evidence that frames are unused.
- Retain entire playback graphs indefinitely just to support late release.

## Decisions

### D1: Keep retained ownership in the existing pipeline service

Implement a release-only registry in `MediaPipelineService` keyed by `(session_id, source_id)`. Each entry retains the server capture plus its original client-connection ownership identity, independent of active pipeline/session maps. Reject insertion collisions; never overwrite a retired entry with a replacement capture or reuse a key while its obligations remain.

R6 retirement keeps release routing after source removal. Before session destruction, transfer unresolved captures to this service-owned registry, including captures with no leases but unfinished sink/work cleanup. The IPC module holds no capture registry. Retain the capture and minimal teardown transaction, not the whole playback pipeline.

Alternative: keep the original pipeline or store retired objects in the capture IPC module. Rejected because the SDD places release-only state in the existing service and playback resources should be releasable independently.

### D2: Make retirement handoff atomic, then tear down outside registry locks

Retire captures and prevent new admission/acquisition before discarding active routes. Under existing synchronization, establish retained ownership and routing without a lookup gap; snapshot strong references for release and completion work. Perform HAL calls, player teardown, destructor work, and callbacks outside registry locks.

Route release by authorized original identity through active or retained state, never by media type. Coordinate concurrent transfer/release so one original capture remains selected. Retain connection identity after explicit `destroySession()` removes active client session membership; a new connection must not inherit it.

Apply the handoff to `destroySession()`, `clearMediaPipelines()`, pipeline replacement/load paths that discard an existing player, and service shutdown. On replacement, retire the old capture rather than rebind its HAL session to a fresh graph. Keep changes capture-specific.

Alternative: erase active state first and add retained state later. Rejected because a late release could lose its route between those operations.

### D3: Confirm NULL/native disconnection instead of inferring it

Extend the internal GStreamer teardown contract to signal completion for the relevant sink/capture generation. Use actual successful state completion and the platform's native-disconnection guarantee, preserving the capture owner until the signal. Handle immediate and asynchronous state transitions; errors/timeouts log and leave the sink obligation unresolved.

Do not depend solely on a bus message after stopping the dispatcher, and do not block the worker waiting for work that requires that worker. Arrange completion before releasing the required sink references, or retain an independent safe teardown transaction. GStreamer object lifetime and native NULL/disconnection are separate facts.

The session property is borrowed and rejects null; do not clear it as a substitute for teardown. The paired sink stops writes and disconnects before destroying platform output.

Alternative: consider `changePipelineState(NULL)` or `gstObjectUnref()` a barrier. Rejected because current stop only requests a transition.

### D4: Use an explicit all-obligations destruction predicate

Maintain synchronized lifecycle facts with the capture/retirement transaction:

```text
retired
&& sinkDisconnected
&& finalAcquisitionResolvedOrAbandoned
&& outstandingLeases == 0
&& pendingFdTransactions == 0
&& ownedFdCleanupComplete
&& inFlightHalCalls == 0
&& pendingWorkAndCallbacks == 0
```

Resolve each fact from its owning R5-R9 path rather than duplicate lease or descriptor counters in the IPC module. Count only real retained work; stale callbacks must either be drained or safely invalidated without raw references to destroyed player state. Timer cancellation alone is not proof that queued callbacks disappeared.

On retirement, explicitly abandon the final acquisition opportunity: the server contract blocks retired acquire even though the HAL can offer a final selection. An already accepted acquisition must settle into R9 delivery/cleanup and be counted before destruction.

Alternative: destroy at sink NULL, zero lease count alone, or a reference-count threshold. Rejected because each omits independent obligations.

### D5: Reuse R9 release and cleanup; retain failures

Late release uses the original HAL record and token through R9 serialization, including after sink NULL and configuration changes. FD close does not release a lock, and HAL release failure does not decrement outstanding obligations. R9 send completion remains able to close descriptors or release undelivered acquisitions after active pipeline destruction.

When any completion changes the predicate, schedule an idempotent finalization check. Remove the retained route only after all facts are clear; coordinate the removal with in-flight lookups holding strong capture references. Delete the wrapper-owned HAL session after all native/HAL access ends, then permit R2's library owner to unload. No destructor relies on a dead playback queue to finish HAL cleanup.

Alternative: ignore failed release during shutdown or unload the library when the playback object dies. Rejected for lock, content, and destructor safety.

### D6: Disconnect is a cleanup trigger, not proof of GPU completion

Route one idempotent client-disconnect cleanup through session-management/service integration. It must find both active captures and retained entries for sessions the client already destroyed. Invalidate admission/delivery eligibility, settle pending sends through R9 completion, and request sink teardown.

Undelivered frames can follow R9's failed-delivery cleanup. Delivered leases remain retained until a trusted platform/lifecycle cleanup confirms downstream accesses have ended. Only then attempt serialized release of the original records. Do not equate socket closure, elapsed time, process identity alone, or closing server FD copies with GPU completion.

The platform completion source is not provided in this checkout. Until integrated and documented, disconnected delivered leases remain visibly pending, potentially indefinitely. This is the chosen safety trade-off, not successful reclamation. Add no speculative public API or synthetic completion fallback.

Alternative: force-release on disconnect or after a grace period. Rejected by the user's selected policy.

### D7: Finalization and shutdown must expose unresolved cleanup

Repeated removal, stop, disconnect, and callbacks converge on one retired entry and one finalizer. Log meaningful lifecycle failures with source/session identity and outstanding obligation categories, without protected frame content or secrets.

Drain service-owned completion work before destroying its executor/library dependencies. Bulk clear cannot simply drop retained entries. If native teardown, HAL release, or downstream completion remains unresolved, report incomplete cleanup and preserve safe ownership while the service is alive; do not claim clean shutdown or forcibly unload the HAL library. Do not add a global intentional leak as a shutdown strategy.

Alternative: suppress cleanup errors in destructors. Rejected because an error-shaped state must not become success-shaped teardown.

## Risks / Trade-offs

- **Disconnected client never supplies safe completion evidence:** retain resources and surface pending cleanup; deployment must integrate a trustworthy lifecycle guarantee for reclamation.
- **Teardown completion depends on an already stopped dispatcher:** establish an independent safe completion/barrier path before releasing dispatcher/player state.
- **Lock inversion during transfer or destruction:** snapshot under registry locks, execute teardown/HAL work outside them, and test release races.
- **Callbacks refer to a destroyed player:** move completion ownership to the retained capture transaction and guard generation/weak lifetime.
- **Malformed acquisition or failed HAL release cannot be resolved:** retain explicit unresolved state and escalate rather than fabricate success.

## Migration Plan

1. Integrate R2/R5-R9 and the internal retirement/send/teardown completion contracts.
2. Land release-only ownership, original authorization, completion gating, and conservative disconnect handling with focused tests.
3. Validate real sink teardown and late release with the paired HAL; integrate trusted downstream-disconnect completion before claiming full reclamation.
4. Roll back by stopping new opt-in attachments and draining retained obligations before removing retention or unloading the library.
