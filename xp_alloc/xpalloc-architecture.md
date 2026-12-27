# xp_alloc architecture and decisions

## 1. How the system fits together

The goal of `xp_alloc` is to move data between processes with less copying, CPU time and memory. In the proposed Rialto path, the producer writes a compressed sample once. Rialto can queue, forward or drop it without reading the bytes. If the parser needs only metadata, DRM is the first reader to map the sample.

```mermaid
flowchart TB
  subgraph clients["Media IPC carries tickets and metadata"]
    direction LR
    A["Application · Firebolt or GStreamer"] -->|Transfer| R["RialtoServer · decryptor"]
    R -->|Borrow| D["DRM service · media key session"]
  end
  clients -->|Trusted helpers| T["Shared control table · one per pool"]
  T --- H["Middleware AVBuffer · host pools, allocation and reclamation"]
  H --> S["Shared memory"]
  H --> F["Independent FD"]
```

### What each layer owns

- **Application API.** Firebolt native uses the general-purpose `xp_alloc` C API. `GstXPAllocator` wraps that API for GStreamer. Applications describe their streams and receive opaque handles. The allocator hides pool identifiers and provider details.
- **Process helper.** Each process has an `XPClient` for the allocator instance. XPAllocHelper tracks local references. It obtains a process-local pointer or file descriptor (FD) only when needed. We call this step **realization**.
- **Middleware AVBuffer.** The middleware service owns non-secure pools, capacity and reclamation. Its helper manages cross-process ownership. The vendor supplies secure storage through one of the two options in section 5. A native connection supports legacy platforms.

> **Phase 1 targets zero-copy input from the app to DRM.** An ordinary readable GstBuffer takes one compatibility copy at the sink. Clear output may still require a copy. Phase 2 adds managed secure output from DRM to the hardware decoder. The secure deployment choice remains open.

## 2. Who owns an encrypted sample?

An `XPHandle` identifies an allocation. Copying the number grants no access. An IPC adapter exports a single-use `XPTransfer` ticket containing the handle, allocation-relative offset, length, mode, ticket ID and allocator epoch. The epoch rejects tickets from a previous service instance.

### From the producer to Rialto

1. **Prepare the segment.** A native producer supplies its handle and range. For one exclusive, unmapped XP memory block, the RialtoMSE sink calls `ExtractHandle`. It detaches the existing reference from GstMemory without changing the count or owner. For ordinary input, the sink copies once into an XP allocation. The MediaSegment now owns the reference and metadata.
2. **Submit in RialtoClient.** `addSegment()` reserves descriptor space before export. On `NO_SPACE`, retain the segment. After a successful transfer export the ticket keeps the allocation alive. A second unref would be an error.
3. **Import in RialtoServer.** The receiving client claims the ticket once. `WrapHandle` lets AppSrc adopt the reference without mapping. A parser that needs bytes maps the permitted range and unmaps before the next handoff.

| Mode | Sender after export | Receiver and completion |
|---|---|---|
| **Transfer** · app to Rialto | Gives up its sole local reference. A live map or extra reference prevents transfer. | Import establishes the new owner. Only the exporter can cancel before import and recover the original range and reference. |
| **Borrow** · Rialto to DRM | Retains ownership and suspends payload access. | DRM gets temporary read access. After its last read it unmaps and returns the exact ticket, including on failure. Unmapping alone leaves the loan active. |

### From the decryptor to DRM and back

The RDK OCDM adapter sends the ticket and crypto metadata through DataExchange without staging ciphertext. The middleware DRM service imports the loan for `DecryptWithHandle`. If it calls the DRM HAL, the adapter supplies the encrypted input as a payload FD, byte offset and size. The reply to Rialto carries clear bytes or a secure video path (SVP) token with its own header and length.

> **Two failures, two retries.** If delivery to Rialto fails, cancel before import and resubmit the saved MediaSegment with a fresh ticket. Reconcile an uncertain delivery first. After HDCP reauthentication or license renewal, the decryptor can lend the same ciphertext again. A flush discards late output and keeps any active read pinned until it ends.

## 3. Which calls can stay local?

Two tables serve different purposes. The private table answers “What does this process hold?” The shared table answers “Who can use this allocation now?” The host remains responsible for creating and reclaiming storage.

| Location | State and responsibility | Status |
|---|---|---|
| **In each process** | Allocation or import adds a handle, range, reference count and any loan ID. Range queries, `xp_ref` and non-final `xp_unref` stay local. Transfer export, loan return or final unref removes the entry. | Implemented in the standalone client. The library maintains the list. |
| **Shared per pool** | One slot records the current holder, ticket, borrower, byte bounds, generation and active map. Pool flags permit local transfer, borrow and map operations independently. | Version 1 layout and recovery tests exist. Live helpers still call the host. |
| **In the service** | Pool membership, provider resources, block reservation, space accounting and final reclamation. Protected records stay private. | The prototype also keeps all live ownership records here. |

### What a trusted map does

After attaching the shared memory (SHM) pool, the helper checks the handle, generation, access mode and bounds under the pool lock. It pins the slot before returning **local pool base + block offset + allocation offset**. Unmap clears the matching pin. Only the control table is needed to forward a ticket.

```mermaid
flowchart LR
  A["11 · recorded in loopback"] -->|Local maps and unmaps| B["7 · projected"]
  B -->|Local handoffs| C["2 · projected"]
```

The loopback test recorded 11 requests per sample for 100 samples of 4,096 bytes each. Each had one write and one simulated DRM read. Local maps would save four requests and local handoffs five more, leaving allocation and reclamation. Projections assume an attached pool and available ticket IDs. Counts exclude media IPC, setup and recovery.

> **Recovery and trust.** One robust process-shared mutex protects each pool. A recovery record saves the slot index and previous contents before an update. After a writer dies, the next lock owner rolls back only an uncommitted update. A writable control table assumes cooperating participants. Other clients use service-mediated checks.

## 4. How providers register and allocate

The host supplies an ordered list of providers when it creates the service. Each provider advertises memory type, reuse order, CPU read and write access, transfer and borrowing. This lets the same client API serve streams with different storage and lifetime requirements.

### From a stream request to a block

1. **Choose once per pool.** The helper passes hints in `XPStreamConfig`. The service checks capabilities and calls `Provider::open` in preference order. `XP_UNSUPPORTED` permits another compatible provider. Other failures stop selection. A secure request must never fall back to host memory.
2. **Allocate and retain.** The selected `PoolProvider` reserves a block. The service keeps its provider key private and issues a handle. The pool keeps the same provider while allocations are live. Closing the local pool stops new allocations without invalidating outstanding handles.
3. **Retire once.** When the last owner, ticket and map are gone and native use has ended, mark the record retiring. The host claims it once and calls the provider outside the pool lock. The provider decides when those bytes can be reused.

| Provider | Intended workload | Access and reuse |
|---|---|---|
| **SHM ring** | Ordered, compressed audio or video. One payload region per pool. | Attach once and map by offset. If A, B and C arrive in order, freeing B first leaves its space blocked until A is released. |
| **Independent FD** | Buffers with unrelated lifetimes. DMA-BUF is a target backing. | The service keeps the base FD. On Linux the helper obtains a local FD on demand via `SCM_RIGHTS`. A forwarder needs none. B can be reclaimed independently of A. |
| **SoC secure** | Protected output written by DRM and consumed by a decoder. | The vendor enforces exclusive native access. CPU mapping can be unavailable. Completion and ownership determine reuse. |

### Sizing the host pools

Rialto targets separate audio and video pools per pipeline. Size for encoded bitrate, queue depth, largest sample, retained retries and ring wrap. Use video dimensions or audio channels, sample rate and bit depth as hints. On exhaustion apply backpressure. When a stream outgrows its profile, open a new pool and drain the old one.

> **Prototype boundary.** The fixture supports one configuration per media kind and excludes secure providers. Its two Linux FD modes exercise transport and lifetime. Production ring sizing, DMA-BUF synchronization and secure selection still need validation.

## 5. Two ways to integrate secure memory

AVBuffer runs in middleware in both designs. Applications use an opaque `XPHandle` for each allocation. The vendor supplies secure memory either inside AVBuffer or through a separate AIDL service.

```mermaid
flowchart LR
  A["1 · Middleware wrapper"] --> B["AVBuffer"] --> C["HAL provider · shared library inside AVBuffer"]
  D["2 · Middleware wrapper"] -->|Host| E["AVBuffer"]
  D -->|Secure| F["AVBufferHal"]
```

| Option | Where the call goes | What to validate |
|---|---|---|
| **1. Shared library** | The vendor registers a secure provider inside middleware AVBuffer. One AIDL endpoint serves both memory types. | Can the library operate with the service's privileges? Agree on a stable provider interface, versioning and cleanup. |
| **2. Separate service** | The middleware wrapper calls AVBuffer for host allocations and `AVBufferHal` directly for secure allocations. | Can another process recover the binding after a handoff? Measure lookup cost and recover safely from service restarts. |

### What the DRM and decoder HALs receive

**Host memory** travels as `(FD, offset, size)`. **Secure memory** travels as a HAL-issued handle. In either deployment the adapter translates each buffer before calling the HAL. A single decrypt can read an encrypted host range and write to secure handle 37. The secure decoder then receives 37. A clear decoder receives a host range.

For example, middleware associates XP handle 9001 with HAL handle 37. Middleware tickets carry 9001. The binding must survive exporter exit. Its storage and delivery remain open. The HAL needs no middleware table or common mask.

### Who frees the destination?

The DRM HAL resolves 37 locally for the write. Once it finishes, DRM returns control of the allocation. Decoder rejection permits retry without another decrypt. Acceptance gives the decoder responsibility for disposal.

> **Native release is a separate step.** With vendor support, `release()` detaches the resource so it survives service shutdown. The decoder owns it until hardware accepts it and frees it after use. If hardware only borrows, the decoder frees it on completion. Ordinary AVBuffer `free()` returns storage to the pool and cannot perform this detach.

## 6. Decisions on record

These are the working design decisions for xp_alloc. The implementation status below distinguishes a chosen contract from a feature running in the product.

| Decision | Consequence for the design |
|---|---|
| **Keep the allocator general purpose.** | The C API understands streams, pools, handles and byte ranges. Rialto, GStreamer, DRM and pipeline policy belong in adapters. Firebolt native has no GStreamer dependency. |
| **Host AVBuffer in middleware.** | Keep `XPHandle` and transfer tickets inside middleware. The native connection supports legacy platforms and independent tests. |
| **Translate at the HAL boundary.** | Supply a payload FD, byte offset and size for host memory or the HAL-issued handle for secure memory. This applies to both secure provider options. |
| **Separate ownership from access.** | Import, queue or discard without realizing the payload. Export moves a reference or grants a temporary loan. A process maps bytes or acquires a native object only when needed. |
| **Preserve retryable input.** | Retain the prepared segment across submission retries. Lend ciphertext read-only for each decrypt attempt. Handle results separately and reject clear output when protection is required. |
| **Keep storage under provider control.** | Middleware manages host pools and ownership. Trusted helpers commit slot updates under one lock per pool. The secure implementation enforces native access and disposal. |
| **Choose providers by capability.** | Keep reuse policy and native access inside each provider. Prefer a ring for ordered data and independent allocations for arbitrary release order. Keep secure access under vendor control. |
| **Deliver in two phases.** | Prove host-memory input and retry first. Preserve the existing output path. Add protected destination management and decoder handoff separately. |

### Implementation status

- **Available for review.** The standalone C and C++ harness tracks local references, keeps allocation records in the service and selects providers. The Linux demo uses three clients. GStreamer has a proposed header and syntax examples.
- **Specified and tested in isolation.** The shared table layout, ticket checks and interrupted-update recovery have dedicated fixtures. The running demo still routes map and transfer operations through the service.
- **Pending integration.** Wire live shared slots into the standalone host and helpers, validate the AVBuffer adapter with a substitute service, then test the GStreamer binding with synthetic peers before changing Rialto, OCDM or DRM.

## 7. Decisions still open

The design places AVBuffer in middleware and defines the two buffer forms at the HAL boundary. Phase 1 needs a compatible transport. Phase 2 must select the secure provider integration.

### Phase 1 · Host memory and integration

| Question for review | Evidence needed to close it |
|---|---|
| **How is AVBuffer hosted?** | Define startup and shutdown, authenticated pool admission, Binder death or socket disconnect handling, and recovery after lost replies or restarts. |
| **How should the HAL receive the FD?** | Compare passing the FD on each call with registering it once and referencing it by ID. Preserve the byte range. Test asynchronous input completion and HAL operation without middleware. |
| **How much memory is enough?** | Measure queued encoded bytes, largest samples and retry retention by stream profile. Set limits, unknown-stream defaults, provider preferences, replacement rules and memory quotas. |
| **How do existing clients migrate?** | Finalize MediaSegment adoption and copy rules, ticket negotiation, batch ordering, partial delivery and fallback with older peers. Verify that extraction, cancellation and retry release exactly one reference. |
| **Can each CDM consume this input?** | Verify read-only input, separate results and cleanup. Today's RDK DRM and decoder calls take numeric handles. Agree how to add FD ranges and reject unsupported requests. |

### Phase 2 · Vendor contract

Choose the shared library or `AVBufferHal`. For the latter, decide how to publish, resolve and retire handle bindings. Test mixed host and secure inputs, decoder rejection, service death and exactly one final disposal. Both options require a vendor agreement on native access, detach and completion.

> **Recommended next checkpoint.** Run the same standalone transfer, loan, cancellation, retry and crash cases with service-owned records and with shared slots. Compare backing identity, reclamation counts and host requests. Then measure CPU time, peak memory and latency at equal throughput before claiming an end-to-end improvement.

### Further reading

The [design](xpalloc-design.md) and [engineering companion](xpalloc-implementation.md) describe revision 22. Compare the [standalone harness](README.md#standalone-harness) and [public API](include/xpalloc/xpalloc.h) for current behavior.
