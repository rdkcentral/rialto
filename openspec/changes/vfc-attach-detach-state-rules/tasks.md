# Tasks

## 1. Prerequisite contracts and opt-in protocol

- [x] 1.1 Integrate approved R2/R4/R5 contracts and confirm the capture factory, public source setter, internal sidecar type, retirement operation, and R10 handoff ownership; verify dependent server interfaces and mocks compile without duplicate public capture APIs.
- [x] 1.2 Add `optional bool video_frame_capture = 14 [default = false]` and attach documentation in `proto/mediapipelinemodule.proto`; verify the existing protobuf build succeeds and server IPC tests distinguish absent, false, and true requests.
- [x] 1.3 Validate opt-in in `MediaPipelineModuleService` before side effects; add server IPC tests for video/Dolby Vision acceptance, audio/subtitle/unknown rejection, enabled-switch rejection, and unchanged disabled audio switching, asserting factory/player calls and exactly one RPC closure completion.

## 2. Capture association and attach rollback

- [x] 2.1 Use the injected R5 factory for enabled attach and carry the same optional capture through service/pipeline interfaces and mocks; add server IPC/service tests proving one factory result is used and disabled attach creates none.
- [ ] 2.2 Commit the R5 source-ID association only on synchronous attach success and protect enabled duplicate video attach from replacing existing player/capture state; add server main tests for source-ID lookup, duplicate rollback, and a fresh attachment distinct from a retired capture.
- [ ] 2.3 Preserve the owning sidecar through `GstGenericPlayer`, the attach task, and video `StreamInfo`, updating dependent factories/mocks; extend `AttachSourceTest.cpp` to verify pointer identity, queued lifetime, and unchanged disabled/audio behavior without implementing R7 sink binding.
- [ ] 2.4 Handle factory and synchronous attach failures with existing logging/controller failure, no valid response source ID, and no provisional association; add IPC/service/main tests for each failure and document the synchronous-versus-asynchronous boundary in directly related attach API comments.

## 3. Removal, stopping, and retirement handoff

- [ ] 3.1 Retire the matching capture on successful source removal and preserve it on rejected removal; add server main/service tests proving only that source retires, new capability/acquire operations return `SESSION_NOT_READY`, and the original release route remains retained.
- [ ] 3.2 Retire captures on accepted pipeline stopping before sink teardown; add server main tests covering outstanding leases and acquisition-versus-retirement ordering, using the R5 state gate without adding implicit reactivation.
- [ ] 3.3 Add the R6 retirement handoff at session destruction against the agreed R10 contract; add server service tests verifying capture obligations transfer before active pipeline erasure and retain session/source/client identity without implementing a second release registry.
- [ ] 3.4 Update internal lifecycle/ownership comments at the changed interfaces; verify tests demonstrate that source removal or sink NULL alone cannot relinquish an outstanding capture obligation and that final destruction remains owned by R10.

## 4. Cross-path verification

- [ ] 4.1 Run `./build_ut.py -s serveripc serverservice servermain servergstplayer` from the checkout with its existing build prerequisites; verify the relevant attach/remove/stop and GStreamer task tests pass along with unchanged disabled-playback tests.
- [ ] 4.2 With R7-R10 integrated, add/run focused existing component-suite scenarios for enabled attach through admission, asynchronous setup failure, two-session isolation, remove/re-attach with late release, and session destruction with an outstanding frame; verify matching releases reach the original capture and never a replacement.
- [ ] 4.3 Run `openspec validate vfc-attach-detach-state-rules --type change --strict --no-interactive`; verify every requirement has a scenario and tasks remain aligned with the delivered R6 scope.

## Workflow follow-up

- Coordinate R11 serialization and rollout of the opt-in field.
- R7 binds the borrowed session; R8 admits the pool; R9 executes acquire/release; R10 completes teardown retention and disconnect cleanup.
- Archive only after implementation and the project's review requirements are complete.
