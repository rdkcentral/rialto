# Tasks

"Spec Q" means `specs/video-frame-capture-capabilities/spec.md`; "Spec A" means `specs/capture-pool-admission/spec.md`; "Spec H" means `specs/capture-hal-binding/spec.md`; "Spec C" means `specs/capture-commit-configuration/spec.md`; "D#" means a decision in `design.md`. Build with `-j 6`, and run clang-format-18 on every touched file before each commit.

## 1. HAL status name (D3)

- [ ] 1.1 Rename `CaptureStatus::CAPABILITIES_NOT_AVAILABLE_YET` to `SESSION_NOT_READY` in `media/server/capture/include/ICaptureSession.h`, with the comment "called before configured PAUSED" and a `static_assert` that its value is 7. Rename its uses in `CaptureAdmission.cpp`, `CaptureSessionGuard`, the fake HAL (`FakeCaptureHal.cpp`, `FakeCaptureHalControl.h`) and their tests. Verify: `./build_ut.py -s servercapture servermain -j 6` passes, and the existing HAL-library test that round-trips every `CaptureStatus` value still sees 7 (Spec H).

## 2. Wire value names (D2)

- [ ] 2.1 In `proto/videoframecapturemodule.proto`, rename every `VIDEO_FRAME_CAPTURE_STATUS_<X>` value to `VIDEO_FRAME_CAPTURE_WIRE_STATUS_<X>`, including every field default, and keep the numbers. Update the comment to say the value names follow the interim proto at d1cf732. Rename the uses in `VideoFrameCaptureStatus.cpp`, `VideoFrameCaptureModuleService.cpp`, `VideoFrameCaptureIpc.cpp` and the IPC unit and component tests. Verify: `./build_ut.py -s serveripc clientipc -j 6` passes. Add one unit test that serialises a capabilities reply with `SESSION_NOT_READY` and checks that the encoded status field is 7 (Spec Q "Wire numbers unchanged").

## 3. One-argument capabilities query (D1)

- [ ] 3.1 Remove the `status` parameter from both `getCapabilities()` pure virtuals in `media/public/include/IVideoFrameCapture.h`, update their doc comments, and change `GLVideoFrameCapture`, `VulkanVideoFrameCapture` and any mock to match. Update `GlCaptureCapabilitiesTest`, `VulkanCaptureCapabilitiesTest` and the client component tests (`GlCaptureFixture.h`, `GlVideoFrameCaptureTest.cpp`). Verify: `./build_ut.py -s client -j 6` passes, with a test that an unattached capture returns `SESSION_NOT_READY` and leaves `out` unchanged (Spec Q "Capabilities query returns its status"). The client component-test suite also passes.

## 4. Capture commit (D4–D6)

- [ ] 4.1 Switch the sink properties (D4) in `GstGenericPlayer::configureCaptureSinkInternal()`:
  - check for `rdk-capture-session`, `rdk-codec`, `rdk-resolution-width` and `rdk-resolution-height`;
  - set `rdk-codec` from `gstCapsToString()` on the source caps, freeing the string after setting it;
  - set the two `guint` dimensions from `VideoRequirements`, replacing `m_captureResolution`.

  Add the `rdk-` names to `GlibWrapperMock::gObjectSet`, with a new `gObjectSetUintStub` for the two dimensions. Update the `IGstGenericPlayer` doc comment. Verify: `./build_ut.py -s servergstplayer -j 6` passes, with tests for:
  - the H.264 1920x1080 values;
  - width and height 0 in the source;
  - the HEVC Main10 caps string carrying its profile and bit depth;
  - a sink missing `rdk-resolution-height`, which fails with no state change (Spec C "Session and sink configuration order").
- [ ] 4.2 After the READY wait, set the sink to PAUSED and accept `SUCCESS`, `ASYNC` or `NO_PREROLL`, without calling `gstElementGetState` for PAUSED. On `FAILURE`, log it and roll back (D5). Verify: `./build_ut.py -s servergstplayer -j 6` passes, with tests for each Spec C "Configured PAUSED after READY" scenario: `ASYNC` continues, `NO_PREROLL` continues, `FAILURE` rolls back to NULL and clears `video-sink`, and set READY → READY reached → set PAUSED happen in that order.
- [ ] 4.3 Add `capturePausedTimeout()` to `CaptureConfiguration`, reading `RIALTO_VIDEO_FRAME_CAPTURE_PAUSED_TIMEOUT_MS` (default 5000; an invalid value warns and uses the default) through a helper shared with `captureReadyTimeout()`. Use it in `CaptureAdmission::queryCapabilities()`, and change the log to "never became ready at configured PAUSED" (D6). Verify: `./build_ut.py -s servermain -j 6` passes, with Spec A's scenarios: ready on the third try; never ready at a 200 ms PAUSED budget, with the new log text, and unaffected by the READY timeout; a HAL error with no retry; an invalid budget falls back to 5000 with a warning.
- [ ] 4.4 Update the server component tests that model the sink (`VideoFrameCaptureFixture.h`, `VideoFrameCaptureAdmissionTest.cpp`, `VideoFrameCaptureAttachTest.cpp`) for the `rdk-` properties and the PAUSED step. Use `RIALTO_VIDEO_FRAME_CAPTURE_PAUSED_TIMEOUT_MS` where a test shortens the not-ready budget. Verify: `./build_ct.py` passes for the server video-frame-capture suites, including one end-to-end commit whose sink returns `ASYNC` for PAUSED and is admitted.

## 5. Integration

- [ ] 5.1 Run the complete unit-test and component-test suites with `-j 6`, and run clang-format-18 over every file this change touched. Verify: all suites pass and the format check is clean. Record the totals in the commit message.
- [ ] 5.2 Optional, on target with the proprietary playbin and the vendor westerossink: commit a capture pipeline, check in the sink's state-change log that READY → PAUSED returned `ASYNC` and admission succeeded, then play to PAUSED and PLAYING. Confirm that the assigned sink instance is still playbin's `video-sink` and never went back through READY or NULL. Record the result in the PR, together with R7's task 4.2.

## Workflow follow-up

- Archive after `vfc-commit-sink-wiring` (R7), so that the `capture-commit-configuration` delta finds its main spec (D7).
- Update `../vfc-roadmap-open-issues.txt` and the roadmap PDF for v0.95, including the spec-author items found in the v0.95 review: the interim proto defaults, the property-name mismatch, Firebolt Media 9 not updated, and A2.4 placed in the HAL section.
