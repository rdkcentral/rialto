# Design

## Context

See [proposal.md](./proposal.md) for motivation and [the lifecycle spec](./specs/capture-source-lifecycle/spec.md) for behavior.

The reference is [VideoFrameCaptureServerDesign.md](../../../../../RDKEMW--30008/origin/docs/VideoFrameCaptureServerDesign.md), especially sections 2, 4.1, 4.5, 5, 6, and 7.

The R6 integration baseline now includes R2 (`ed19ce47`), R4 (`1887ddca`), and R5 (`cec8e08c`). `AttachSourceRequest` is proto2 and now includes `optional bool video_frame_capture = 14 [default = false]` after `switch_source = 13`. Opt-in validation runs before codec/source construction or service calls: only video/Dolby Vision without source switching passes. Task 2.1 injects the server factory, creates one capture for enabled attachment, and carries it through the service/pipeline attach overloads. Task 2.2 commits source-ID capture registration on the main thread after synchronous attachment and rejects enabled duplicate video attachments before player calls. Task 2.3 preserves the sidecar through the GStreamer task into video stream state; this stage does not establish capture readiness. `MediaPipelineModuleService` constructs video and Dolby Vision sources, delegates attach/switch, and currently writes a response source ID even on attach failure. `MediaPipelineServerInternal` assigns source IDs on the main-thread path and tracks attached sources by media type. Disabled duplicate attaches still reach the player to preserve existing audio reattachment behavior. `StreamInfoMap` is also keyed by media type; neither map is a suitable capture identity registry.

The current service erases a pipeline directly in `destroySession()`. That cannot become the sole lifetime owner of outstanding capture leases. R5 establishes capture objects and routing; R10 extends retention across pipeline destruction.

Task 1.1 verification on `integration/rdkemw-30014-r2-r4-r5-r6`: `./build_ut.py -s serveripc serverservice servermain servergstplayer -o .build-r6-integration -j4` passed (IPC 320, service 345, main 586 with one environment-dependent subtitle ownership skip, GStreamer 818). This includes the factory-entry-point and no-opt-in regression tests. Only one public `IVideoFrameCapture` definition exists.

## Goals / Non-Goals

**Goals**

- Add the opt-in wire field and server validation without changing ordinary playback.
- Carry one capture object through source association and the asynchronous attach sidecar.
- Make synchronous failure rollback and retirement state transitions explicit.
- Preserve the contracts R7-R10 require for sink lifetime and late release.

**Non-Goals**

- Reimplement R2's loader, R4's public API, or R5's capture factory/module.
- Add a public source capture getter, pool getter, or a capture create/destroy RPC.
- Bind sink properties (R7), implement READY admission/retries (R8), serialize frames or execute HAL releases (R9), or implement the full release-only registry/disconnect cleanup (R10).
- Introduce video source switching, automatic capture reactivation after stop, or client-side R11 behavior.

## Decisions

### D1: Use an additive proto2 field and validate before side effects

Add `optional bool video_frame_capture = 14 [default = false]` and document it in the existing attach contract. Regenerate protobuf code through the existing build; do not hand-edit generated code. Read the boolean value so absent and explicit false follow the same path.

Reject enabled non-video configurations and enabled `switch_source` requests before factory creation or source attachment, logging the reason and using the existing controller-failure/closure pattern. Dolby Vision is a video-derived configuration and follows the enabled video path.

Alternative: infer opt-in from MIME type or enable capture by default. Rejected because opt-in is explicit and legacy playback must not load the capture HAL.

### D2: Reuse the R5 factory and pass a server-internal sidecar

The server factory contract is `IVideoFrameCaptureServerInternalFactory::createFactory()` / `createVideoFrameCapture() const`, not the R4 client factory. The public source setter is `MediaSourceVideo::attachVideoFrameCapture()`, inherited by Dolby Vision sources. The internal owning sidecar type is `std::shared_ptr<IVideoFrameCaptureServerInternal>`; it extends the single R4 public capture interface. Its `retire()` operation is serialized on the main thread.

`MediaPipelineModuleService` accepts an injected factory, defaulting to the R5 factory entry point. It calls `createVideoFrameCapture()` only for validated enabled attachment, sets the source's public capture view, and passes the identical shared pointer through the service and pipeline overloads. A missing factory or null factory result logs and fails the RPC without attachment. Disabled requests use the existing overloads; explicit null at the service sidecar overload also uses the ordinary pipeline path. The pipeline captures the owning sidecar in its main-thread task, validates a new video source before changing player state, and registers it after attachment.

Task 2.3 carries that same pointer through the `IGstGenericPlayer` attach overload, `GenericPlayerTaskFactory`, and `AttachSource`. The task owns both its copied source and the capture while queued, then stores the capture in the video `StreamInfo::capture` when adding the stream. The stream retains its own reference after task destruction. Ordinary attach overloads still use the legacy factory call and null sidecars; audio streams cannot receive an enabled sidecar. GStreamer headers forward-declare the internal capture interface rather than taking a production dependency on server-main headers. R7 consumes this retained object for borrowed sink-session binding; this task adds no sink properties or pool admission. Stream removal only releases the stream's reference, not any separately retained R5/R10 lease obligation.

Use the injected server factory backed by the R2 wrapper to create one capture for an enabled attach. Attach its public view to the server-side video source using the R4 contract and pass the same owning `shared_ptr` separately through `MediaPipelineService`, `IMediaPipelineServerInternal`, `GstGenericPlayer`, its attach task, and video `StreamInfo`.

Keep the sidecar optional/null on existing attach paths and update directly dependent interfaces, factories, and mocks together. Do not add a public getter to recover it, create another capture in the task, or pass only a raw pointer through the queue. R7 borrows the HAL handle from this retained object.

Alternative: use the stream-type map as capture ownership. Rejected because late-release routing requires the original source ID even after another video stream is attached.

### D3: Commit source association only on successful synchronous attachment

Extend R5's authoritative source-ID capture registry rather than adding a parallel registry in the IPC module. Publish the association for the assigned source ID only when synchronous attachment succeeds. Keep an owning sidecar alive for asynchronous work.

The existing `IGstGenericPlayer::attachSource()` returns void: the synchronous commit boundary is its return after the pipeline's load/type/duplicate checks. No capture entry is visible during that call. Failed prechecks leave the source ID at -1 and create no association. After a source is removed, reattachment assigns a new source ID and capture; a retained old capture cannot be selected through the new source. Later asynchronous setup failures remain separate from this attach result.

Protect enabled duplicate video attachments from replacing the existing sidecar or enqueuing a rejected capture into the player. Preserve the pre-existing disabled/audio reattachment behavior. On factory or synchronous attachment failure, remove provisional entries, return no valid source ID, and safely release partial ownership. Restrict this change to the capture-enabled path rather than rewriting unrelated attachment behavior.

Alternative: insert first and rely on later cleanup without a commit boundary. Rejected because failed attachment could leave an addressable capture or contaminate an existing stream.

### D4: Serialize lifecycle changes with existing dispatch and capture locking

Use the existing main-thread attach/remove/stop dispatch for source association changes. Coordinate retire and acquire through R5's per-capture state/serialization so retirement cannot race a new acquisition: an operation already accepted before retirement must finish with its lease tracked, or fail without publishing one.

Do not perform HAL work on the bus-dispatch thread or use the playback task queue as a new capture-operation executor. Do not hold registry locks while waiting on a capture callback that can re-enter the service.

Alternative: unsynchronized flags in IPC handlers. Rejected because queued attach, acquisition, and removal can otherwise disagree about lifetime.

### D5: Separate attach completion from capture readiness

Attach succeeds after capture creation and synchronous attachment; it does not wait for sink READY or pool creation. R5's state gate returns `SESSION_NOT_READY` until R8 admission succeeds. R7/R8 setup failures after attach notify `PlaybackState::FAILURE` through the existing notification route.

Alternative: report attach success while silently disabling requested capture, or block attach until asynchronous admission. Both conflict with the SDD's failure timing.

### D6: Retirement removes eligibility, not release identity

On successful removal, retire only the capture for that source before discarding active association information. Rejected removals leave state unchanged. On accepted pipeline stopping, retire captures before teardown can invalidate their sink binding. Keep the source-ID association available for release through R5/R10 ownership.

The lifecycle is `Created -> SinkBound -> PoolAdmitted -> Active -> Retired -> Destroyed`. R6 supplies retirement triggers and guards; R7/R8 own setup milestones. Retired captures reject capability/acquire with `SESSION_NOT_READY` but retain token-matched releases. Do not destroy a capture merely because the source was erased or the sink reached NULL, and do not reactivate it implicitly on subsequent play.

Alternative: erase the capture on remove/stop. Rejected because outstanding frames still require their original HAL session and release route.

### D7: Define an explicit R10 handoff at session destruction

Before `MediaPipelineService::destroySession()` erases an active pipeline, its retired captures with outstanding leases must be transferable to R10's release-only registry keyed by `(session_id, source_id)`, retaining client ownership validation. R6 must expose/consume the agreed retirement handoff rather than treating pipeline erasure as capture destruction.

R10 owns registry implementation, sink-teardown/final-lease completion, and protocol disconnect cleanup. R9 owns slot/token matching and HAL release execution. R6 tests the retirement and handoff contract with mocks; the cross-task component test verifies real late releases once those dependencies land.

R5 already supplies `MediaPipelineService::m_retiredCaptures`, keyed by `(session_id, source_id)`, and retains captures encountered during capability/acquire routing. R6 must reuse that ownership location, not create another registry. Explicit transfer before pipeline erasure and retention of client identity remain task 3.3; no concrete handoff API is supplied by the current R5 contracts. R10 must extend ownership validation beyond the active-session lookup and own final cleanup. Integration of R5 alone does not establish end-to-end teardown safety.

Alternative: retain the entire playback pipeline indefinitely or create an IPC-local registry. Rejected because the SDD retains only capture obligations in the existing service.

## Risks / Trade-offs

- **Prerequisite changes:** keep the integrated R2/R4/R5 contracts aligned; do not invent substitute public interfaces or a temporary capture service.
- **Media-type maps can overwrite a sidecar:** keep source-ID routing authoritative and reject enabled duplicate video attaches before modifying player state.
- **Removal/stop races acquisition:** serialize state transitions and verify an already accepted acquisition remains accounted for.
- **R10 is delivered separately:** mark the retirement handoff as a dependency; do not claim end-to-end teardown safety from mock-only tests.
- **Old servers ignore an unknown field:** coordinate deployment and R11 sender enablement; a default-false wire field alone does not provide feature negotiation.

## Migration Plan

1. Integrate the R2/R4/R5 prerequisites and agree the R10 handoff contract.
2. Land the additive field, validation, association sidecar, and retirement guards with focused tests.
3. Integrate R7-R10 and verify real setup failures and late releases; then enable the R11 opt-in sender.
4. Roll back by disabling client opt-in and draining existing capture obligations before removing server support. Keep tag 14 assigned to this field; do not reuse it.
