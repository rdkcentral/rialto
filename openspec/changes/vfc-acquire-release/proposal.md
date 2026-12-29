# VFC Acquire/Release (R9)

## Why

An acquired frame creates two independent server obligations: transfer or close its DMA-BUF descriptors, and retain its HAL lock until a matching downstream release. Capture IPC must preserve complete frame metadata, delivery order, and acquisition identity without leaking descriptors, releasing reused slots, or losing invalidation after failed delivery.

## What Changes

- Implement the R4 capability/acquire/release RPC contract through R5's registered capture module and existing pipeline service routing by owning client, `session_id`, and `source_id`.
- Acquire through the admitted R5/R8 capture, validate successful frames with R3, and serialize the exact per-frame import description and opaque acquisition token.
- Transfer one object-ID-labelled FD per distinct referenced object using R1's repeated-message FD transport; close and invalidate server-owned copies after transfer or failure.
- Retain the original non-copyable HAL frame record until token-matched release; FD cleanup does not release its lock.
- Match release to the original capture, slot, token, and any identity field required by the approved R4 wire contract. Reject stale, duplicate, or mismatched releases without touching another lease.
- Roll back failed validation/serialization/delivery, retaining unresolved release obligations when HAL release fails.
- Preserve acquisition delivery order and latch DMA-BUF identity invalidation across failed delivery until the next successful acquisition response.
- Continue release routing after retirement through R6/R10, while blocking new acquisitions; report capture operation failures as statuses rather than automatically failing playback.

## Capabilities

### New Capabilities

- `capture-frame-ipc`: Defines source-scoped capture RPCs, complete frame responses, FD transfer/cleanup, and ordered invalidation delivery.
- `capture-frame-release`: Defines retained lease identity, token-matched release, failed-acquisition rollback, and retired release behavior.

### Modified Capabilities

None. This checkout has no existing main OpenSpec specifications.

## Impact

Affected areas include the R5 `VideoFrameCaptureModuleService`, `MediaPipelineService` routing, server capture implementation/internal interface, frame lease bookkeeping, status/metadata conversion, and related mocks/build/tests. R1 transport completion is required; if absent, a narrowly scoped internal send-result hook is needed at the existing response send boundary, without changing application-facing APIs.

Dependencies: R1 repeated/nested FD transport; R2 HAL records/session ownership; R3 validation; R4 public/protobuf contracts; R5 module/capture routing; R6 lifecycle; R7/R8 configured admission. R10 owns release-only retention across pipeline destruction and disconnect cleanup. R11 owns the client frame/import lifecycle. No create/destroy capture RPC, public pool getter, extra capture service, or graphics import is added.
