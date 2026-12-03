# Tasks

"D#" means a decision in `design.md`.

- [x] 1.1 Rename the four sink properties in `GstGenericPlayer`, `IGstGenericPlayer`, `GlibWrapperMock`, `GstGenericPlayerCaptureSinkTest` and `VideoFrameCaptureFixture.h` (D1, D2). Verify: `./build_ut.py -s servergstplayer` and the server component tests pass, and no `rdk-` capture property name remains in the sources.
- [x] 1.2 Renumber `GetVideoFrameCaptureCapabilitiesRequest` and add a unit test of its encoded bytes (D3). Verify: `./build_ut.py -s serveripc clientipc` passes.
- [x] 1.3 Run the complete unit-test and component-test suites, and clang-format 18 on every touched C++ file.
- [ ] 1.4 Optional, on target: commit a capture pipeline against a vendor westerossink with the `capture-` properties. Record the result in the PR.

## Workflow follow-up

- Archive after `vfc-spec-v095-alignment`, whose deltas this change modifies.
