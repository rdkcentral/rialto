# Design: Client Capture Core and Frame Lease (R11)

## Context

See [proposal.md](./proposal.md) for scope.

The [server SDD](../../../../../RDKEMW--30008/origin/docs/VideoFrameCaptureServerDesign.md) defines source-scoped capture IPC, configured-READY admission, `admittedSlots` in capabilities, and release-only routing after retirement. The [R9 design](../../../../../RDKEMW-30017/rialto/openspec/changes/vfc-acquire-release/design.md) defines frame/FD transfer and opaque-token matching. The [R10 design](../../../../../RDKEMW-30018/rialto/openspec/changes/vfc-teardown-late-release/design.md) retains server obligations and forbids forced release based solely on disconnect.

This checkout contains the R4 public capture/frame interfaces and `MediaSourceVideo::attachVideoFrameCapture()`, but no concrete client capture/frame or capture IPC proto. The source stores capture privately with no getter. Source copies copy its `shared_ptr`. Existing `MediaPipeline::attachSource()` borrows a unique-pointer reference and assigns the returned ID; it does not take caller ownership.

`MediaPipeline` currently destroys its playback IPC object on teardown. Existing `IpcModule` can reattach to a new channel, which is not safe for replaying an old frame token. `ControlIpc` and `SharedMemoryHandle` demonstrate received-FD handoff, but shared-memory mapping is not appropriate for DMA-BUF frame ownership. The IPC-internal `FileDescriptor` helper duplicates descriptors rather than adopting originals. Adapter source files are placeholders; R11 tests can use a simple frame-retaining stand-in rather than implement graphics import.

## Goals / Non-Goals

**Goals**

- Implement the unchanged public factory, capture API, and immutable raw frame.
- Bind a capture once to one logical source and serialize only the opt-in flag.
- Own received FDs and one token-based release obligation independently.
- Support final-reference destruction on any thread and late release after playback object teardown.
- Discover admitted capacity internally without a pool API or application capability-call prerequisite.

**Non-Goals**

- Add public release/detach/getter methods or change public method signatures.
- Add `getPool()`, a readiness notification, capture registration RPCs, or server work.
- Implement GL/Vulkan import, GPU completion detection, or adapter cache algorithms.
- Guarantee successful release after transport loss or treat disconnect as proof of downstream completion.

## Decisions

### D1: Separate factory capture, shared association state, and frame lease

Implement a client `VideoFrameCapture` and factory under `media/client/main`, with a mockable capture IPC dependency under `media/client/ipc`. The factory returns an unbound capture; it does not create a server session. Bind to the original connection generation, playback session ID, and returned source ID only after successful source attachment.

Shared internal association/lease state owns the capture IPC release endpoint and immutable routing identity. The pipeline and capture can retire their acquisition view while live frames keep the release endpoint alive. Do not retain a raw pipeline pointer or the entire playback pipeline. Avoid cycles: lease state must not strongly own its frames or public capture.

Alternative: let a frame call its capture/pipeline object during destruction. Rejected because both may already have been destroyed.

### D2: Bridge source attachment without a new public getter

Provide narrow internal client access to the existing private source capture member, for example a dedicated friend access bridge declared in the public header but implemented in client internals. This is source-level plumbing only: no installed public getter, new virtual method, or data-layout change. Use checked source/capture type validation and fail unsupported capture implementations explicitly rather than an unchecked concrete cast.

Reserve a pending binding under capture synchronization before sending attach; this prevents concurrent attachment to different sources. The client sends R6's boolean only for a valid capture-bearing video or Dolby Vision source. Commit session/source identity on a valid successful response, or roll back the pending binding on failure. Copies carry the same pointer but cannot establish a second source binding.

Keep the public capture bound at most once to a successfully attached logical source; retirement does not make it reusable. A failed uncommitted attach can release its reservation. Existing duplicate-video attach behavior is not a request to create a second association.

Alternative: change `attachSource` ownership/signature or add a public getter. Rejected to preserve R4 and existing call sites.

### D3: Use existing capability responses for asynchronous readiness

Local states are unbound, attaching, bound/not-admitted, admitted, retired, and capture-fatal. Unbound/attaching/retired operations return `SESSION_NOT_READY`; transport loss maps to logged `FATAL_ERROR` for an otherwise bound capture. Retired state does not disable retained release.

Use existing PAUSED/PLAYING notifications as opportunities to query capabilities outside notification/association locks. Also query on demand before acquisition if admitted capacity is unknown, so no application call or missed notification is required. A `SESSION_NOT_READY` response returns to the caller without polling; a later notification or explicit caller attempt may try again. Coordinate concurrent discovery to avoid a query storm.

On successful capability response, validate `1 <= minimumSlots <= admittedSlots <= maximumSlots` and non-zero maximum dimensions, then store the admitted capacity for internal downstream use. Do not clamp malformed counts. Keep public `getCapabilities()` as a current IPC query rather than returning stale admission metadata indefinitely. Cache capacity is independent of per-frame layout, which always comes from acquisition.

No adapter API extension is needed in this task: retain an internal admitted-capacity accessor/state for R12/R13 consumption. Keep it private to the client implementation.

Alternative: internal pool query, readiness event, or reliance on an application capability query. Rejected by the current SDD.

### D4: Construct frames transactionally with adopting FD ownership

The capture IPC adapter maps every wire status and colour enum explicitly, validates required response fields and object-to-plane/FD mapping, and immediately places every received descriptor under exception-safe adopting ownership. Reuse an accessible ownership helper only if its semantics match; do not expose an IPC-private duplicating wrapper across library boundaries.

Create a release guard as soon as an OK response has usable original routing/slot/token identity. Then validate/decode metadata and build the immutable `VideoFrame`. Preserve 64-bit object IDs/modifiers/offsets/token, signed timestamp, visible region, backing dimensions, colour, plane order, and invalidation. Do not reconstruct from pool state.

On success, transfer adopting FD owners and the release guard into the frame before assigning the caller's output. `DmaBufObject::fd` is only a borrowed view into those owners. Update its directly related documentation, not its ABI. On decode/allocation/construction failure, close all received FDs and submit release for a usable acquired identity. Missing/unusable identity is a logged protocol-fatal cleanup condition, not a fabricated release.

Non-OK responses cannot create a frame or release obligation; defensively close any unexpected received FDs and report malformed responses. Leave caller outputs unchanged on failure.

Alternative: copy integer FDs into metadata before establishing ownership or rely on a partially constructed frame destructor. Rejected because early failure would leak descriptors or a server lock.

### D5: Final-reference cleanup submits one release without a graphics context

`VideoFrame` owns a non-copyable `FrameLease` and adopting FD owners. Final shared-reference destruction closes its descriptor copies and submits the original release identity once. The shared lease state accepts this from any thread, including an IPC event thread, without a graphics context or blocking that thread on its own response.

Use a release queue owned/drained by the retained IPC endpoint or an existing suitable client executor, not the playback object's executor. Serialize submission state so moves, failure unwinding, and adapted-frame references cannot duplicate it. Destructors do not throw; transport/status failures are explicitly logged.

One client submission is not a guarantee of remote exactly-once success. Do not blindly retry after an ambiguous send, generate another token, or drop diagnostics. R9 rejects duplicate successful releases; R10 retains unresolved server obligations. If a valid non-OK response proves the lock remains, keep unresolved release state for explicit lifecycle handling rather than claim success or busy-retry.

Graphics adapters must retain the raw frame until downstream GPU use has finished. R11 only preserves ownership while references exist; it cannot detect GPU completion when an application drops references prematurely.

Alternative: synchronous destructor RPC on arbitrary threads or public `release()`. Rejected for event-thread deadlock risk and R4 compatibility.

### D6: Retire new operations but preserve original-connection release

On successful source removal, accepted stop, pipeline destruction, or relevant playback setup failure, retire the capture association before permitting further acquisition. Failed removal/stop must not silently commit a success-only retirement transition. Coordinate a racing accepted acquisition: it either returns a valid owned lease or is unwound safely; never drop it.

Keep the release endpoint alive for frames after explicit server session destruction, using R10's original authorized route. Unlike ordinary playback IPC reattachment, a retained lease cannot reconnect/rebind to a different connection generation. Mark connection loss terminal for old routes, log failed submissions, and let the server retain unresolved obligations under the selected R10 policy. A new capture/source uses a fresh route.

Alternative: reuse a globally reattached stub for old numeric IDs. Rejected because IDs/tokens are scoped to the original server connection and capture.

### D7: Keep implementation and verification within existing libraries

Add client core/frame/lease sources to `RialtoClient` and capability/acquire/release IPC sources to `RialtoClientIpcImpl`, following existing factories, dependency injection, logging, and mocks. Integrate approved R4/R6 protobuf definitions; do not hand-edit generated files or add missing pool operations.

Use existing client/clientipc unit suites. Test adapter retention using a minimal owner holding `shared_ptr<IVideoFrame>`; real GL/Vulkan tests belong to R12/R13. Real SCM_RIGHTS and post-session-destruction tests depend on R1/R9/R10.

## Risks / Trade-offs

- **Public source has no internal readable capture accessor:** add only the narrow access bridge needed for client attach; review header compatibility.
- **Connection disappears before final release:** no false success or unsafe replay; server retention may persist until trusted cleanup confirms downstream completion.
- **Release queue cannot enqueue during shutdown:** keep endpoint lifetime tied to pending frame/release owners and surface failures; never discard queued work silently.
- **Frame construction fails after server acquire:** establish adopting FD ownership and a usable-identity release guard before allocation-heavy decoding.
- **Destructor cannot report a status to the application:** use existing logging and retained unresolved state; do not throw or add public APIs.

## Migration Plan

1. Integrate approved R1/R4/R6/R9 wire contracts and R10 late-release authorization.
2. Land factory/binding, IPC mapping, admitted-count discovery, and frame/lease ownership with focused tests.
3. Integrate R12/R13 against internal admitted capacity and retained raw-frame ownership.
4. Disable new captures and drain live frames/release work before removing client support; do not reconnect old routes during rollback.
