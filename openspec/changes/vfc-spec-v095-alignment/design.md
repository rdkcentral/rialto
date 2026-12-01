# Design

## Context

See proposal.md for the motivation. The pieces this change touches today:

- **Public query.** `GLVideoFrameCapture::getCapabilities(out, status)` and the Vulkan version set `status` from `IVideoFrameCaptureIpc::getCapabilities(captureId, api, reply)` and return it. The IPC interface already returns the status and needs no change.
- **Proto.** `proto/videoframecapturemodule.proto` declares `VideoFrameCaptureWireStatus` with `VIDEO_FRAME_CAPTURE_STATUS_*` values. They are used by `VideoFrameCaptureStatus.cpp` (`toWireStatus`), `VideoFrameCaptureModuleService.cpp`, `VideoFrameCaptureIpc.cpp` (the reverse mapping) and the IPC unit and component tests.
- **HAL.** `ICaptureSession.h` declares `CaptureStatus::CAPABILITIES_NOT_AVAILABLE_YET` as value 7. `CaptureAdmission::queryCapabilities()` retries it every 10 ms within `captureReadyTimeout()`, and the fake HAL can script it.
- **Commit.** `GstGenericPlayer::configureCaptureSinkInternal()` (worker thread):
  - checks the sink has `rdk-capture-session`, `codec` and `resolution`;
  - sets the session, the `GstCaps *` from `createCapsFromMediaSource()` and the cached `"WxH"` string `m_captureResolution`;
  - assigns `video-sink`, sets READY and waits for it with `captureReadyTimeout()`.

  `releaseCaptureSinkInternal()` sets NULL, clears `video-sink` and unrefs the sink.

## Goals / Non-Goals

**Goals:**
- The public header, proto value names, HAL names and sink properties match the v0.95 documents (with the `rdk-` property names the user chose).
- Configured PAUSED as v0.95 requires, defined so that it can complete with no media flowing.
- Every existing behaviour and test outside these points is unchanged.

**Non-Goals:**
- Removing Rialto's additions that v0.95 still does not answer: `capture_id` in the request, `queueFamilyIndex`, the A8 sampler and conversion, the A21 origin rule, the A3 rule that `maximumSlots < 2` fails admission.
- Fetching `getPool` before `allSourcesAttached()` returns.
- Any rialto-gstreamer change.

## Decisions

### D1. One-argument query, client only
Drop the `status` parameter from the two pure virtuals in `media/public/include/IVideoFrameCapture.h`, and from `GLVideoFrameCapture`, `VulkanVideoFrameCapture` and any mock. The implementations keep their logic and return the IPC status. The IPC and server sides do not change.
*Alternative:* keep both overloads for one release. Rejected: the feature has not shipped, so no application depends on the two-argument form, and two pure virtuals would force every implementer to write both.

### D2. Rename the wire values, keep the numbers
Rename every `VIDEO_FRAME_CAPTURE_STATUS_<X>` value to `VIDEO_FRAME_CAPTURE_WIRE_STATUS_<X>`, including every field default, so the file compiles; the interim proto's defaults still use the old name and do not. Keep `capture_id = 2` and Rialto's `VideoFrameCaptureGraphicsAPIType` name (R4).
*Alternative:* keep the old value names. Rejected: the type is already called `...WireStatus`, so the values now follow it, and generated C++ constants should match the published proto.

### D3. HAL rename only
Rename the enumerator to `SESSION_NOT_READY` and change its comment to "called before configured PAUSED". The value stays 7. A `static_assert` pins the value, so that a vendor library built against an older header still matches.

### D4. Sink properties as the documents define them
Check that the sink has `rdk-capture-session`, `rdk-codec`, `rdk-resolution-width` and `rdk-resolution-height` before setting any of them.

- **`rdk-codec`:** the result of `gst_caps_to_string()` on the same caps as today (the appsrc caps, so profile, bit depth, stream-format and `codec_data` are carried), freed after `g_object_set`.
- **Width and height:** `VideoRequirements::maxWidth/maxHeight`, kept as two `uint32_t` instead of `m_captureResolution`, and set as `guint`.

*Alternative:* keep `GST_TYPE_CAPS`. Rejected: both v0.95 documents define a caps string, and the vendor sink is written against them.

### D5. Configured PAUSED: accept an asynchronous state change
After the READY wait succeeds:
1. Call `gst_element_set_state(sink, PAUSED)`.
2. Accept `SUCCESS`, `ASYNC` or `NO_PREROLL`.
3. Fail the commit on `FAILURE`, using the existing rollback, which sets NULL from any state.

Do not call `gst_element_get_state()` for PAUSED. The sink is not linked yet, and no buffer may flow before admission, so a basesink's preroll cannot complete and any wait would always time out (N5). The "configured" part is then established by the HAL: admission retries `SESSION_NOT_READY` (D6), and the vendor answers `OK` once its native configuration is complete.
*Alternatives:*
- Wait for PAUSED with a timeout. Rejected: this always fails.
- Skip PAUSED and stay at READY. Rejected: v0.95 requires PAUSED, and a vendor ready only at PAUSED would never admit.

### D6. A PAUSED budget for the not-ready retry
Add `capturePausedTimeout()` next to `captureReadyTimeout()`, reading `RIALTO_VIDEO_FRAME_CAPTURE_PAUSED_TIMEOUT_MS`:
- default 5000 ms, read at each admission;
- a value that is not a positive integer gives a warning and the default.

The two parsers share one helper. `queryCapabilities()` uses the PAUSED budget, and its log line says "configured PAUSED". The READY wait keeps `RIALTO_VIDEO_FRAME_CAPTURE_READY_TIMEOUT_MS`.
*Why two budgets:* they bound different waits (a GStreamer state change, and the vendor's native configuration), and the spec names the second one "the configured PAUSED time budget". The worst-case main-thread block is their sum, 10 s by default, and only on a failing commit.
*Alternative:* one shared variable. Rejected: a platform that needs a longer native setup would also lengthen the state-change wait.

### D7. Archive order
`capture-commit-configuration` is still only in the open R7 change `vfc-commit-sink-wiring`, whose last task is on target. This change archives after R7, so that its MODIFIED requirement finds the main spec. Until then the two changes are reviewed together: R7's text describes the old properties and READY only, and this change supersedes those points.

## Risks / Trade-offs

- [The proprietary playbin's playsink takes the already-PAUSED sink back to READY or NULL when it adds it to its chain, freeing the decoder or disconnecting capture] → This cannot be detected in unit tests. Task 5.2 extends R7's on-target check to PAUSED, and the N5 questions stay open with the spec authors.
- [A vendor that is ready at READY but treats a PAUSED request with no media as an error] → The commit fails and rolls back with a log naming the PAUSED change, and `allSourcesAttached()` returns `false`. Playback is not corrupted.
- [Vendor sinks built against the SoC spec's unprefixed names] → The property check fails the commit with a log naming the missing `rdk-` property. The name mismatch is reported to the spec authors.
- [Breaking public signature] → The feature has not been released, and rialto-gstreamer does not call the query.

## Migration Plan

Merge with R7, R8 and the rest of the branch. No deployed users. Rollback is a revert of this change's commits.
