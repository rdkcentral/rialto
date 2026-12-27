# xp_alloc — Cross-process media allocation

**Design for review · Revision 22**

## 1. Design at a glance

`xp_alloc` is a general-purpose cross-process allocator. Its goal is to
reduce the CPU time and memory required to move data through a pipeline.
This document describes its use in Rialto.

**Firebolt native and GStreamer applications use one allocation API.**
Firebolt native calls `xp_alloc` directly. GStreamer uses `GstXPAllocator`,
a thin wrapper over the same API. Both paths deliver a `MediaSegment`
containing a handle, a byte range and the metadata needed to play the frame.

The goal is for DRM to read the same compressed ciphertext the producer
wrote. Application, RialtoServer and DRM can run in separate processes.
On the input path, only descriptors and media metadata travel in media IPC.
The decrypt reply carries clear bytes or a serialized secure video path
(SVP) token, depending on the required output. A process can
own, queue, forward or discard a frame without obtaining a local pointer.
We call obtaining local access to the underlying memory **realization**.

**AVBuffer runs in middleware.** It manages host memory for compressed input.
The vendor supplies secure memory through a registered shared library or
a separate `AVBufferHal` service. Both designs expose the same middleware
handle to callers. The secure integration choice remains open.

For trusted shared-memory (SHM) pools, the shared table lets each process's
helper manage handoffs and maps locally between allocation and reclamation.
A parser can read a sample or DRM can retry a loan without a round trip to
the allocator once the pool is attached. The application still sends the
ticket and media metadata to its peer.

```mermaid
flowchart LR
    subgraph App["Application process"]
        F["Firebolt native"] -->|segment| C["RialtoClient"]
        G["GstXPAllocator<br/>RialtoMSE sink"] -->|segment| C
    end
    C -->|TRANSFER| S["RialtoServer<br/>AppSrc · CENC parser"]
    S --> Path
    subgraph Path["Decryption"]
        direction TB
        D["Rialto decryptor"] --> A["RDK OCDM adapter"]
        A -->|BORROW| K["DRM service"]
    end
    Path --> O["Existing<br/>output path"]
```

| Producer input | Payload copies | How the sample enters RialtoClient |
|---|---:|---|
| Firebolt native writing into an XP allocation | 0 | Give the existing handle to a MediaSegment with the sample offset and length. |
| One transferable block of XP-backed GstMemory | 0 | The sink extracts the handle once and gives it to a MediaSegment. |
| Ordinary CPU-readable GstBuffer | 1 | The sink copies the bytes into one XP allocation. The resulting MediaSegment survives retries. |

Count copies from the producer's final write until the content decryption
module (CDM) consumes the input. Mapping the same backing in another process
copies no payload. Timestamps, initialization vectors and subsample tables
may be serialized. Existing native pointer callers can use the legacy
payload path. Zero-copy delivery requires handle support at each hop.

**Judge the result across the whole pipeline.** Compare total CPU time per
sample and peak memory against the existing path at the same throughput
and queue depth. A saved copy can be offset by extra IPC, repeated mapping
or an oversized pool. Count shared storage once and include unused pool
capacity when planning the memory budget.

**Phase 1** covers non-secure input pools, transfer to Rialto, temporary
DRM access and retry. Clear samples can use the first hop and skip decryption.
Encrypted samples retain the platform's existing clear or SVP output path.
Returning clear bytes can require an output copy. **Phase 2** adds
xp_alloc management of protected output, secure resource migration,
device synchronization and final release to hardware decoders.

## 2. One API for both producers

**Middleware owns the AVBuffer service and client wrapper.** XPAllocHelper
hides service selection and handle translation behind the `xp_alloc` API.
The preferred connection uses AIDL. A native connection preserves the same
semantics on legacy platforms. The diagram shows the host allocation path.

A Firebolt native application can use AVBuffer without linking GStreamer.
Likewise, a GStreamer application can run on a legacy platform. The platform
selects the service independently of the application framework.

```mermaid
flowchart TB
    F["Firebolt native"] --> X
    G["GStreamer"] --> W["GstXPAllocator"] --> X
    C["RialtoClient and DRM session"] --> X
    X["xp_alloc C API"] --> H["XPAllocHelper · one client per process and allocator instance"]
    H -->|Preferred| V["AVBuffer AIDL and AVBufferHelper"]
    H -.->|Legacy platforms| N["Native service connection"]
    V --> L["Allocation service · lifetime and provider selection"]
    N -.-> L
    classDef preferred fill:#d6f3e7,stroke:#087364,stroke-width:2px
    classDef legacy fill:#f3f6fa,stroke:#8796a7
    class V preferred
    class N legacy
```

The application and RialtoClient share one `XPClient` for their pipeline
in the application process. RialtoServer and DRM each have their own client.
The platform supplies these connections at pipeline setup. They remain
valid until local users finish. Applications specify stream requirements.
The service selects a provider and pool and keeps their identifiers private.

### What an application holds

| Type | Purpose | Lifetime |
|---|---|---|
| `XPClient *` | Process-local connection to an allocator instance | Supplied at setup. Never sent through IPC. |
| `XPPool *` | Opaque local allocation context | Open once per stream configuration and close when no more allocations are needed. GstXPAllocator manages this for GStreamer. |
| `XPHandle` | Opaque 64-bit identity of an allocation | Allocation grants one local reference. Copying the number grants none. |
| `XPMapping *` | Temporary access to bytes in this process | A pointer is valid only between successful map and unmap calls. |

### Which bytes form the sample?

The handle identifies the allocation. **Offset and length describe the
sample.** A native producer usually supplies offset zero and the number of
bytes written. For GStreamer, the sink takes the visible range from GstMemory
before extraction. Offsets are relative to the start of the allocation.

For example, a 4096-byte allocation might have a 128-byte prefix followed
by a 3000-byte sample. The client records the handle, offset 128 and length
3000 on the MediaSegment. A parser can address a 512-byte region starting
256 bytes into that sample at allocation offset 384. This calculation
requires no map, IPC or new allocation.

```text
allocation [0, 4096)    sample [128, 3128)    region [384, 896)
```

The helper may group the three fields internally as `XPBufferView`.
Applications need no separate view object or view lifetime. The allocator
validates each range against the sender's authorized bytes before granting
access. Mapping a received range returns its first byte, so a caller never
adds the sample offset twice.

### Firebolt native

The application opens a pool using stream capabilities, allocates a handle
and writes directly into the mapping. The following C sketch shows the
successful path for one sample. Check each result before continuing.

```c
XPStreamConfig stream = {
    .kind = XP_VIDEO, .peak_bitrate_bps = 12000000,
    .video = {.max_width = 1920, .max_height = 1080}
};
XPPool *pool = 0;
xp_open_pool(client, &stream, &pool);   /* Once per stream */

XPHandle handle = 0;
XPMapping *map = 0;
xp_allocate(pool, sample_size, &handle);
xp_map(client, handle, XP_WRITE, &map);
produce(xp_writable_data(map), sample_size);
xp_unmap(&map);
```

Give the existing reference to the MediaSegment. If the producer abandons
the allocation before that handoff, it releases the reference with
`xp_unref`. At stream teardown, `xp_close_pool(&pool)` ends the caller's
use of the pool. Outstanding allocations remain valid while in use.

### GStreamer binding

```c
XPStreamConfig video = {
    .kind = XP_VIDEO, .peak_bitrate_bps = 12000000,
    .video = {.max_width = 1920, .max_height = 1080}
};
GstAllocator *allocator = gst_xp_allocator_new(client, &video);
GstBuffer *frame = gst_buffer_new_allocate(allocator, sample_size, NULL);
/* Fill through gst_buffer_map(..., GST_MAP_WRITE) and gst_buffer_unmap(). */
```

The wrapper translates GStreamer operations into core calls. The service
manages provider selection and cross-process lifetime.

| GStreamer operation | Effect on the handle |
|---|---|
| Construct or dispose allocator | Open or close the allocation context using the stream configuration. |
| Allocate memory | `xp_allocate` grants one reference. GstMemory assumes responsibility for releasing it. |
| Map or unmap | Translate the flags to the requested access and apply the visible range once. Unmapping ends local access. |
| `WrapHandle` | On success, GstMemory assumes responsibility for one existing reference. No map or extra reference is needed. |
| `ExtractHandle` | On success, detach the existing handle immediately. The caller assumes responsibility for it. The local reference count and service owner stay unchanged. |
| Destroy memory | Release the reference only if the handle is still attached. A detached wrapper has nothing to release. |

**Extraction separates the two lifetimes.** The wrapper can be destroyed
immediately after extraction. It can no longer map or export that allocation.
Extraction does not call `xp_ref`, `xp_unref` or any IPC transfer operation.
There is no later completion call into GstMemory.

Require exclusive access to the block during extraction. Active maps,
shared buffers or dependent children prevent detachment. A failed extraction
leaves the wrapper intact. On the decrypt path, the adapter reads the handle
and range while keeping the wrapper attached, so Rialto can lend the bytes
and use them again after the loan ends.

## 3. MediaSegment submission and retry

There are two distinct handoffs. First, a producer gives an existing
reference to a **MediaSegment in the same process**. Later, RialtoClient
exports the allocation **across processes** when `addSegment()` accepts
that segment. Only the second handoff changes the allocation's ownership record.

### Preparing the segment

Collect the source ID, timestamps, duration, codec information, protection
metadata and valid byte range before releasing the input buffer. The native
producer supplies its handle directly. The GStreamer sink calls
`ExtractHandle` once. For conventional input the sink writes each source
span directly into a single XP allocation to avoid a temporary merge copy.

The client retains a self-contained MediaSegment that takes responsibility
for releasing one handle reference. If constructing the segment fails
after extraction, the extracting caller must release the reference. Once
the segment has adopted it, the client can release all original GStreamer
objects. A shallow metadata copy cannot duplicate that responsibility.

```cpp
// Illustrative handle-backed MediaSegment API, common to both producers.
segment->adoptHandle(handle, offset, length);
auto result = pipeline->addSegment(requestId, segment);
```

### Submitting the segment

RialtoClient reserves space for the descriptor and prepares the media
metadata before exporting the handle with `XP_EXPORT_TRANSFER`.
`haveData()` announces the accepted batch. Before acceptance the caller
retains the MediaSegment. After acceptance RialtoClient retains the segment
metadata and ticket until delivery is resolved.

| Outcome | Who holds the allocation? | What the client does |
|---|---|---|
| `NO_SPACE` or rejection before export | The MediaSegment still holds its local reference. | Send any accepted batch. Retry the retained segment on the next request, or release it if abandoned. |
| `addSegment()` returns `OK` | The pending ticket pins the allocation. Export consumed the local reference. | Retain the segment metadata and ticket. Avoid a second unref. |
| IPC fails before import | A successful cancellation restores the original reference. | Reattach the restored reference to the retained segment and resubmit it with a fresh ticket, or release it on abandonment. |
| IPC outcome is uncertain | The ticket may already have been imported. | Resolve the ticket and request outcome before retrying. A failed cancellation alone cannot establish delivery. |
| RialtoServer imports the ticket | The server has the receiving reference. | Retire the sender's record when delivery is confirmed. Never export the same reference twice. |

**The client retries the MediaSegment.** No retry requires the original
GstMemory, another extraction or another copy. For partial batch delivery,
resolve each ticket independently and preserve sample ordering. A flush
discards pending segments and releases only the references the client
still holds or successfully recovers.

## 4. Ownership across processes

The library maintains each process's handle list. Clients call allocation,
import, export and release operations. They never register individual handles
in a separate table. `xp_ref` adds a local reference to an owned handle and
`xp_unref` drops one. Only the last local unref changes the shared ownership
record. An extra local reference blocks an exclusive transfer.

### Shared allocation table

**Each pool has one allocation table, and each live allocation has one
record in that table.** Trusted helpers can attach a pool's control table,
accept a transfer and lend the sample onward without ever attaching the
payload. For protected pools the service and provider keep ownership
state private.

| Where state lives | What belongs there |
|---|---|
| Service | Pool membership, provider resources, allocation and reclamation, recovery after client death. |
| Shared table | Allocation identity, block offset and capacity, holder and authorized bytes, one pending transfer or loan, borrower and active mapping. |
| Process | Local reference counts, cached pool base address, mapping objects and any local descriptors or native pointers. |

At pool setup, the service publishes the table format and the operations
that helpers may perform locally. A helper checks the table before using
it. Each slot holds one allocation. A slot can be reused after reclamation,
so the helper checks the handle and generation before acting on a cached
slot. This prevents a delayed unmap from clearing a newer allocation's pin.

**One mutex per pool protects every record in that pool.** The service
initializes the mutex once in the shared control region. Every attached
process locks the same object. An audio update can proceed independently
of a video update. The helper releases the lock before sending a message,
calling a provider or reading the payload.

Each change to a single record commits atomically. Each pool has one
recovery record containing the **slot index**, the previous contents of
that slot and a commit marker. If a writer dies mid-update, the next lock
owner checks the marker and restores only the indicated slot. If the
change already committed, it keeps the new record. The service then
handles any interests left by a dead client. A committed export alone
cannot establish whether the peer received the message.

The service controls which processes can join a pool. If participants
cannot trust one another to update the record, ownership changes go
through the service. Protected resources always remain subject to the
secure provider's checks.

The table is private to the service and its helpers. Applications still
use `XPHandle`. The only allocation information sent over media IPC is the
ticket, including its authorized byte range.

An allocation has at most one holder and at most one outstanding handoff or loan.
A ticket binds a handle, byte range, mode and attempt ID to one allocator
instance. Its `epoch` changes when the allocator restarts, so a delayed
ticket cannot claim a new allocation with reused identifiers. The client
library and IPC endpoints manage these tickets.

### Finding the right pool

Every `XPHandle` belongs to the middleware allocator instance. Its internal
pool identifier selects the middleware pool. The helper checks the full
handle and generation before using a record. Forwarding a ticket preserves
the handle and authorized range without mapping the payload.

| What the wrapper knows | What it can do |
|---|---|
| Pool requirements | Choose the endpoint when opening a pool, before any buffer handle exists. |
| Middleware pool identity | Find the pool's control table or private provider record and the service responsible for new allocations. |
| Middleware handle and valid ownership or loan | Authorize the requested operation and resolve the provider's handle when required. |

Middleware and the vendor can assign their own numeric values independently.
A separate HAL service needs no reserved issuer bits in either handle.
The middleware pool identifier stays internal to xp_alloc. A vendor pool
token remains opaque and is never decoded as a middleware pool identifier.

### Two export modes

| Event | `XP_EXPORT_TRANSFER` | `XP_EXPORT_BORROW` |
|---|---|---|
| Typical use | Player sends a sample to Rialto | Rialto submits one decrypt attempt |
| Successful export | Move the sender's sole reference into the pending ticket. No extra unref. | Keep the lender's reference. Suspend the lender's payload access until return or cancellation. |
| Successful import | Receiver adopts one local reference to the exported range. | Receiver gets temporary read access to the exported range. |
| Completion | Receiver unrefs or transfers onward. | Receiver calls `xp_return_handle` with the original ticket, including on decrypt failure. |
| Cancellation before import | Restore the sender's reference and original extent. | End the pending loan. Keep any existing lender references. |

`xp_export_handle` exports the sender's entire authorized range.
`xp_export_range` narrows it to a nonempty interval starting at an
allocation-relative offset. Neither operation copies bytes or splits the
allocation. A transfer leaves the sender with no access to the unused bytes.
A transfer with multiple local references returns `XP_BUSY` to preserve
exclusive handoff. Both modes reject an active map or outstanding export. On a
rejected export, the caller retains its reference. A successful export pins
the allocation before the sender can lose access.

### Import, cancellation and return

An export names no destination process. The first other authorized client
to present the exact ticket to `xp_import_handle` claims it
atomically. Knowing the numeric handle alone is insufficient. Import is
explicit and performs no payload access. This lets a server import, queue
and flush a sample without ever calling `xp_map`.

Only the exporter can call `xp_cancel_export`, and only until import wins.
Cancellation of a transfer restores the sender's **original** range, even
when the exported range was smaller. Once imported, a borrower must use
`xp_return_handle` with that attempt's ticket after its final read. A late
return cannot complete a newer borrow of the same handle.

```mermaid
stateDiagram-v2
    [*] --> Held: allocate
    Held --> InTransit: export TRANSFER
    InTransit --> Held: receiver imports or sender cancels
    Held --> LoanPending: export BORROW
    LoanPending --> Held: cancel
    LoanPending --> Borrowed: import
    Borrowed --> Held: return or borrower exit
    Held --> Draining: last unref with active map
    LoanPending --> Draining: last lender unref
    Borrowed --> Draining: last lender unref
    Draining --> Retiring: last ticket and map released
    Held --> Retiring: last unref while idle
    Retiring --> [*]: service reclaims once
```

An imported borrow cannot be retained with `xp_ref`, dropped with `xp_unref`
or exported again. The borrower can pass the handle to a synchronous native call
or map the authorized range with `XP_READ`. Unmap ends CPU access. Return ends the loan. A live map
blocks return. After return the lender can resume access if it
still has references. A flushed frame stays pinned until completion.

### Who requests the final release?

For trusted SHM, the helper that removes the last outstanding use marks the
record **retiring** before unlocking. It then asks the service to reclaim
that allocation. No new map or handoff can start on a retiring record.

| Order of events | Who requests reclamation? |
|---|---|
| DRM returns the loan, then Rialto drops its final reference | Rialto's helper on the final `xp_unref`. |
| Rialto flushes first, then DRM finishes reading | DRM's helper on `xp_return_handle`. Unmapping alone leaves the loan active. |
| An owner drops its last reference while mapped | The owner's helper on the matching `xp_unmap`. |
| A process exits before sending its reclamation request | The service finds the retiring record during disconnect cleanup and completes reclamation. |

The provider receives one release even if a request is repeated. For a
ring, physical reuse can still wait for earlier blocks to drain.

## 5. Following an encrypted frame

The two IPC hops serve different purposes. The producer is finished with an
accepted frame. Rialto may still need the ciphertext after DRM returns an
error. The first hop transfers ownership and the second lends read access
for one attempt. The sequence shows a trusted SHM pool after setup.
Each note about a ticket or a map describes work by the local helper.

```mermaid
sequenceDiagram
    participant P as Native caller or sink
    participant C as RialtoClient
    participant S as Allocation service
    participant R as Rialto pipeline
    participant D as OpenCDMi
    P->>S: Allocate non-secure input
    Note over P: Prepare MediaSegment once
    P->>C: addSegment
    opt Insufficient batch space
        C-->>P: NO_SPACE (no export)
        P->>C: Retry retained segment
    end
    Note over C: Export TRANSFER in shared table
    C-->>P: OK
    Note over C: Retain segment and ticket
    opt Send failed before import
        Note over C: Cancel ticket and recover reference
        Note over C: Re-export with fresh ticket
    end
    C->>R: haveData with ticket and metadata
    Note over R: Claim transfer in shared table
    Note over R: Queue unmapped, parse if needed
    loop Each decrypt attempt
        Note over R: Export BORROW for sample range
        R->>D: Borrow ticket and crypto metadata
        Note over D: Claim loan and map if needed
        D->>D: DecryptWithHandle
        Note over D: Produce separate output and unmap any input
        Note over D: Return loan in shared table
        D-->>R: Status and typed result on success
        Note over R: Transform on success, retain input for retry on failure
    end
    R->>S: Reclaim on final unref after loan return
```

### RialtoServer

Import the transfer and call `WrapHandle` to create an AppSrc buffer without
copying the payload. If wrapping fails, release the imported reference.
Once wrapped, the last GstMemory unref releases the attached handle on
success, terminal failure or flush.

A CENC parser that needs NAL bytes maps the range locally. Rewriting the
sample requires exclusive writable access, enough space and corresponding
updates to the valid length and subsamples. Unmap before export. If the
parser can work from metadata, the handle can cross both IPC boundaries
with just one additional realization in DRM before decryption.

### DecryptWithHandle

**The ciphertext is a read-only input. The decrypt result has its own
storage.** The RDK OCDM adapter keeps the input attached to GstMemory and
exports a read-only `XP_EXPORT_BORROW` for the sample range. DataExchange
sends the ticket, offset, length, IV, key ID, scheme, pattern, subsamples
and stream properties. It also conveys the output requirements, including
any preallocated secure destination. No ciphertext is staged in an SVP
block or copied into DataExchange.

The DRM service imports the loan before calling the media key session.
The session obtains the authorized input range from the imported handle.
This sketch assumes the output policy and any preallocated destination
are available to the session for this attempt. `DecryptWithHandle` is a
middleware call. If the session invokes the DRM HAL, it translates each
buffer as described in section 6. Section 7 covers native access inside
the process that calls the SoC.

```cpp
uint8_t* decryptedContent = nullptr;
uint32_t decryptedContentSize = 0;
auto result = mediaKeySession->DecryptWithHandle(
    handle, &decryptedContent, &decryptedContentSize,
    &sampleInfo, &streamProperties);
```

The return value is the operation status. On success, `decryptedContent`
points to a result block local to the DRM process. DataExchange returns
the encoded block to Rialto. No pointer crosses IPC. The result must be
independent of the borrowed input before DRM ends the loan. On every
completion path DRM finishes all reads, unmaps any local pointer and returns
the borrow ticket before publishing the reply. Once DataExchange has
copied the block, DRM can release the local result storage. A secure
destination must remain live until the transform adopts it or the result
is discarded.

### What the decrypt reply contains

Use the existing SVP header semantics for both forms of output. The proposed
reply starts with a versioned header identifying the result type, the
logical sample size and the metadata needed to interpret the result. The
negotiated format defines the header and token lengths.

| Result type | What travels back through DataExchange | What the Rialto transform does |
|---|---|---|
| `InPlace` | Header and decrypted sample bytes, when clear output is permitted. | After the loan ends, apply the bytes to the writable sample range or replace its memory if required. |
| `Handle` | Header and a serialized SVP token. The protected bytes stay in secure memory. | Reconstitute the secure buffer from the token and attach it to the output GstBuffer using the retained subsample metadata. |
| `PreAllocatedHandle` | Header identifying the previously supplied secure destination and its valid data size. | Complete the existing destination's handoff exactly once. |

**`InPlace` describes the result at the caller.** Only Rialto can update
the original sample, after a successful decrypt and return of the loan.
The SVP token identifies the secure output independently of the borrowed
input `XPHandle`.

`decryptedContentSize` counts all encoded reply bytes, including the header.
The header's `DataSize` describes the logical media bytes represented by
the result. For a 3000-byte decrypted sample, the clear reply includes
3000 payload bytes. The SVP reply can describe those same 3000 bytes with
only the header and token. The receiver reads the reply by its encoded
length and validates the type, bounds and output policy before transforming
the buffer. A protected-output request must reject a clear reply.

A CDM that can only overwrite its input needs a separate writable working
buffer or a different decrypt entry point. Copying ciphertext into that
working buffer would fall outside the zero-copy input path.

### Retry after HDCP reauthentication or license expiry

The decryptor retains the original ciphertext, byte range and crypto
metadata. A failed attempt returns a status with no usable output
(`nullptr`, zero bytes). Discard partial results and release any unclaimed
secure output. Skip the transform. On a retryable failure, wait for
recovery outside the allocator lock. Retry with a
fresh borrow ticket for the same bytes. A flush invalidates queued attempts
and suppresses late output. An in-flight read keeps its allocation pinned
until the borrower finishes. A successful reply arriving after a flush
must still release its result and any unclaimed token.

## 6. Allocation service and registered providers

**Middleware AVBuffer hosts the non-secure providers.** It selects a
compatible provider for the requested stream and use and keeps the choice
for the pool's lifetime. The diagram shows the shared-library option, where
the secure provider also registers in AVBuffer. With a separate secure
service the middleware wrapper routes secure requests directly to it.

```mermaid
flowchart TB
    C["Stream requirements and access needs"] --> S["Allocation service"]
    S --> R["Registered providers"]
    R --> M["Shared memory<br/>Ring buffer per pool"]
    R --> D["DMA-BUF<br/>FD per allocation"]
    R --> B["SoC secure buffers<br/>Protected memory"]
    M --> F["Ordered media samples"]
    D --> I["Independent lifetimes"]
    B --> H["Secure decoder path"]
```

### Provider selection and lifetime

| Provider | Suitable use | How memory becomes reusable |
|---|---|---|
| Shared-memory ring buffer | Ordered compressed audio and video. Each pool has its own shared-memory region. A process can attach it once and resolve an allocation by offset. | Mark released entries complete. Advance the reclaim position only past consecutive completed entries. A held frame can delay reuse of later space. |
| DMA-BUF file descriptors | Allocations created and released in arbitrary order. The provider retains a base FD and supplies local access on demand. | Reclaim managed allocations after references, tickets and native use drain. After a terminal release, the native owner controls reclamation. |
| SoC secure buffers | DRM writes into a protected destination that becomes the hardware decoder's compressed input. CPU mapping may be unavailable. | The provider manages exclusive access until the decoder calls `release()`. After hardware accepts native ownership, it frees the buffer when it finishes reading. |

For example, if frames A, B and C enter a ring in order and DRM is still
reading A, releasing B does not let the writer overwrite A. Once A is
released, the ring can reclaim A and B together. An independent DMA-BUF
for B could have been reclaimed earlier. Selection therefore depends on
how frames are retained as well as their size.

Providers register with the service at startup. Registration describes
supported memory types, access modes, lifetime
constraints and the ability to transfer or lend a resource. A provider
supplies allocation and release operations plus any process-local helper
needed for realization. The service checks capabilities before granting
access. An unsupported request must fail explicitly. A secure request can
never fall back to ordinary shared memory.

The ownership record identifies **who may access the allocation**. The provider
controls **how that process gets access**. The provider can defer FD
delivery or native token import until access is requested. It must keep
the backing alive during transit, including after the sender exits.
Unmapping alone never transfers ownership. Existing allocations keep their
provider until they drain.

### Which operations need the service?

**The selected service manages the pool's storage.** Middleware AVBuffer
allocates and frees host buffers. For a secure pool the responsible service
is AVBuffer with its registered provider or the separate `AVBufferHal`.
Only the ring provider reserves space and advances the reclaim position.
This keeps pool accounting and space notifications consistent across processes.

The shared table tells the service **when a buffer is safe to free**.
Marking a slot retiring prevents new access. The bytes become available
for reuse only when the provider reclaims them under its own rules.

| Operation | Trusted SHM pool | Independent FD | Secure buffer |
|---|---|---|---|
| Allocate and reclaim | Service | Service | Service and provider |
| Export, import, cancel or return | Local helper using the table | Can use the table when the provider permits a local handoff | Middleware can track a ticket privately. The provider enforces exclusive native access. |
| Map and unmap | Local helper after first attachment | Service grants access and supplies the FD on demand | Usually unsupported |
| Obtain a native resource | Unsupported for pool slices | Service supplies a local FD | Provider realizes a process-local native object |

At pool setup the service and helper agree which operations the helper
can perform locally. A process can accept, forward or discard an FD-backed
allocation without receiving an FD. The service supplies a descriptor
only when an authorized process requests CPU or native access. A handoff
that requires provider action goes through the service.

### Local mapping for shared memory

**Once a process has attached a shared pool, it can map and unmap
individual samples without calling the service.** The helper attaches
the payload region on first access. A process that only forwards handles
never needs to attach it.

The helper checks the caller, range and mode and marks the block as
mapped **under the same lock**. That mark pins the block against reuse.
If export succeeds first, the sender cannot map. If map succeeds first,
export returns `XP_BUSY` and the caller can retry after unmapping.

```c
/* The helper has checked and pinned the byte range. */
address = localPoolBase + blockOffset + allocationOffset;
```

For the sample in section 2, suppose the block starts at byte 8192 of
the pool. Mapping the received sample starts at byte **8320** (8192 + 128).
Mapping the parser's region starts at byte **8576** (8192 + 384).
Each process adds its own base address. No pointer crosses IPC.

`xp_unmap` clears only the matching map and leaves the pool attached.
The borrower still has to return its ticket. For a process that only
reads, the payload can stay mapped read-only while the separate control
table remains writable.

### One FD per allocation

**The service owns the base FD while it manages the allocation.** Its
provider creates the FD at allocation time and keeps it open while the
handle changes hands. The shared table contains no descriptor numbers.
An owner can transfer the handle or drop its reference without receiving
a descriptor. A terminal `release()` ends service management and gives
the caller an independently owned native resource.

Two messages serve different purposes.

- **Application IPC** carries the `XPTransfer` ticket and any application
  metadata. Export, import, cancellation and return do not deliver FDs.
- **Allocator IPC** supplies local access. For temporary access the service
  checks the caller, mode and range, then pins the allocation. On Linux it
  sends a reference to the base FD using `SCM_RIGHTS` on its private Unix
  socket. For CPU access the helper maps it and returns a pointer to the
  first authorized byte. For native access the helper can supply the FD
  and range directly, without a CPU mapping.

Consider one allocation written by A, transferred to B and lent to C.
Descriptor numbers below are examples local to each process.

| Operation | Service | A · Writer | B · Forwarder | C · Reader |
|---|---|---|---|---|
| A allocates | FD 17 | Owns handle | — | — |
| A maps for writing | FD 17 | FD 8 | — | — |
| A unmaps | FD 17 | Closes FD 8 | — | — |
| A transfers and B imports | FD 17 | Released ownership | Owns handle | — |
| B lends and C imports | FD 17 | — | Owns handle, access suspended | Holds loan |
| C maps for reading | FD 17 | — | No FD | FD 23 |
| C unmaps and returns | FD 17 | — | Access restored | Closes FD 23 before return |
| B drops the last reference | Closes FD 17 once all use ends | — | — | — |

The two application handoffs cost **zero descriptor deliveries**. The
two maps each require one. If B discards the allocation before lending it,
only the writer has received a local FD. If A exits after export, the
service still holds the backing for a valid ticket.

For independent allocations, the helper unmaps the local address and closes
the local FD before asking the service to release the map pin. Another map
obtains a fresh local descriptor. If delivery or mapping fails, clean up
partial local access and unwind the pin. The ownership or loan stays in
effect until its own completion or disconnect handling.

This policy differs from caching a shared pool mapping. Ranges and read
permissions are enforced through the helper for cooperating clients.
Descriptor delivery alone cannot revoke a retained copy or protect a byte
range against an untrusted process. Device access also requires the
provider's synchronization and completion guarantees.

### Read and write access on the common path

**Phase 1 keeps the read-only loan so the original ciphertext is available
for retry.** The helper checks the requested access, caller, ticket and
range together in the shared table for a trusted pool. For an independent
FD the service checks them when granting access. The helper exposes a
writable pointer only for an authorized write. These checks require no
separate permission request.

For trusted clients, use the least expensive mechanism that meets the
access contract. A forwarding process should never have to map a sample
to check its permissions.

| Resource | Default policy | When to do more |
|---|---|---|
| Shared pool | Attach on first access and reuse the mapping. Check each allocation through the API. | If a process only reads from the pool, choose a read-only attachment once when supported. Avoid switching protection for every sample. |
| Independent FD | Validate the requested mode when granting access. Use the existing descriptor delivery for that map. | Use a restricted native descriptor when the provider supports it and the consumer needs one. |
| Secure buffer | Require the provider to enforce exclusive native access and completion rules. | Reject unsupported operations if the provider cannot meet the required protection. |

API checks prevent cooperating callers from obtaining write access through
the helper. They cannot constrain a client that already holds a writable
native resource. For clients that require isolation, select a suitable
provider or reject the request. A read-only flag alone cannot supply that
guarantee.

### Native access and release

**A consumer can use a native resource while the service manages its
lifetime.** XPAllocHelper provides native access alongside `map()`.
The provider determines which forms of access it supports.

| Helper operation | What the caller receives | Who ends the lifetime |
|---|---|---|
| Map for CPU access | A temporary pointer | The helper unmaps it when the caller ends access. |
| Acquire native FD access | A helper-owned local FD, byte offset and length, without a CPU mapping | The caller ends access after the last device use. The helper closes the local FD and drops the pin. |
| Acquire secure write access | A process-local pointer to the SoC's native secure buffer object | The DRM service ends access after the SoC finishes writing. The managed handle remains valid. |
| Release to native ownership | A caller-owned FD or secure object that remains valid after AVBuffer service shutdown | The caller disposes of it through the native API or hands ownership to a consumer that accepts it. |

For example, a decoder that signals input completion can use temporary
access. Keep the access active through that signal, even if submission
returns earlier. A decoder that must retain the allocation beyond the
AVBuffer service lifetime requires a successful `release()` **before**
shutdown. The helper obtains the FD while the service is available.
The provider detaches the allocation from its reuse policy and drops its
base FD. The old `XPHandle` becomes stale. No later call to the service
is required to dispose of the native allocation.

Only an exclusive owner can release. A borrower cannot release the
allocation. Active maps, native access, extra references or pending tickets
block release. The provider must guarantee independent backing lifetime
and permission to hand over everything the FD exposes. A shared ring
cannot give one entry away by duplicating the pool FD. Unsupported
providers reject the request and leave ownership unchanged.

### Pool policy

Phase 1 targets a shared-memory ring for each active audio or video pool
in each pipeline. Pipelines with identical stream capabilities still have
separate pools. Give each process access only to the pools it needs. A
process with an entire pool mapped can see the bytes in that pool, so
separate trust domains require separate storage.

Use the kind and peak bitrate together with the active configuration hints.
Video supplies maximum dimensions. Audio supplies channel count, sample
rate in Hz and bits per sample per channel. Zero means unknown. For
compressed audio use the encoded bitrate to estimate storage. Account
for compressed data retained across all queues,
the largest access unit, retry retention, alignment, wrap padding and
space blocked by earlier live entries. A contiguous sample must fit
without crossing the physical end of the ring. Use bounded defaults for
unknown requirements and apply backpressure on exhaustion. A stream
change outside its current profile opens a new pool while the old one
drains. Registering multiple provider types does not require every
platform to supply all of them.

### AVBuffer and legacy deployment

Middleware owns the public handle namespace, application-facing lifetime
rules and non-secure pools. Its AVBuffer service supports trusted SHM and
independent FD providers. The vendor supplies memory operations that
require knowledge of the device. Firebolt and GStreamer callers use the
same API in both secure deployments.

| Connection | Responsibilities |
|---|---|
| AVBuffer over AIDL | The middleware wrapper opens pools, manages references and dispatches operations. AVBuffer provides host storage and reclaims it after the last use, even when a different client ends the final loan. |
| Native connection | Legacy platforms use the same ownership rules with a native service. RialtoServerManager can ensure availability before the first session server, including preload. |

This is the proposed RDK architecture. The current AVBuffer specification
assigns both heaps to the vendor and uses a common handle space for
application buffers and vendor frames. The team must agree on migration
for existing clients, including decoded frames returned by a HAL.
The standalone allocator can proceed independently of decoder HAL rollout.

### Secure buffer deployment options

**The open choice is how to supply secure memory.** Both options keep
AVBuffer in middleware. Neither requires a common handle mask.

| Option | Secure allocation path | Integration question |
|---|---|---|
| 1. HAL shared library | The vendor library registers a secure provider inside middleware AVBuffer. The wrapper calls AVBuffer. The service calls the provider locally. | Can the library be loaded, versioned and run with the privileges of the middleware service? |
| 2. Separate `AVBufferHal` | The middleware wrapper holds AIDL clients for both services. It invokes AVBuffer for host memory and `AVBufferHal` for secure memory. | How does each authorized process obtain a current mapping between a middleware handle and its HAL handle? |

**Service selection starts with the pool.** Before allocation, the wrapper
uses the requested memory type and remembers which service created the pool.
For an existing allocation, it looks up the middleware handle. A cached
binding lets the wrapper call the selected allocator directly. Publishing
or resolving the binding can require additional IPC. Both deployments
use the same buffer representations at the DRM and decoder HALs.

**Example for option 2.** The secure service returns HAL handle 37.
Middleware associates it with `XPHandle` 9001. A media transfer carries 9001.
The receiver can queue it without a pointer. When a vendor call needs the
secure allocation, the authorized wrapper resolves 9001 to 37. A return
transfer retains 9001. If the decoder declines the frame, the association
remains valid for retry. On acceptance the pipeline relinquishes its claim.
It must never issue a second free for the same allocation.

The association must remain available to an authorized importer after the
originating process exits. It expires on disposal, successful native detach
or invalidation of the service instance. The wrapper rejects stale records.
The location of the authoritative mapping and the cache policy remain open.

### What crosses the HAL boundary

**The middleware adapter translates each buffer before calling the HAL.**
`XPHandle`, `XPTransfer` and the ownership table stay in middleware.
The choice depends on the backing memory. Encrypted compressed input can
live in ordinary host memory.

| Backing | What the HAL receives | What the vendor does |
|---|---|---|
| Host SHM or an independent FD | A payload `(FD, offset, size)` triplet. The offset is relative to the start of the backing object. Size gives the length in bytes. | Validate the range and use a local mapping or import the FD into the device. |
| Secure allocation | An opaque handle issued by the HAL. The shared-library provider must expose a handle the vendor can resolve across processes. The separate service supplies it directly. | Resolve the handle in the vendor implementation. Any native pointer stays in that process. |

For example, the DRM HAL reads encrypted bytes from `(fd, 4224, 3000)`
and writes to HAL handle `37`. The secure decoder receives `37` with the
valid length and frame metadata. For clear playback the decoder receives
the host triplet for the clear frame. No vendor component needs to resolve
the middleware handle `9001`.

### Passing host memory to the vendor

The FD identifies payload storage. Middleware adds the block's offset in
that storage to the authorized sample offset exactly once. A block at
4096 with a sample starting 128 bytes into it gives byte offset 4224.
The adapter can pass an FD without mapping or copying the bytes.
For a reusable pool, registering the FD once and referring to it by ID
on later calls is a possible transport optimization. The range remains
explicit. A vendor test can supply its own FD without playback middleware.

Passing a descriptor leaves ownership unchanged. After a synchronous
decrypt finishes reading, middleware returns the loan and can keep the
ciphertext for retry. A decoder borrowing a ring entry asynchronously must
signal when it stops reading that specific input. Queue space alone cannot
authorize reuse. The current RDK DRM and decoder AIDL calls take numeric
handles. Carrying an FD range requires an agreed interface change or adapter.

## 7. Failure handling and secure buffers

For a managed allocation, return storage to the pool exactly once after
the last reference, outstanding ticket, active mapping and native use have
all ended. After a terminal `release()`, only the native owner frees it.

| Event | Required behavior |
|---|---|
| Allocation pool full | Apply backpressure or report an oversize access unit. This is distinct from a full `addSegment` descriptor batch. |
| Delivery outcome unknown | Attempt cancellation with the same ticket. Only success restores ownership. A stale reply alone cannot establish whether the peer processed the frame. Resolve the outcome before replay. |
| Flush during a borrow | Drop queued retries and the pipeline's local reference. The ticket pins the bytes until DRM finishes. Ignore output from the old pipeline generation. |
| Process exits | Detect native disconnect or Binder death. Remove the dead process's interests after native use ends. Preserve deliverable tickets and active loans. Reclaim abandoned tickets during pipeline teardown. |
| Allocation service restarts | Invalidate old sessions and queued tickets. Drain local access, discard cached mappings and reconnect with a new session epoch. |
| Provider cannot support a reversible loan | Return `XP_UNSUPPORTED`. Do not grant overlapping native access to an exclusive resource. |

### Phase 2 secure output and decoder handoff

**The DRM destination becomes the decoder's compressed input.** The
pipeline allocates it once from the secure provider. DRM writes directly
into it. The same protected allocation travels to the decoder without a
CPU mapping or a payload copy. The decoded picture has a separate lifetime.

Middleware tracks two allocations for decrypt. **C** is the encrypted
source from phase 1. The pipeline keeps C for retry and lends DRM read
access. **S** is the empty secure destination. DRM needs exclusive write
access to S. A read-only `XP_EXPORT_BORROW` cannot grant that access.

The diagrams use **C** and **S** as logical names. At the HAL boundary
C means the input FD range and S means the HAL-issued secure handle.
The native `release()` step assumes vendor support.

```mermaid
sequenceDiagram
    participant P as Pipeline
    participant D as DRM service
    participant V as Decoder HAL
    participant S as Secure provider
    participant H as Hardware decoder
    P->>S: Allocate protected destination
    S-->>P: Managed handle S
    P->>D: Source C and destination S
    D->>D: Resolve S locally and call SoC DRM
    D-->>P: End access, return control of S and valid length
    P->>V: Submit S and frame metadata
    alt Queue full
        V-->>P: Rejected, pipeline keeps S
        Note over P,V: Retry the same S when space is available
    else Accepted
        V-->>P: Accepted, decoder owns S
        V->>S: release(S)
        S-->>V: Native secure buffer N, retire S
        V->>H: Submit N
        H-->>V: Native ownership accepted
        H->>H: Free N after final use
    end
```

### Resolving the secure destination inside DRM

**The process calling the SoC resolves S locally.** With a DRM HAL, the
vendor receives the HAL-issued handle and resolves it using its own adapter.
The HAL has no dependency on XPAllocHelper. The diagram below shows the
direct integration where the middleware DRM service calls the SoC itself.
In that case XPAllocHelper and the provider's adapter obtain `pS` for the
exclusive write. The pointer is valid only in the calling process.

```mermaid
sequenceDiagram
    participant D as DRM service
    participant A as XPAllocHelper
    participant L as Local provider adapter
    participant V as SoC DRM
    Note over D,V: Inside the DRM process after receiving C and S
    D->>A: Acquire S for writing
    A->>L: Resolve S locally
    L-->>A: Native pointer pS
    A-->>D: Scoped access to pS
    D->>V: Decrypt source into pS with sample and stream metadata
    V-->>D: Status, valid length and write completion
    D->>A: End secure write access
    A->>L: End local use of pS
    A-->>D: S remains managed
```

`pS` identifies the vendor's secure buffer object. Obtaining it does
not expose the protected bytes to the CPU. The service never casts the
numeric handle to a pointer, serializes `pS` in a reply or calls
`release(S)` to obtain it. The provider may import a platform token or
look up an existing local object. Only the local adapter knows how.

Keep access active until the SoC has stopped using the destination,
including on failure. If the SoC queues work, wait for its completion
signal before ending access. The DRM service then stops using `pS`.
The decoder later obtains its own native representation of the same
backing through `release(S)`. Its pointer value can differ from `pS`.

**Receiving the result from DRM.** DRM finishes its writes before the
pipeline can submit S. For a synchronous decrypt with a preallocated
destination, the caller already knows S. It receives the valid byte count
and regains access to S. For explicit ownership transfers, DRM imports S
and transfers the same allocation back with a fresh ticket. In either
case the result identifies one allocation. No second owner is created by
the reply or by the transform.

**Passing S to the decoder.** The adapter submits the HAL-issued handle.
Ownership transfers only on decoder acceptance. The decoder HAL calls
the vendor's equivalent of `release(S)` when ready
to submit to hardware. The provider retires S and hands the HAL the
native secure buffer **N**, which can be a vendor object or an FD.
The protected bytes remain in place. Once hardware accepts ownership,
it performs the one final free after its last use. Neither the pipeline
nor the service subsequently frees S.

| Event | Who still owns the buffer and what happens next |
|---|---|
| Native pointer acquisition fails | Skip the SoC call. Undo any partial acquisition, end the source loan and resolve the managed destination. Return an error with no usable output. |
| Decrypt fails | End DRM access and resolve ownership of S. Discard partial output through its managed owner. Keep C for a retryable error and prepare a valid destination for the next attempt. |
| Decoder rejects S or its queue is full | The pipeline retains S. Retry the already decrypted frame without calling DRM again, or drop S on flush. |
| Decoder accepts S, then flushes before release | The HAL frees the managed allocation after any outstanding use ends. The pipeline has no remaining reference. |
| `release(S)` is definitively rejected | The HAL still owns S. It can retry release or dispose of S through the allocator. |
| Hardware rejects N after successful release | The HAL owns N. It must retry native submission or free N through the native provider. S is already invalid. |
| Hardware accepts N | Hardware owns N until final use or confirmed cancellation. A flush or timeout alone cannot authorize a second free. |

The secure provider must end the previous process's native access before
granting exclusive access to the next one. If an ownership transition is
uncertain, prevent reuse until the provider confirms the outcome. This
path requires provider support for independent native lifetime, device
synchronization and final disposal. Phase 1 retains its existing SVP path.
