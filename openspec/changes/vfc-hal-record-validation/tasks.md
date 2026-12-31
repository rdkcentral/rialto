# Tasks

Unit tests run with `./build_ut.py -s servercapture` after the suite is registered.

## 1. Validation Test Foundation

- [x] 1.1 Add a `servercapture` unit-test suite under `tests/unittests/media/server/capture/` and register it in `build_ut.py`; verify `./build_ut.py -s servercapture -l` lists the suite.
- [x] 1.2 Add HAL-record fixtures for SoC specification examples A-D and the NV12 example, including valid DMA-BUF descriptors; verify the fixtures compile and close their owned descriptors during teardown.

## 2. Capabilities and Pool Records

- [x] 2.1 Implement capability validation with a named failure rule; add table-driven tests for valid/equal limits and invalid record size, zero minimum, inverted limits, and zero maximum-content dimensions.
- [x] 2.2 Implement pool validation with a named failure rule; add tests for valid layouts and rejection of wrong slot count, out-of-position slot index, oversized backing, and non-zero template object IDs.

## 3. Acquired Frame Records

- [x] 3.1 Implement frame slot/token, object identity, plane-reference, and exported-descriptor validation; add tests for shared-object and separate-object layouts plus zero IDs/tokens, out-of-range slots, missing/duplicate/invalid/unrelated descriptors.
- [x] 3.2 Implement format-aware plane index/stride checks and overflow-safe object-range and visible-region checks; add boundary tests for ranges ending exactly at object size and for out-of-range/overflowing values.
- [x] 3.3 Implement per-session locked-range tracking for cross-slot isolation, including identity-generation handling after `dmaBufObjectsFlushed`; add tests for overlapping locked slots, release of a slot, and identity invalidation.

## 4. Color and Visible-Origin Policy

- [ ] 4.1 Implement color-description validation; add tests that reject incomplete YUV color metadata and accept complete YUV metadata and RGB metadata with unknown fields.
- [ ] 4.2 Accept a bounds-valid non-zero visible origin and report a warning for once-per-session logging; add tests that the first such frame is accepted and logged once, later frames are accepted without another log, and the record remains unchanged.

## Workflow follow-up

- In R8, validate successful capability and pool records before capture admission; verify invalid records produce `FATAL_ERROR` and are not reported as admitted.
- In R9, validate acquired frames before constructing a successful IPC response; verify invalid metadata and descriptors are not sent and the rejected acquisition's slot and FDs are cleaned up.
- Run `openspec validate vfc-hal-record-validation --strict` before review.
