# Tasks

## 1. Capture object

- [x] 1.1 Add `IVideoFrameCaptureServerInternal.h` with only the non-R4 operations (sink-session access, pool admission, retirement, release handling) and a gmock mock; confirm no second public capture interface or R4 signature change.
- [x] 1.2 Add `VideoFrameCaptureServerInternal` with an `IMainThreadFactory` dependency following `MediaPipelineServerInternal` and `MediaKeysServerInternal`: null main thread throws, `registerClient` in the constructor, `enqueueTaskAndWait` wrappers around `...Internal` methods, and `unregisterClient` inside a destructor task. Add constructor and destructor tests.
- [x] 1.3 Implement the explicit `capture::CaptureStatus` to `VideoFrameCaptureStatus` mapping with an unknown-value fallback; test every status and that outputs are unchanged on failure.
- [x] 1.4 Implement `getCapabilities()` returning `SESSION_NOT_READY` before admission and mapped capabilities plus `admittedSlots` after; test both states and that HAL calls run through the main thread.
- [x] 1.5 Add the new sources, headers and tests to the server main CMake files.

## 2. Pipeline registration

- [x] 2.1 Add `getCapture(sourceId)` to `IMediaPipelineServerInternal` and its mock; return null for unknown or non-capture sources.
- [x] 2.2 Implement per-source registration and retirement in `MediaPipelineServerInternal`; test registration, lookup, retirement, and that separate sources and pipelines do not share captures.

## 3. Service routing

- [x] 3.1 Add `getVideoFrameCaptureCapabilities`, `acquireCurrentFrame` and `releaseFrame` to `IMediaPipelineService` and `MediaPipelineService`, routed by `(session_id, source_id)`; test unknown session, unknown source, wrong-type and capture-disabled source rejection.
- [x] 3.2 Add the retired-release registry; test that release works after retirement and `destroySession()`, and that capabilities and acquire are rejected after retirement. Leave erase rules to R10 and document that.

## 4. IPC module

- [x] 4.1 Add `IVideoFrameCaptureModuleService` and `VideoFrameCaptureModuleService` as a transport adapter over `MediaPipelineService`, with no capture state.
- [x] 4.2 Register the module through `SessionManagementServer` and the IPC factory; test registration and that the three RPCs delegate with the right IDs.
- [x] 4.3 Check client ownership of the session and map failures: controller failure for IPC and ownership errors, status results for capture outcomes. Test a wrong client and a missing required field.

## 5. Verification

- [ ] 5.1 Run the server unit-test suites for main, service and ipc; confirm existing pipeline and key-session tests are unchanged.
- [ ] 5.2 Confirm without R6's flag that no capture is created, and update directly related design docs if names differ from the SDD.
