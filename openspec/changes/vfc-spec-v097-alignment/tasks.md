# Tasks

"D#" means a decision in `design.md`.

- [x] 1.1 Remove `capture-codec`, `capture-width` and `capture-height` from `GstGenericPlayer::configureCaptureSinkInternal()`, along with the codec-caps building and the `m_captureMaxWidth/Height` members (D1). Renumber the proposal §3.3 step comments.
- [x] 1.2 Drop the video-source parameter from `IGstGenericPlayer::configureCaptureSink()`, its mock and the `CaptureCommit` call (D2).
- [x] 1.3 Update `GlibWrapperMock` (drop the codec string and the uint branches), `GstGenericPlayerCaptureSinkTest`, `CaptureCommitTest` and the `videoFrameCapture` component-test fixture. Verify: the strict mocks show that only `capture-session` is looked up and set.
- [x] 1.4 Run the complete unit-test and component-test suites. All pass: server main 620 and 1 pre-existing skip, server gstplayer 723, server component 110, client component 69, and the other unit suites.
- [ ] 1.5 Run clang-format 18 on every touched C++ file. It was not available on the development machine.
- [ ] 1.6 Optional, on target: commit a capture pipeline against a v0.97 westerossink. Record the result in the PR.

## Workflow follow-up

- Archive after `vfc-commit-sink-wiring`, `vfc-spec-v095-alignment` and `vfc-spec-v096-alignment`, whose deltas this change modifies.
- Outside Rialto: the brcm westeros-sink still requires the removed properties at NULL→READY. `rialto-test-client` and the westeros-sink feeder tests still set them.
