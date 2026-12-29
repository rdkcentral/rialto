# Tasks

## 1. Contracts and source binding

- [ ] 1.1 Integrate approved R4 capability/acquire/release proto and R6 opt-in field with R1 repeated-FD receive support; verify existing protobuf/client builds succeed without pool RPCs or readiness events.
- [ ] 1.2 Implement `IVideoFrameCaptureFactory` and the unbound client capture with injectable IPC dependency; add existing client-suite tests for factory creation/failure and unbound `SESSION_NOT_READY`.
- [ ] 1.3 Add narrow internal source capture access and one-logical-source binding reservation/commit/rollback; extend client attach tests for video/Dolby Vision, capture-disabled behavior, internal copies, concurrent binding, failed attach, and rejection of second-source reuse without sending another attach.
- [ ] 1.4 Serialize only the enabled flag, validate returned source identity, and retain the successful association independently of caller-owned source lifetime; add clientipc/client tests for flag and ID handling and document the unchanged borrowed `attachSource` ownership contract.

## 2. Capture IPC and admitted capacity

- [ ] 2.1 Implement mockable capability/acquire/release IPC using original connection/session/source identity; add clientipc tests for all statuses, transport failure, field presence, explicit colour/status conversion, and full-width metadata.
- [ ] 2.2 Discover `admittedSlots` internally after PAUSED/PLAYING opportunities or on demand before first acquire; add client tests for no application capability call, early `SESSION_NOT_READY` without polling, later success, missed notifications, concurrent discovery, and invalid counts/dimensions.
- [ ] 2.3 Preserve current public capability IPC reporting while storing private admitted-capacity state for R12/R13; verify tests show no pool lookup or stale-capability substitution and update directly related readiness documentation.

## 3. VideoFrame, FD ownership, and construction rollback

- [ ] 3.1 Implement immutable concrete `VideoFrame` and adopting FD ownership, adding sources to existing CMake targets; test shared/multiple object mappings and representative full frame snapshots including colour, invalidation, 64-bit values, and signed timestamps.
- [ ] 3.2 Establish received-FD owners and usable-identity release guard before allocation-heavy response decoding; add client/clientipc tests for malformed metadata, missing FD/object mappings, invalid tokens, partial construction/allocation failure, and output unchanged on failure.
- [ ] 3.3 Verify frame destruction closes each received owned FD once and no consumer closes borrowed views; use real test descriptors for success and unwind cases, and clarify `DmaBufObject::fd` documentation without changing its type.
- [ ] 3.4 Ensure non-OK responses create no frame/lease, and unexpected FDs or unusable identity trigger explicit cleanup diagnostics; add focused malformed-response tests rather than duplicating R3's entire validator suite.

## 4. FrameLease and retained release endpoint

- [ ] 4.1 Implement non-copyable lease ownership and a shared release endpoint independent of pipeline/capture objects; test one submission on final raw reference, multiple shared references, and a minimal adapted-frame stand-in retaining the final raw reference.
- [ ] 4.2 Accept final-reference cleanup from arbitrary threads without blocking an IPC event thread on its own reply; add worker/event-thread destruction tests and verify no graphics context or public release API is needed.
- [ ] 4.3 Preserve original approved release identity and diagnose send/non-OK failures without throws, blind retries, or false success; test release-status failure, ambiguous transport failure, enqueue failure, and retained unresolved state.
- [ ] 4.4 Tie release executor lifetime/draining to live frame and pending-release ownership; test capture destruction and pipeline destruction before final frame release, queue shutdown ordering, and absence of ownership cycles.
- [ ] 4.5 Document the distinction between one release submission, remote completion, and downstream GPU-complete lifetime at changed internal interfaces; verify FD closure does not stand in for remote lock release.

## 5. Retirement and connection lifetime

- [ ] 5.1 Retire capability/acquire on successful removal, accepted stop, teardown, and setup failure while preserving release state; add client tests for failed removal/stop, acquire racing retirement, and late release after explicit session destruction.
- [ ] 5.2 Pin retained leases to the original connection generation and reject replay after reconnect; add clientipc tests with reused numeric session/source IDs on a new channel and verify no old release reaches it.
- [ ] 5.3 Keep capture runtime failure separate from ordinary playback failure and retain older leases; add client tests for fatal capture status, live-frame cleanup, and no new capture-specific playback error API.
- [ ] 5.4 Update directly related client lifecycle documentation to state that disconnect/timeout alone does not force-release server leases and adapters must retain raw frames through downstream completion; verify alignment with R10 policy.

## 6. Integration verification

- [ ] 6.1 Run `./build_ut.py -s client clientipc` with existing build prerequisites; verify affected factory/attach/IPC/frame/lease tests and ordinary capture-disabled playback behavior pass.
- [ ] 6.2 With R1/R9/R10 integrated, verify real multi-object SCM_RIGHTS acquisition, FD counts returning to baseline, original-token release after source/session teardown, and no cross-connection routing in existing component suites.
- [ ] 6.3 With R12/R13 available, verify adapters obtain the admitted capacity without an application query and retain raw frames through GPU completion; keep graphics import implementation outside R11.

## Workflow follow-up

- This change currently contains a proposal, design, and tasks only. Add the declared `video-frame-capture-client` delta specification and OpenSpec metadata through the normal workflow before expecting full strict change validation.
- R10 owns safe cleanup of disconnected server leases; do not simulate missing downstream-completion evidence in R11.
- Archive after implementation and review, not after preparation of these planning documents.
