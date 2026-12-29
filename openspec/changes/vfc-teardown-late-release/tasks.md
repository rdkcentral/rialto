# Tasks

## 1. Retirement ownership and routing

- [ ] 1.1 Integrate R2/R5-R9's capture ownership, retirement, admission cancellation, lease bookkeeping, and send completion contracts; verify interfaces/mocks compile without a second capture service or duplicate release implementation.
- [ ] 1.2 Add service-owned release-only entries keyed by original session/source with retained client authorization; add service tests for owner late release, wrong/reconnected client rejection, insertion collision, and active-to-retired routing without a gap.
- [ ] 1.3 Transfer unresolved captures before `destroySession()`, bulk clear, or capture-bearing pipeline replacement discards active ownership; add service/main tests for outstanding leases, zero leases with pending sink/work, and no retained entire playback graph.
- [ ] 1.4 Update directly related service/interface ownership documentation; verify late release still works after the IPC module removes active session metadata and replacement sources cannot overwrite original routing.

## 2. Confirmed sink teardown and pending work

- [ ] 2.1 Add generation-specific sink teardown completion for immediate/asynchronous NULL and native disconnection; extend existing stop/player tests to distinguish NULL requested from confirmed and retain ownership on error/timeout without worker self-wait.
- [ ] 2.2 Cancel R8 retry scheduling and invalidate stale tasks while draining in-flight HAL calls and R9 response/FD transactions; add tests for queued callbacks, late send completion, accepted acquire racing retirement, and no access to destroyed player state.
- [ ] 2.3 Explicitly abandon unconsumed final acquisition on retirement and preserve already acquired frames; add tests proving no new retired acquire and no implicit release at sink NULL.
- [ ] 2.4 Document the teardown barrier and sink/session lifetime at changed GStreamer/capture interfaces; verify neither object unref nor null session-property assignment substitutes for native disconnection.

## 3. Finalization and library lifetime

- [ ] 3.1 Implement the synchronized all-obligations finalization predicate using owning R5-R9 state; add capture/service tests for final-release-before-NULL, NULL-before-final-release, pending FD completion, queued work, and in-flight HAL access.
- [ ] 3.2 Finalize once after every prerequisite clears and preserve original records on HAL release failure; test duplicate/racing completion notifications, valid later release, no premature route removal, and no double destruction.
- [ ] 3.3 Verify R2 ownership deletes the HAL session before library unload and only after native access ends; add ordered mock/lifetime tests and update directly related lifecycle comments.
- [ ] 3.4 Coordinate bulk service shutdown with retained completion work instead of dropping entries; test unresolved teardown/release reporting and safe dependency ordering without intentional global leaks or success-shaped cleanup.

## 4. Disconnect cleanup policy

- [ ] 4.1 Route idempotent disconnect cleanup to both active and already-retired captures, independent of active session lists; add session-management/service tests for disconnect after explicit session destruction and repeated disconnect notifications.
- [ ] 4.2 Retain delivered leases without downstream completion evidence and permit R9 cleanup of undelivered frames; test that disconnect, timeout, and server FD closure alone do not release delivered locks, with explicit pending-cleanup diagnostics.
- [ ] 4.3 Integrate a trusted lifecycle completion source when supplied by the paired platform, documenting its downstream-use guarantee; verify it releases only original proven-safe records through R9 serialization and retains non-OK HAL release obligations. Until available, verify the state remains explicitly pending rather than simulating completion.
- [ ] 4.4 Document the selected disconnect policy and its possible indefinite resource retention in directly related lifecycle documentation; verify no public acknowledgement or speculative force-release timeout is introduced.

## 5. Integration verification

- [ ] 5.1 Run `./build_ut.py -s serverservice servermain servergstplayer serveripc` with existing prerequisites; verify changed lifecycle/stop/routing tests and capture-disabled cleanup behavior pass.
- [ ] 5.2 With the paired sink/HAL and R9 integrated, verify stop/remove/destroy with retained frames, real NULL completion, authorized late release, two-client isolation, failed release, and eventual session-delete-before-library-unload ordering in existing component suites.
- [ ] 5.3 Exercise disconnect with outstanding delivered frames: verify retention without completion evidence, then verify safe reclamation only with a real trusted completion source; record any platform integration blocker instead of claiming unconditional cleanup.
- [ ] 5.4 Run `openspec validate vfc-teardown-late-release --type change --strict --no-interactive` and verify all artifacts reflect the selected disconnect policy and R10 scope.

## Workflow follow-up

- Deploy a trusted downstream-use completion integration before claiming that disconnected delivered leases are always reclaimable.
- Coordinate R11 client late releases and stop new capture attachments before draining for rollback.
- Archive after implementation and required review, not planning validation alone.
