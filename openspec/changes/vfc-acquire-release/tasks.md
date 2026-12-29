# Tasks

## 1. Contracts, routing, and transport prerequisites

- [ ] 1.1 Integrate approved R1-R8 contracts, including R4's wire identity fields and R5 module registration; verify protobuf/server interfaces and mocks compile without duplicate capture APIs or create/destroy/pool RPCs.
- [ ] 1.2 Complete capability/acquire/release adapter routing through `MediaPipelineService`; add IPC/service tests for valid ownership, missing required fields, wrong-client/session/source, disabled sources, status mapping, admitted capabilities, and exactly one closure completion.
- [ ] 1.3 Verify R1 recursive/repeated FD extraction, normalization before serialization, and client restoration; run existing IPC transport tests with nested object-labelled descriptors and preserve unrelated single-FD RPC behavior.
- [ ] 1.4 Reuse or add the narrow internal actual-send result hook; add transport tests for full send, disconnected client, oversized/serialization rejection, send failure, exactly one callback outside transport locks, and unchanged ordinary RPCs; document completion/ownership semantics at the changed internal interface.

## 2. Frame ownership, validation, and serialization

- [ ] 2.1 Acquire into an empty in-place HAL record and retain one explicit lease owner; add capture tests for no lease on non-OK results and no premature release when temporary server frame references disappear.
- [ ] 2.2 Apply R3 before IPC publication and retain locked-range context; add tests for invalid token/object/FD mapping, bounds/isolation/colour failures, and valid shared/separate objects, asserting rejected records produce no successful response.
- [ ] 2.3 Serialize every approved per-frame field using explicit type/status/colour conversions; add IPC tests for full 64-bit token/modifier/offset/size values, signed timestamps, padded visible rectangles, plane order, colour, and older metadata surviving reconfiguration.
- [ ] 2.4 Keep non-OK acquisition responses status-only; add tests for `NO_FRAME`, `NO_NEW_FRAME`, `NO_RESOURCES`, `SESSION_NOT_READY`, and `FATAL_ERROR` without success metadata/FDs or unrelated playback failure; update directly related response-contract documentation.

## 3. FD transfer, ordering, and failed delivery

- [ ] 3.1 Bind each distinct referenced object to exactly one exported FD and retain originals/duplicates until actual send completion; add real SCM_RIGHTS tests for shared-plane and multi-object frames, receiver descriptor validity, and object-ID association despite different receiver FD numbers.
- [ ] 3.2 Close/invalidate every server-owned copy on send success/failure while keeping delivered locks; add ownership tests for duplication, partial serialization, oversize response, disconnected client, and no double-close with malformed duplicate descriptor records.
- [ ] 3.3 Preserve per-capture acquisition-to-send order and latch invalidation across validation/serialization/send failure; add concurrent/ordered tests proving the next successful response carries pending invalidation, status-only replies do not consume it, and later invalidation cannot be cleared by an older completion.
- [ ] 3.4 Roll back undelivered HAL-success frames through serialized release, retaining failures/unusable identity for explicit cleanup; add tests for valid cleanup release, failed HAL release, malformed identity, and no synthetic release of another frame; document error escalation and R10 ownership.

## 4. Matching release and retirement

- [ ] 4.1 Match authorized release requests against the original capture/slot/token and approved wire identity, then pass the original record to HAL; add tests for valid, stale, zero-token, duplicate, wrong-source, and reused-slot requests with no release of another lease.
- [ ] 4.2 Remove lease/range bookkeeping only on HAL `OK`; add tests for failed release retaining its obligation, later valid retry, concurrent releases, and destruction waiting for in-flight serialized calls.
- [ ] 4.3 Route retained releases after R6 retirement and through R10's handoff contract after active pipeline destruction; add service/capture tests for late release, remove/re-attach isolation, older configurations, and new acquisitions rejected after retirement.
- [ ] 4.4 Update internal lease/FD ownership comments and related module documentation; verify no cleanup path silently discards a failed release or equates FD close with lock release.

## 5. End-to-end verification

- [ ] 5.1 Run `./build_ut.py -s serveripc serverservice servermain ipc` with existing prerequisites; verify affected adapter/capture/service/transport tests and existing ordinary playback/single-FD transport behavior pass.
- [ ] 5.2 With R1-R11 integrated, run existing component-suite scenarios for admitted acquire, real multi-FD delivery, matching release, failed delivery with invalidation replay, two-client isolation, and late release after removal/destruction; verify FD counts return to baseline and each valid acquisition ends with one successful release.
- [ ] 5.3 Run `openspec validate vfc-acquire-release --type change --strict --no-interactive` and verify both capability specs align with proposal/design/tasks.

## Workflow follow-up

- R10 owns final retired retention and explicit disconnect cleanup; R11 owns client frame lifetime and downstream GPU-complete release timing.
- Enable new acquisitions only after repeated-FD transport, send completion, and cleanup/lifetime dependencies are verified.
- Archive after implementation and required review, not planning validation alone.
