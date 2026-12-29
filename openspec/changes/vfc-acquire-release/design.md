# Design

## Context

See [proposal.md](./proposal.md), [IPC requirements](./specs/capture-frame-ipc/spec.md), and [release requirements](./specs/capture-frame-release/spec.md).

References:

- [Server SDD](../../../../../RDKEMW--30008/origin/docs/VideoFrameCaptureServerDesign.md), sections 4.3, 4.5, 5, and 6.
- [SoC specification](../../../../../RDKEMW-28972/platform-architecture-docs/working/rialto/soc-specifications/SPECIFICATION-soc-video-frame-capture.md), sections 5, 6.1, 7.3, and 7.4.
- [R4 protobuf contract](../../../../../RDKEMW-30012/rialto/proto/videoframecapturemodule.proto) and [public capture API](../../../../../RDKEMW-30012/rialto/media/public/include/IVideoFrameCapture.h).

This checkout has no VFC API/proto/module yet. The reference R4 protocol includes capability/acquire/release operations, nested repeated object-labelled FD records, and a release request carrying session/source, pool ID, slot, and token. Use the approved integrated contract; the SoC HAL itself identifies release by its retained frame's slot/token and has no pool getter.

Current `IController` provides client ownership and RPC failure but no send-result notification. `ServerImpl::handleResponse()` builds a reply, deletes the response/controller, then calls a void `sendReply()` that logs failures. `getResponseFileDescriptors()` currently examines only top-level fields, and `populateReply()` serializes before extracting/normalizing those fields. These are R1 integration blockers, not evidence that calling the RPC closure transfers repeated FDs successfully.

The IPC-internal `FileDescriptor` wrapper duplicates supplied descriptors; it does not implicitly adopt the HAL's original FD. Keep duplication and original ownership explicit when reusing it.

## Goals / Non-Goals

**Goals**

- Route and serialize the existing contract without changing R4.
- Retain original frame/lease identity independently of FD ownership.
- Verify complete send outcome and preserve invalidation/order across failure.
- Keep cleanup, retirement, and failed-release obligations explicit.

**Non-Goals**

- Reimplement R1's recursive FD transport, R3 validation, R5 registration, or R8 admission.
- Add capture create/destroy/pool RPCs or an application acknowledgement.
- Implement EGL/Vulkan imports, GPU waiting, or client frame destruction.
- Implement R10's complete release-only registry and disconnect policy.

## Decisions

### D1: Keep the module a transport adapter and preserve R4

Use R5's registered `VideoFrameCaptureModuleService` and factory. Parse/validate the approved requests, obtain the controller's client identity, and delegate through `MediaPipelineService` to the matching pipeline/source. Release may use R10's retained route; no IPC-local capture registry is added.

Validate required proto2 field presence, routing IDs, and release identity rather than accepting missing numeric fields as slot zero. The current R4 reference has `pool_id`; retain and validate its approved meaning through the integrated R4/R5 contract, without inventing a new pool namespace or dropping that field. The HAL receives the original record, not reconstructed wire metadata.

Map HAL/public/wire statuses and colour enums explicitly. Normal operation results use status responses; malformed routing/controller failures follow existing RPC conventions. Build success payloads only after validation and call completion exactly once. Do not access response/controller objects after `done->Run()`.

Alternative: copy an older connection-scoped capture service or numerically cast enums. Rejected because routing and public contracts are already source-scoped.

### D2: Retain a single original frame owner

Allocate/own the HAL `CapturedFrame` in place: it is non-copyable and non-movable. Pass an empty record to acquisition. After HAL `OK`, retain it under capture/slot/token identity through validation, response construction, delivery, and release. R5's public frame view and internal lease view must refer to the same obligation, not competing destructors.

The server public frame wrapper must not release a delivered lease merely because a temporary RPC-local reference goes out of scope. Maintain a deliberate server lease owner until the matching RPC resolves it. Non-OK acquisition creates no lease, FD cleanup, or release call under the HAL's all-or-nothing contract.

Alternative: save only slot/token or copy a frame to reconstruct release. Rejected because the HAL requires the original record and older metadata must survive reconfiguration.

### D3: Validate then serialize the exact acquisition snapshot

Call R3 on successful frames with admitted state and locked-range context. Serialize format/modifier, backing and visible dimensions, timestamp, ordered planes and byte ranges, object IDs/sizes, full colour description, slot/token, approved wire identity fields, and effective invalidation. Preserve 64-bit widths and signed timestamp semantics.

Build the response from that frame, not the initial pool or newest capabilities. Map each distinct referenced object to one exported FD, regardless of plane count. Keep non-OK responses status-only and clear any partially constructed success fields on failure.

Alternative: serialize before validation or infer object mappings from FD numbers. Rejected because malformed records must not reach client import.

### D4: Require R1 transport and an internal actual-send completion boundary

Integrate R1's recursive/repeated FD extraction and receiver restoration, including normalization before wire serialization and failure cleanup. Verify it with real SCM_RIGHTS transport; a metadata-only protobuf test is insufficient.

Use an existing R1 send-completion facility if available. If it is absent, add a narrowly scoped opt-in internal completion callback through the controller/response transport path. Invoke it exactly once after the actual full send succeeds or fails, including serialization/size rejection and disconnected clients, outside transport locks. Ordinary RPCs keep their existing behavior. This is transport completion, not proof of application import and not a new wire acknowledgement.

Retain the FD/lease transaction independently of response/controller deletion. Never close originals before transport has finished using them. On completion, close/invalidate originals and every still-owned duplicate separately; `FileDescriptor` duplication does not consume original ownership. Log failures rather than inferring success from the closure.

Alternative: treat `done->Run()` as successful delivery or close originals immediately after setting proto integers. Rejected because response objects can be destroyed before send and no send result currently reaches the capture path.

### D5: Preserve acquisition order through delivery and latch invalidation

Use a per-capture ordered delivery transaction: serialize acquisition acceptance and enqueue replies in acquisition order, resolving send completion in that same order. Do not hold a capture/registry mutex across transport callbacks or block the serialized HAL path waiting on itself.

Latch HAL invalidation before validation/serialization. A failed frame delivery leaves it pending; the next successfully sent acquisition carries the pending flag even if its HAL flag is false. Consume only the invalidation generation represented by that successful send so a later invalidation is not cleared accidentally. Non-OK/status-only responses do not consume it. R3's object-range identity generation follows actual HAL invalidation while older release bookkeeping remains independent.

Alternative: trust HAL flags alone or clear pending state at response construction. Rejected because HAL considers the in-process acquisition delivered even when downstream IPC fails.

### D6: Treat FD cleanup and release as separate transactions

Successful delivery closes server FD copies but keeps the lease. Failed validation, serialization, or send closes owned FDs and attempts release of the undelivered original record through the serialized path. For malformed exports, avoid closing the same owned numeric descriptor twice; never turn invalid negatives or invented identities into resource cleanup calls.

If release identity is unusable, log a fatal cleanup/validation error, preserve safe session ownership, and hand the unresolved condition to explicit lifecycle cleanup rather than fabricate a token. If HAL release returns non-OK, preserve the original record and obligation; report/log it and retain it for R10 cleanup or a later valid release. Remove R3 locked-range state only after successful release.

Alternative: erase the lease after any release attempt or use FD destruction as lock release. Rejected because non-OK release leaves the lock unchanged.

### D7: Match release on the original retained capture

Authorize the owning client/session/source, validate slot/token and approved wire identity against the lease, then release the original HAL record. The token is opaque; do not compare it to object IDs or generate replacements. Duplicate/stale release does not call HAL. If simultaneous matching requests arrive, the serialized state check ensures a success is consumed once; a failed release retains a legitimate retry obligation.

Retirement returns `SESSION_NOT_READY` for new acquire/capability calls but permits retained releases. R10 preserves release-only routing across `destroySession()` and owns disconnect resolution. Release of older frames does not consult current pool layouts or reset their metadata.

Alternative: release whichever frame currently uses a slot or reject all operations after removal. Rejected because stale tokens and late releases must remain distinguishable.

## Risks / Trade-offs

- **R1 transport lacks nested FD handling or completion:** integrate it and the narrow completion boundary before claiming descriptor/lifetime correctness.
- **RPC-local frame destruction releases a delivered lease:** retain one explicit lease owner and test local-reference destruction.
- **Send fails after HAL success:** retain invalidation, close owned descriptors, and resolve the original lease; test disconnect and oversize response paths.
- **HAL release fails or invalid records lack usable identity:** preserve obligations and escalate explicit cleanup; never claim rollback succeeded.
- **R10 is not integrated yet:** mock retained routing for R9 unit tests and reserve real post-destruction/disconnect checks for the combined stack.

## Migration Plan

1. Integrate R1-R8 and the approved R4 wire identity semantics.
2. Add frame/FD transaction ownership, validation/serialization, send completion, and token-matched release with focused tests.
3. Integrate R10/R11 and verify real transport, late release, and client-owned FD behavior.
4. Roll back by disabling new capture acquisitions and draining delivered leases before removing module support.
