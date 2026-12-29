# Tasks

## 1. Prerequisites and source configuration

- [ ] 1.1 Integrate R2/R4/R5/R6's session accessor, source identity, and owning sidecar; verify the GStreamer interfaces and mocks compile and no duplicate public capture interface/getter is introduced.
- [ ] 1.2 Confirm the paired sink's `codec`/`resolution` property types and encodings and the writable `G_TYPE_POINTER` session property; document the ABI in directly related internal setup documentation and verify runtime property checks with representative valid and incompatible declarations.
- [ ] 1.3 Consume/extend the typed R6 video configuration in `StreamInfo` without duplicating source conversion logic; extend existing attach-task tests for source ID, codec/resolution, Dolby Vision information, and capture pointer identity, with unchanged disabled/audio behavior.

## 2. Sink configuration and ordered READY

- [ ] 2.1 Prepare one actual westerossink in NULL for enabled capture, reusing compatible secondary-video selection; extend existing `GstGenericPlayer`/creation tests for correct playbin sink assignment, independent pipelines, compatible overrides, and explicit incompatible-output failure.
- [ ] 2.2 Add codec/resolution and borrowed-session setup to the video branch of `SetupElement`, using checked platform property types; extend `SetupElementTest.cpp` for exact source values, exact HAL pointer, unsupported configurations, missing/incompatible properties, and disabled sinks requiring no capture properties.
- [ ] 2.3 Establish a setup-completion result and invoke enabled setup before advancing/synchronizing the actual sink to READY, without blocking the worker on its own queued task; add ordered-call tests proving all three properties precede the actual sink transition and initial unconfigured playbin READY does not count.
- [ ] 2.4 Make repeated setup for the same sink/source/session idempotent and reject replacement; add setup tests for repeated callbacks, different-session rejection, and no extra factory or HAL-session creation.
- [ ] 2.5 Update directly related setup/state-ordering comments to describe configured NULL-to-READY rather than PAUSED; verify tests exercise delayed callback delivery without allowing the enabled sink to transition unconfigured.

## 3. Ownership and setup failures

- [ ] 3.1 Retain capture ownership through sink use and pending setup/teardown tasks, updating dependent context/interfaces/mocks; add lifetime tests proving the borrowed handle survives loss of the caller's temporary reference and source removal until native sink use ends.
- [ ] 3.2 Route missing handles, property errors, and native association/transition failures through precise logging, safe rollback, and existing `PlaybackState::FAILURE` notification after attach; add failure tests proving no silent capture-disabled fallback or successful setup result.
- [ ] 3.3 Preserve existing geometry, immediate-output, video-window, presentation, and secondary-video settings; extend related setup tests for coexistence with capture and document that no null session assignment or premature capture destruction is used for rollback.
- [ ] 3.4 Expose the successful configured sink milestone to the R8 path without calling HAL capabilities or pool operations in setup; verify mock expectations show zero admission calls from sink wiring and public operations remain `SESSION_NOT_READY` before admission.

## 4. Integration verification

- [ ] 4.1 Run `./build_ut.py -s servergstplayer` using the checkout's existing build prerequisites; verify affected attach/setup/player tests and capture-disabled playback tests pass.
- [ ] 4.2 With the paired platform sink and R8 available, verify codec/resolution/session assignment precedes the real sink's NULL-to-READY transition, native errors reach playback failure, and admission occurs only afterward; include two-pipeline isolation and preserve platform presentation behavior.
- [ ] 4.3 With R10 available, verify sink teardown and outstanding frame releases retain the original HAL session/library until both obligations are resolved.
- [ ] 4.4 Run `openspec validate vfc-sink-wiring --type change --strict --no-interactive` and verify proposal/spec/design/tasks remain consistent with R7 scope.

## Workflow follow-up

- R8 owns configured-READY event forwarding/worker admission, retries, and pool creation; R9 owns frame transport/release; R10 owns final teardown/disconnect cleanup.
- Coordinate capture-enabled rollout only after the paired platform sink and downstream admission/lifetime paths are available.
- Archive after implementation and required review, not merely after planning validation.
