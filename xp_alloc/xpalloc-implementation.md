# xp_alloc — Implementation and verification

**Engineering companion · Design revision 22**

> **Review scope.** This directory contains the proposed interfaces. The [standalone harness](README.md#standalone-harness) and external source references belong to the prototype workspace.

## 1. Standalone interfaces

**Milestone 1 is ready for interface review.** A native C producer, a
forwarder and a reader can exercise the same allocator in memory or across
Linux process boundaries. The forwarder can pass a sample on without
mapping it. These tests need no RDK source tree, running platform service,
decoder, GStreamer or DRM session.

The [design](xpalloc-design.md) describes the product path. This companion
defines which code owns each operation and how to test it independently.
The headers are proposals. Review the C interfaces for callers and the C++
interfaces for service and platform implementers separately.

### Where each interface belongs

| Boundary | Contract | Standalone check |
|---|---|---|
| Native producer → allocator | [xpalloc.h](include/xpalloc/xpalloc.h) exposes an opaque client, stream configuration, pool, handle, local references and scoped maps. Offsets are relative to the allocation. | producer.c[^src1] includes only the application header. It allocates and writes the input directly. |
| GStreamer → allocator | [gstxpallocator.h](include/xpalloc/gstxpallocator.h) wraps the same client. Wrap adopts a reference. Extract detaches it. Peek inspects a handle for a loan. | GStreamer examples[^src2] compile separately. Runtime ownership and copy tests belong to milestone 4. |
| Media sender → receiver | [xpalloc_ipc.h](include/xpalloc/xpalloc_ipc.h) defines transfer, borrow, import, cancel and return. Only transport code needs a ticket. | sample.h[^src3] models a prepared sample, backpressure, cancellation and confirmation of a specific delivery. |
| Client → service | [ClientConnection](include/xpalloc/xpalloc_service.h) carries requests and replies. The client[^src4] owns the local reference table and serializes its calls. | Loopback[^src5] calls the service directly. The Linux adapter[^src6] sends the same operations over private sockets. |
| Service host → ownership table | [AllocationService](include/xpalloc/xpalloc_service.h) accepts a connection identity and an operation. The host reports disconnection and serializes access across clients. | Both hosts use the same service[^src7]. Tests inject disconnects and reject old tickets after restart. |
| Service ↔ trusted helper | [xpalloc_shared_table.h](include/xpalloc/xpalloc_shared_table.h) defines the internal per-pool control layout. The service allocates and frees blocks. Helpers coordinate permitted operations in shared slots. | Table checks[^src8] validate the layout and serialized states independently of the service. |
| Service → storage | [Provider and PoolProvider](include/xpalloc/xpalloc_provider.h) declare capabilities, open a pool for a stream, reserve a block and release it once. | A one-block array exposes premature reuse and leaks. A Linux provider uses a separate shared-memory region for each pool. |

### Connecting to an allocator

The host creates an allocator instance with a fresh nonzero epoch and
an ordered list of providers. It assigns each connection a nonzero client
ID that stays unique within the epoch. The client never chooses its identity
in a media message. A new host can supply its own connection through
`createClient`. Native producers and wrappers share the resulting
`XPClient *` within a process for that allocator. The host chooses the
scope. Rialto can dedicate an instance to each pipeline.

Each ticket carries the service's `epoch`. After restart, even if
both handle and ticket ID repeat, the new epoch prevents the old ticket
from matching. Each export gets a new ID within the same epoch.

`XPStreamConfig.kind` selects the active union member. Audio and video
have distinct hints. Subtitle, metadata, data and other kinds ignore the
union. Zero means unknown for numeric hints.

```c
XPStreamConfig audio = {
    .kind = XP_AUDIO, .peak_bitrate_bps = 320000,
    .audio = {.channels = 2, .sample_rate_hz = 48000, .bits_per_sample = 16}
};
XPStreamConfig data = {.kind = XP_DATA};
```

The service selects the first compatible provider that accepts the stream.
`XP_UNSUPPORTED` permits trying the next provider. Capacity errors propagate
to the caller. The prototype requests CPU-readable, writable, transferable
input. A provider can reject borrowing. Secure providers are excluded from
this input path.

**CPU mapping supplies an address for the payload bytes.** In the current
prototype the service pins the block and supplies a service-local `MapGrant`.
The adapter resolves the block to a local array or delivers a pool descriptor
to the caller. The mapping starts at the requested allocation-relative
offset. A failed local attachment must undo the pin or end the connection.
Import, range queries, forwarding, cancellation and release need no payload
access. Provider pointers and local addresses stay inside their process.

Close local pools when allocation stops. Existing handles keep their
storage. Drain local mappings and wrappers before destroying the client.
On peer death the host calls `disconnected` for that connection. An
unclaimed ticket can still reach a live receiver. Allocator teardown reclaims
any remaining unclaimed tickets after connections drain.

### Linux descriptor delivery

The Linux adapter[^src6] resolves a service-local
`MapGrant` only after the ownership check. The provider supplies a borrowed
base FD, backing size, block offset and scope. The adapter sends the FD with
`SCM_RIGHTS` on the map reply. The [public IPC ticket](include/xpalloc/xpalloc_ipc.h)
is identical for both scopes.

| Scope | Service lifetime | Client lifetime |
|---|---|---|
| Pool | One base FD per pool. Each block has an offset in that pool. | Attach on first access, close the received FD after mapping and cache the mapping for the connection. |
| Allocation | One base FD per live block. The provider closes it on final release. | Receive an FD for each map. Track the mapping and FD by map ID. Unmap and close before sending the unmap request. |

Only the allocator connection accepts ancillary descriptors. The
test peers[^src9] reject unexpected descriptors on the
application channel. They run the same transfer, borrow, retry and flush
sequence with both scopes. The writer exits before the last reader maps.
The reader checks that the backing identity and bytes match the writer's.

The independent provider uses one Linux `memfd` per allocation. This
exercises real descriptor delivery and cleanup. DMA-BUF cache synchronization,
device fences and hardware access remain target-specific tests.

### Proposed helper operations

The standalone demo currently exercises CPU mapping. The following native
operations are **design proposals** for XPAllocHelper. They preserve the
AVBuffer helper ABI[^src10] and the
existing `XPTransfer` layout. A provider must supply native FD access
directly. A CPU address alone cannot provide this capability.

- **Temporary FD access.** Reuse the authorization and pinning checks
  for mapping. Skip `mmap` and expose the helper-owned FD, FD-relative
  offset and length to a trusted consumer. Hold the pin until hardware
  completion. End access by closing the local FD and dropping the pin.
  Any loan still requires its own return.
- **Temporary secure write access.** The DRM service asks XPAllocHelper
  to resolve a managed destination using the secure provider's adapter
  in the DRM process. The result is a scoped pointer of the type expected
  by the SoC DRM implementation. Keep the type and pointer inside the
  platform binding. End access after the last write without retiring the
  handle or freeing its backing.
- **Terminal release.** Follow the ownership rule in
  libsecurebuffer Release[^src11].
  The caller takes the native allocation and the old handle is retired.
  IAVBuffer.free[^src12]
  and [PoolProvider::release](include/xpalloc/xpalloc_provider.h#L34)
  normally reclaim storage. A provider needs an explicit detach capability
  to guarantee the backing will remain valid outside the service.

One possible C binding for the FD form of `release()` is

```c
XPStatus xp_release_to_fd(XPClient *client, XPHandle *handle, int *out_fd);
```

Initialize `*out_fd` to -1. On confirmed success the helper sets
`*handle` to zero and returns an owned FD. The caller owes no `xp_unref`.
No CPU mapping is required. On a definitive rejection the handle remains
valid and the caller receives no FD. The helper must reconcile an
ambiguous delivery before retrying or exposing either ownership outcome.

During handoff, reserve the exclusive allocation against reuse and deliver
the descriptor to the helper. Commit the provider detach and retire the
handle before reporting success. If delivery fails before commit, close
any provisional descriptor and restore ownership once rollback is confirmed.
After a successful detach, service teardown must leave the native backing
alone. A raw `dup()` of a temporary FD does not establish this guarantee.

### Exporting bytes across processes

`xp_export_handle` exports all bytes the sender may access.
`xp_export_range(client, handle, 128, 3000, mode, &ticket)` exports only
bytes 128 through 3127 of the original allocation. Importing this ticket
and calling `xp_map` yields 3000 bytes starting at byte 128. The allocation
remains whole. The sender cannot keep a separately owned prefix or suffix.

### What crosses a media boundary

| Event | Responsibility after the event |
|---|---|
| Prepare | Save timestamps and protection metadata. A native producer hands its existing reference to the sample. Successful GStreamer extraction moves the duty to release that reference to the sample without changing the reference count. The wrapper can be destroyed immediately. |
| Queue full | Reserve space for the descriptor before export. On `XP_NO_SPACE` the prepared sample retains its handle and range. Retry it without accessing the producer or copying bytes again. |
| Transfer | Successful export consumes the sole local reference. Send the handle, offset, length, mode, ticket ID and epoch alongside media metadata. Import gives the receiver one reference without mapping. |
| Uncertain delivery | Keep the attempt until a matching acknowledgement or successful cancellation. Only cancellation restores the sender's original reference and range. A stale response alone cannot authorize replay. A retry gets a fresh ticket. |
| Borrow | The forwarder keeps ownership. Its access stops while the reader has a read-only loan. Unmap and return the exact ticket after the final read, including on failure. A retry can borrow the same ciphertext again. A flush drops the owner's reference without invalidating an active read. |
| Complete | The final owner calls `xp_unref`. Reuse waits for the last reference, ticket and mapping. The provider receives one release per successful reservation. |

The Linux peers[^src9] stand in for an application, a
pipeline and a consumer. Their media channel carries a ticket, subsample
sizes and test instrumentation. A retry or completion event stands in for
the consumer response. The test compares backing identity and bytes. It
does not perform decryption or measure product copy counts.

### Run the tests

Run these commands in the separate prototype workspace with
`include/xpalloc/` and `xpalloc-poc/` side by side. The Makefile[^src13] keeps optional dependencies
out of the core build.

```sh
# Shared table contract only, with C++17 and Make
make -C xpalloc-poc check-table

# Includes the table checks and the native C11 producer
make -C xpalloc-poc check-core

# Linux process test with Unix sockets, memfd and timeout
make -C xpalloc-poc check-linux

# Optional syntax checks with pkg-config and GStreamer development headers
make -C xpalloc-poc check-gst
```

`make -C xpalloc-poc check` runs both native suites. `check-all` adds
the GStreamer syntax checks.

| Suite | What a pass establishes |
|---|---|
| Shared table | Header and slot layout, rejection of truncated or incompatible tables, SHM bounds, exact ticket and map matching, and retirement after the last use. |
| Core | Provider selection and errors, stream configuration, short reservations, nested ranges, failed map recovery, single-use transfers, delayed acknowledgements, read-only loans, flush, disconnect and service restart. |
| Linux recovery | Two-process test[^src14] of interrupted updates in either of two slots, preserving the other slot and rejecting an invalid recovery index. |
| Linux demo | Both FD scopes, local FD closure on unmap for independent allocations, direct writes and one compatibility copy, matching backing and bytes, zero FD deliveries to the forwarder, retry, delayed reads, producer death and balanced allocation and release counts before service teardown. |
| GStreamer | The proposed wrapper header compiles as C and C++. The example call sites compile as C. No allocator plugin is linked or run. |

**Prototype limits.** Each allocator has one fixed configuration per
kind and each allocation permits one active mapping. The pooled Linux
provider uses free ranges. It does not implement ring reclamation. Private inherited
sockets and same-build structs simplify the test. A deployment needs
authenticated admission, negotiated serialization, quotas and recovery of
uncertain outcomes. Read-only access is enforced cooperatively by the API
when a process caches a writable shared pool.

### Cost per sample

The service[^src7] checks read-only borrowing during
the map request. The client[^src4] also checks local
references. Neither check adds a service round trip of its own. The
Linux connection[^src6] still exchanges a request and
reply for each map and unmap, even when it reuses a pool mapping.

A temporary counter around the loopback service[^src5]
recorded the following calls for 100 samples of 4096 bytes per case.
The producer wrote each sample once. Each case opened its pool before
counting and released all 100 allocations. These are allocator operation
counts. They exclude application IPC and do not measure Linux IPC time,
DRM execution or memory savings.

| Path | Current prototype | Local maps only | Local maps and handoffs |
|---|---:|---:|---:|
| Forward without mapping, one DRM read | 11 | 7 | 2 |
| Also map the sample once in the parser | 13 | 7 | 2 |
| First attempt returns before reading, then retry | 14 | 10 | 2 |
| Both the failed attempt and retry read the input | 16 | 10 | 2 |

The 11 calls comprise allocation (1), producer map and unmap (2),
transfer export and import (2), borrow export and import (2), reader
map and unmap (2), loan return (1) and final unref (1). The map operations
are logical access requests. A cached pool does not require a new OS
mapping on every request.

**Only the current prototype column is measured.** Both projections
assume attached SHM pools, available ticket IDs, a single allocation
retained across retries and no recovery or setup calls. Local map and unmap remove four calls on
the one-read path. Handling transfer export and import, borrow export and
import, and return in the shared table removes five more. The target for
trusted SHM is one allocation and one reclamation request per sample.
Each extra decrypt attempt still needs media IPC and local table operations.
Measure FD grants, pin releases and secure provider calls separately.

**Measure on the target.** Compare the current copying path, direct XP
allocation and the one-copy compatibility path with the same input,
queue limits and throughput. Separate pool setup from steady playback.
Run small audio samples and larger video samples separately.

- Sum application, allocator, pipeline and DRM CPU time per delivered
  sample. Record end-to-end latency at the median and 95th percentile.
- Count distinct resident backing bytes once across processes. Report
  private memory, reserved pool capacity and peak live payload bytes
  separately to expose unused capacity and retention during retries.
- Count bytes copied, control round trips, descriptor deliveries, OS
  mappings and protection changes. Compare optional access policies one
  at a time while keeping mandatory isolation and lifetime checks intact.
- Measure shared table memory and lock wait time with several active
  pools. Confirm that contention does not erase the CPU savings from
  eliminating service calls.

### Shared allocation record

**The version 1 contract is in [xpalloc_shared_table.h](include/xpalloc/xpalloc_shared_table.h).**
The service and trusted helpers use the C++17 namespace `xpalloc::shared`.
The current prototype[^src15] still keeps its records
in the service. Sharing live records across processes is milestone 2.

The libSecureBuffer lookup[^src16]
uses a shared table[^src17] to find a
cached pointer for a process. Here, each process keeps its own base address.
The table holds byte offsets. A reader may update the control table while
keeping the separate payload mapping read-only.

#### Control mapping

The service initializes one control region per pool before publishing it.
Participants use the same byte order. Fixed-width fields, explicit enum
values and compile-time checks define the layout.

| Region | Start in bytes | Size in bytes | Contents |
|---|---:|---:|---|
| `TableHeader` | 0 | 64 | Immutable format, epoch, internal pool identity and generation, backing kind, payload size, local operation flags and synchronization format. |
| Synchronization | 64 | `syncBytes` | One process-shared lock, one 120-byte `RecoveryRecord` and padding to an 8-byte boundary. |
| `SharedSlot` array | `64 + syncBytes` | `112 × slotCount` | One record per live allocation, including outstanding loans and allocations awaiting reclamation. |

Use `tableBytes(slotCount, syncBytes)` to compute the minimum length in
64 bits. Check that it fits the host address space before mapping. For
example, 256 slots occupy **28 KiB** plus the header and synchronization
area. Count the shared storage once across participants.

The adapter supplies the expected header from the negotiated setup.
It must recognize the lock format and size and meet its alignment
requirements. Call `validateTable(base, mappedBytes, expected)` with
the actual control mapping length before touching the lock or slots.
Reject stale identities, incompatible formats and truncated mappings.
Use the service path only if both endpoints support that fallback.

The service can enable `LocalMap`, `LocalTransfer` and `LocalBorrow`
independently. A clear bit routes that operation through the service.
An FD-backed pool sets `payloadBytes` to zero and cannot enable
`LocalMap`. Its service retains the base FD and publishes any active
access pin under the same lock before permitting local handoffs.
Protected resources have no writable client table in version 1.

#### Inside a slot

Offsets in the first column are byte positions within `SharedSlot`.
All fields are 64 bits except the two 32-bit fields in the final row.

| Byte positions | Fields | Meaning |
|---|---|---|
| 0–23 | `handle`, `blockOffset`, `capacity` | Service-assigned identity and backing limits. The block offset is relative to the SHM pool and zero for independent FDs. |
| 24–47 | `holder`, `ownerOffset`, `ownerLength` | Owner connection and authorized range. Keep the original range during export so cancellation can restore it. |
| 48–79 | `exporter`, `ticketId`, `ticketOffset`, `ticketLength` | Sender and single outstanding ticket. Both owner and ticket offsets are relative to the allocation. |
| 80–103 | `borrower`, `mappedBy`, `mapId` | Loan recipient, connection holding the access pin and identity of the current or last map. |
| 104–111 | `phase`, `generation` | Lifecycle state and slot reuse counter. |

#### Slot lifetime

| Phase | Meaning and permitted next action |
|---|---|
| `Free` | The service can publish a new allocation with a fresh handle and generation. |
| `Held` | The holder can map, export or unref. If the last reference has gone, an existing map can finish. |
| `TransferPending` | The ticket pins the block. Import takes the ticket range. Cancellation restores the original range. |
| `LoanPending` | The lender's access is suspended. Import or cancellation settles the pending request. |
| `Borrowed` | Only the borrower can read the ticket range. A return while mapped fails with `XP_BUSY`. |
| `Retiring` | All interests have drained. Block new access and request reclamation. |
| `Reclaiming` | The service has claimed this release. Only confirmed provider completion allows a return to `Free`. |

The phase determines the ticket mode. A zero connection ID means absent.
`mappedBy` identifies the active pin. Keep `mapId` as a counter after
unmapping. A zero holder during a loan means the lender already dropped
its last reference. The design's *draining* state is represented by the
remaining loan or map together with a zero holder.

Keep `XPHandle` opaque to callers. Find a candidate slot within the
issuing pool and verify the full handle under the lock.
Give a reused slot a fresh handle within the epoch and advance its
generation. Keep the generation when clearing a slot. Check the slot
index against `slotCount` before reading it. Never reuse a live identity
on counter wrap. Replace the pool or epoch before exhausting its IDs.

#### Service and pool lookup

For the first standalone implementation, keep all three local operation
bits clear. The service processes the current requests against shared
slots. Its private index maps a handle to a pool, slot and generation.
Keep provider resources private and store ownership only in the slot.
This keeps the standalone tests independent of the final pool ID layout.

Use **one table per pool**. Only middleware interprets the pool field of
`XPHandle`. The vendor keeps its own handle format. The [transfer ticket](include/xpalloc/xpalloc_ipc.h)
carries the middleware handle and allocator epoch unchanged.

1. Verify the [client](include/xpalloc/xpalloc.h) and allocator epoch.
   Use the internal pool ID to find the pool and its registered backend.
   Key local attachments by allocator instance, epoch, pool ID and pool
   generation. Keep any HAL pool token opaque.
2. For a trusted host pool, check the full handle, generation and ticket
   under the pool lock. Locating a slot grants no access.
3. For a secure allocation, authorize the operation using private records.
   If the wrapper needs a HAL value, resolve the current binding. Keep
   vendor credentials, native handles and protected state outside the
   version 1 shared table.

Test duplicate numeric values in the middleware and HAL namespaces, pool
replacement and independent restarts. A missing binding for a secure
allocation must never cause a lookup or free against the host pool.

**Generator locking.** The x86 example calls
GetUniqueAllocID[^src18] inside
alloc[^src19], guarded by a
service-local recursive mutex[^src20].
It also extracts pool IDs[^src21].
The referenced HandleGenerator and SharedCounter headers[^src22]
are absent from this checkout. Their internal synchronization is unverified.
Keep ID generation service-side. A counter shared by multiple pools
would require synchronization across those pools.

### Local handoffs

Start with the map path, then move the ticket operations onto the same
record. Keep one set of transition rules for the helper and the service.
Each operation checks the authenticated connection and current record
under the pool lock. Prepare local bookkeeping before committing a change.
The media message is sent only after unlocking.

`matchesTicket` compares the full `XPTransfer` with the pool epoch and slot.
The caller checks the actor and phase separately. An exact ticket in
`Borrowed` can be returned but cannot be imported again.

| Operation | Change to the shared record |
|---|---|
| Export | Check holder, range, mode, local reference count and absence of a map or ticket. Save the original extent. Publish a fresh ticket and exporter. Clear the holder for transfer or suspend it for a loan. |
| Import | Match epoch, full handle, ticket ID, mode and range. Only a different authorized connection may claim a pending ticket. Transfer installs the new holder and narrowed extent, then clears the ticket. Borrow records the reader and keeps the ticket until return. |
| Cancel | Only the original exporter can cancel a matching pending ticket. A transfer restores the original holder and extent. A loan cancellation must never recreate a dropped lender reference. |
| Return | Match the borrower and full loan ticket. Reject an active map. Clear borrower, ticket and exporter. Resume a remaining holder or retire the allocation. |

Issue disjoint blocks of ticket IDs to helpers at setup and replenish
them outside the pool lock. A retry takes a fresh ID without a per-frame
request. Never reuse an ID within the epoch. Pool membership and trusted
cooperation are prerequisites for this optimization. The table cannot
authenticate a caller who can alter its contents arbitrarily.

### Local SHM mapping

1. **Locate the pool.** Check the local reference or borrow and look up
   the pool identity for the handle. Cache attachments by allocator instance,
   epoch, pool ID and pool generation. On a miss obtain the descriptor and map
   the pool outside the shared lock. Retain the local attachment through
   the lifetime of the mapping.
2. **Validate and pin.** Under the pool lock, recheck the session, epoch,
   handle and slot generation, pool identity, holder or exact imported
   loan, mode and range. A lender cannot map during a loan. A borrower
   can only read its loan range. Reject a second map with `XP_BUSY`.
   Use `validShmRange` with the actual payload mapping size to check the
   block, owner range, any narrower loan and the requested bytes without
   overflowing the offset arithmetic.
   Record the connection ID in `mappedBy` and increment the slot's `mapId`
   before unlocking. Export, return, disconnect and reclamation take
   this same lock when inspecting or changing the record.
3. **Expose the pointer.** Add the block offset and requested
   allocation-relative offset to the local byte pointer. `xp_map` uses
   the authorized start. `xp_map_range` already supplies the absolute
   allocation offset. Undo the pin if local setup fails.
4. **End access.** On `xp_unmap`, use `matchesMap` to check the handle,
   slot generation, connection and map ID before clearing the pin. Keep the pool
   mapped. Check for retirement under this same lock.

### Retirement and recovery

When the final local owner reference goes away, clear the holder even
if a map or loan remains. On transfer import, cancellation or loan return,
clear the ticket, exporter and borrower and restore `Held` under the lock.
On every operation that removes an interest, including disconnect cleanup,
call `canRetire`. If the slot has **no holder, no ticket and no mapping**,
change it to `Retiring` before unlocking. A pending ticket keeps the
allocation alive after sender exit.
Resolve undelivered tickets during explicit teardown.

The helper that marked the slot retiring requests reclamation after
unlocking. The service checks epoch, pool generation, handle and slot
generation, then claims the retiring slot as reclaiming under the lock.
Only the winner releases the provider block outside the lock. Mark the
slot free once release completes. Duplicate requests cannot claim a
reclaiming or reused slot. On client death, scan for retiring slots in
case the client died before sending its request. A live client retries a
lost request with the same identity at the coordinator. The coordinator
must reconcile an uncertain vendor free before retrying it. A bare
`IAVBuffer.free(handle)` carries no generation or request ID. Keep this
managed reclamation separate from the terminal native `release()` operation.

#### One process-shared mutex per pool

On Linux, the service initializes one `pthread_mutex_t` inside the pool's
shared synchronization area before publishing it. Set the mutex attributes
to `PTHREAD_PROCESS_SHARED` and `PTHREAD_MUTEX_ROBUST`. All participants
map that same storage writable and use the initialized object in place.
No process creates a private copy. Reject incompatible lock layouts and
check every initialization result. Keep the lock type and layout behind
`syncAbi`. The payload can remain unattached or mapped read-only.

#### Atomic slot updates

Under the pool lock, update one slot at a time. The shared table header
defines one `RecoveryRecord` per pool in the synchronization area.

| Offset in record | Field | Bytes | Purpose |
|---|---|---:|---|
| 0 | `state` | 4 | Atomic marker. `Clean` means the backup is inactive. `Prepared` means a write may be incomplete. |
| 4 | `slotIndex` | 4 | Zero-based position in this pool's slot array. Zero is a valid index. |
| 8 | `previous` | 112 | Complete slot image saved before the update. |

Only the initializing service constructs this object. The platform
binding must support the atomic marker across processes and preserve
the following order even if a writer exits before unlocking.

1. Validate the transition and save the slot index and previous contents.
2. Publish `Prepared` after the backup is complete and before
   changing any byte of the live slot.
3. Write the updated slot. Publishing `Clean` after all writes are
   visible commits the update. Unlock before reporting success.

If locking returns `EOWNERDEAD`, the caller owns the mutex. With `Clean`,
ignore the backup and keep the current slot. With `Prepared`, require
`slotIndex < slotCount` before accessing the slot. Validate the backup
for the interrupted transition, restore only that slot and then publish
`Clean`. A second recovery must be safe if the recovering thread also
dies. Validate consistency before calling
`pthread_mutex_consistent()`. Stop using the pool if recovery is ambiguous
or the mutex is unrecoverable.

Lock owner death can mean one thread exited. Only the service handles
client cleanup after confirming session loss. Recovery of a slot does
not establish message delivery, undo a provider call or prove completion
of a device operation. A service restart invalidates the old epoch.

**Linux recovery check.** The standalone fixture[^src14]
interrupts a transfer at six points for slots 0 and 1. The parent restores
uncommitted changes, preserves committed changes and checks the adjacent
slot. Two additional cases inject an invalid index and require the mutex
to become unrecoverable. These tests exercise the shared record in isolation.
The development VM used a 40-byte mutex and a 120-byte recovery record.
The mutex size depends on the platform.

**Earlier design check.** A separate, temporary single-threaded model
checked both orders of import versus cancellation and three positions for
flush relative to unmap and return. Across 720 orderings of flush, unmap,
return, borrower exit, a reclamation request and a cleanup scan, each
case ended with one release after processing any remaining notification.
This checks serialized transitions only. The integrated service still
needs the following tests with live client connections.

**Recovery tests.** Race map against export and unmap against return.
Delay a first attachment across reuse of the slot. Replay a stale unmap.
Drop the final reference during a map and check for exactly one release.
Kill a test process with an active map, while it holds the lock and after
it marks a slot retiring. Race a delayed reclaim request with disconnect
cleanup. After restart, reject old sessions and discard cached attachments
once local users drain.

**Acceptance check.** After attachment, trace zero allocator calls for
ordinary SHM map, unmap and ticket operations with IDs already available.
Measure setup and ID refills separately. Count one allocation and one
reclamation for the original sample across any number of decrypt retries.
Verify that the forwarder receives no payload FD unless it reads the
sample. Run the same ownership and retry cases with the existing service
path for comparison. Keep per-allocation FD delivery and protected native
access under their providers' control.

## 2. Milestones and product integration

Milestones 1–4 must remain buildable and testable outside the product
repositories. AVBuffer runs in middleware. The native connection
supports legacy platforms and provides an independent Linux test path.

| Milestone | Deliverable and completion check |
|---|---|
| 0 · Native proof of concept | Demonstrate cross-process backing identity, deferred mapping and cleanup. |
| 1 · Interfaces | Review the six headers against the standalone suites above. Keep application code independent of tickets, transports, table layout and providers. |
| 2 · Standalone service and providers | Test local SHM maps, ticket operations and retirement against the service path. Exercise bounded pools, ordered ring reclamation, stream changes, provider retirement, concurrent clients and recovery from lost replies. Hold an early frame across ring wrap and prove the writer cannot overwrite it. |
| 3 · AVBuffer adapter | Exercise the platform adapter against a local substitute for AVBuffer and its helper. Check pool requirements, lazy access, helper failures and peer death. Run the same ownership cases through both connections. Validate real Binder and vendor behavior separately. |
| 4 · Standalone bindings and media peers | Run a native application and the real GstXPAllocator with synthetic peers. Exercise wrap, detach, peek, single-copy fallback and retry. Simulate clear replies, opaque tokens and failure without a CDM. |
| 5 · Application and Rialto | Integrate Firebolt and GStreamer producers, submission, transport, import, wrapping and flush. |
| 6 · OCDM and DRM | Integrate handle requests, result blocks, retry and output ownership with the actual adapter and session. |
| 7 · End-to-end verification | Trace payload writes, backing identity, capacity, latency and cleanup on a target platform. |
| 8 · Phase 2 | Exercise the secure destination from allocation through DRM, decoder acceptance, native release and final hardware free. Validate exclusive migration and device completion on the target. |

### Before product integration

A new transport must pass the same transfer, cancellation, loan, crash and
restart scenarios. A new provider must demonstrate its actual reuse rules
and reject unsupported access. Keep test-only media types outside the
allocator API. A simulated session should accept a borrowed ticket and
unchanged crypto metadata, return the loan, then signal completion with
the attempt identity, status and an independently sized result. Exercise
late delivery, malformed results and retry after a failed attempt before
connecting real product peers.

The remaining sections describe **future integration work**. The standalone
build has no dependency on the source files linked below.

### RialtoClient and RialtoServer

At the GStreamer sink[^src23],
retain the prepared segment on backpressure. Capture metadata before
extraction so the original sample can be released immediately. Keep
export and retry of the prepared segment in the client submission path.

Extend [MediaSegment](../media/public/include/IMediaPipeline.h#L448)
to adopt a handle with offset and length alongside the legacy pointer
option. Keep the existing [submission and batch contract](../media/public/include/IMediaPipeline.h#L1298).
Define copy, move and destruction semantics explicitly. A shallow copy of the
segment must never create a second owner of a consumed reference. Check
64-bit ranges before conversion to the existing 32-bit media length.

[MediaPipeline::addSegment](../media/client/main/source/MediaPipeline.cpp#L424)
currently rejects a missing data pointer. Add validation for the alternative
handle representation and reserve descriptor capacity in the
[frame writer](../media/common/source/MediaFrameWriterV2.cpp#L112)
before export. Replace the [payload write](../media/common/source/MediaFrameWriterV2.cpp#L130)
with negotiated fields. Save the segment and ticket with the request until
delivery is resolved. If cancellation restores a reference, retry the same
segment with a fresh ticket or release it. Replace the server's
[AppSrc allocation and fill](../media/server/gstplayer/source/GstGenericPlayer.cpp#L1434)
with an import and wrap.

### OpenCDMi and DRM

The current DataExchange client[^src24]
writes the encrypted block, then reads the reply into the same address
using the input length. The DRM worker[^src25]
can already receive either the input pointer or a separately allocated
result. It copies a distinct result to the exchange and calls
`ReleaseClearContent`. The caller sees in-place behavior either way.

**Request.** Detect XP-backed memory before the adapter's
read-write map[^src26].
Keep the wrapper attached. Skip the SVP staging copy[^src27]
and the DataExchange ciphertext write. Negotiate handle mode and dispatch it
independently of `BytesWritten()`. Pass the handle, offset, length, mode,
ticket ID, allocator epoch and existing crypto and stream fields. Preserve the requested
output policy and any preallocated destination in per-attempt metadata.
The input length stays valid when the request payload is empty.

**DRM session.** Import the source ticket, then call `DecryptWithHandle`.
When a secure destination is preallocated, carry its handle to the
DRM-side adapter. Resolve it there before the direct SoC call, as
described below. A pointer-based CDM must accept read-only input and a separate output for
this path. A CDM that requires a writable input must use an explicitly
accounted compatibility path. A successful result cannot alias the loan.
Finish all reads and return the loan even on failure. If the session owns
the result storage, release it exactly once after the exchange has copied
or otherwise taken responsibility for the result. Releasing the serialized
bytes must preserve the secure allocation until ownership is resolved.

**Reply.** Use the existing DataExchange payload area for the returned
block. Correlate status and `decryptedContentSize` with the attempt, reset
the reply length before each request and send zero result bytes on error.
Read the status first. On success bound the encoded size by the exchange
capacity, then validate the negotiated header layout and output mode.
Decode the actual reply length independently of the encrypted sample size.
Never read a reply into a borrowed input mapping.

The SVP header API[^src28] defines
`InPlace`, `Handle` and `PreAllocatedHandle`, plus a `Fake` type for
platform-specific handling. The header layout[^src29]
includes a GUID, type, version, data size and variable token storage.
Use the negotiated provider's header and token sizes. Keep the exchange
format independent of compiler padding and process-local pointer values.
If the token is already in the header, count it once. Preserve the
platform's meaning of `DataSize` and confirm whether a separate logical
output length is required when input and output sizes differ.

**Transform.** After the borrow has ended, validate success and the current
stream generation before updating the GstBuffer. For clear output, check
the length and destination capacity before applying the bytes. For SVP,
pass the validated result block and retained subsample metadata to the
adapter transform[^src30].
The common transform[^src31] delegates to
the platform. Confirm token import and ownership on the target. Check the
transform result and follow the preallocated block cleanup[^src32]
contract so successful adoption, failure, cancellation and flush each
release unclaimed resources exactly once.

The [decryptor](../media/server/gstplayer/source/GstDecryptor.cpp#L309)
currently drops output-restricted frames. Add retry handling for HDCP
reauthentication and license expiry. Confirm that the CDM supports separate
SVP metadata and leaves ciphertext intact on failure. The AIDL
DecryptArgs[^src33]
has a source handle but no source offset. Reject unsupported slices or
negotiate an approved extension.

### Platform integration

**Target architecture.** Middleware AVBuffer owns non-secure pools. The
middleware wrapper keeps the `xp_alloc` API independent of the secure
deployment. The vendor provides a shared library or a separate service.
Both are Phase 2 integration options. The current standalone provider list
implements neither secure path.

**Compatibility with today's HAL.** The published AVBuffer specification[^src34]
covers both heaps. Its system context[^src35]
requires a common namespace for application and vendor frame handles.
The target design needs an agreed migration path for clients that
call the published API directly. In particular, route returned decoder
frames through the wrapper or retain their original vendor disposal path.
The name `AVBufferHal` describes a proposed endpoint.

Keep managed allocation and disposal paired at the selected backend.
The current IAVBuffer.alloc[^src36]
and IAVBuffer.free[^src12]
can run through different client sessions[^src37].
The host ring provider retains control of pool accounting.

The vendor mapping helper[^src10]
returns the allocation base. Apply the allocation-relative range offset
once. Only a helper with direct knowledge of the pool layout computes
the block address from a pool base. The AVBuffer mapping guidance[^src38]
describes caching this attachment. Keep the vendor pool token[^src39]
opaque. A native FD grant or shared table attachment needs a cooperating
implementation beyond the published mapping calls.

Use the published IAVBuffer[^src40]
pool preconditions. Video requires a valid decoder ID. Audio permits
`UNDEFINED` for non-vendor-decoder use. An x86 experiment with an undefined
video ID would be a local deviation. The x86 helper[^src41]
illustrates mapping and size queries. Its heap and pool layout do not
determine the provider model.

The shared-memory prototype enforces read access cooperatively, with a
read-write pool mapping cached in the process. For a native deployment,
use a private socket and `SCM_RIGHTS` for descriptor delivery. Bind clients
to pipeline sessions and observe disconnects or Binder death. Verify
vendor support for access revocation and sender-independent backing lifetime.

#### Client-side service selection

**Option 1. HAL shared library.** The vendor registers a secure
[provider](include/xpalloc/xpalloc_provider.h) inside the middleware AVBuffer
process. The client uses one allocation endpoint. The provider must supply
a HAL-issued handle that the DRM and decoder HALs can resolve. Keep native
pointers process-local. Define a versioned library interface,
validate privileges and reject unsupported secure operations. Keep the
library loaded until its last pool, native access and allocation have drained.

**Option 2. Separate AVBufferHal service.** The middleware wrapper holds
a proxy for each endpoint. AVBuffer handles host storage. `AVBufferHal`
handles secure storage. Resolve both endpoints explicitly and reconcile the
existing registration rule[^src42]
with the platform. The wrapper sends each operation directly to the selected
endpoint. The following are routing rules for the proposed integration.

| Request | How the wrapper routes it |
|---|---|
| Heap metrics or pool creation | Select the endpoint by memory requirements. Retain the endpoint, connection generation and opaque pool token with the middleware pool. |
| Allocation, pool metrics, space notification or pool destruction | Use the recorded pool binding. For a new secure block, associate the returned HAL handle with a fresh middleware handle before exposing it. |
| Trim, validate, acquire or free | Validate the middleware record and caller. Resolve the service and backend handle. Pass the HAL handle only to the vendor endpoint. |
| Import or forward | Preserve the middleware handle and ticket. A forwarding process needs no native object. Make the binding available to a later authorized consumer. |

#### Cross-process handle translation

A process-local map alone cannot resolve a handle created in another process.
One candidate is a private registry managed by middleware AVBuffer, with
a binding supplied during authorized import or fetched on first use.
The choice of registry and delivery mechanism is open. Keep one source of
truth for the allocation lifetime even if multiple wrappers cache the route.

| Example field | Value | Purpose |
|---|---|---|
| Middleware identity | Allocator epoch 12, XP handle 9001 | Identify the allocation throughout middleware IPC. |
| Destination | `AVBufferHal`, connection generation 4 | Select the secure endpoint and reject stale entries after a restart. |
| Backend identity | HAL handle 37 | Refer to the same secure object in vendor operations. |

A DRM adapter receiving 9001 checks its grant and resolves 37 before
a call that expects a vendor handle. Preserve 9001 on the return path.
Do not replace it with 37 in the media segment. A translated handle alone
does not authorize a write or give the caller a native pointer.

- **Creation.** If publishing the binding fails after HAL allocation,
  clean up the unexposed allocation exactly once. Reconcile a lost reply
  before retrying or freeing.
- **Handoff.** Test a second process importing the ticket with an empty
  cache after the allocating process exits. Verify the HAL allocation
  survives the producer session. Validate authorization and pin the record
  before calling out. Never hold the pool mutex across a service call.
- **Reclamation.** Permit one final disposal after outstanding use ends.
  On confirmed decoder acceptance, retire the pipeline claim and leave
  disposal to the decoder. Rejection preserves the binding for retry.
  Ordinary `PoolProvider::release(Block)` reclaims memory. Native detach
  requires its own contract.
- **Restart.** Invalidate stale bindings and cached routes when either
  relevant service generation changes. Test reuse of HAL value 37 after a
  restart. Reject the old request without trying another service.

Use a fake library and a fake `AVBufferHal` independently. Count calls to
each service for binding publication, first lookup, cached use, import
and disposal. A cached route permits one direct AIDL call for a backend
operation. It does not establish the total IPC cost of an allocation.

#### Buffer arguments at the HAL boundary

The middleware adapter translates each authorized buffer independently.
Use the same two alternatives with either secure provider. The following
is an illustrative contract for the target interfaces.

| Operation | Source or decoder input | Decrypt destination |
|---|---|---|
| Decrypt to host memory | Payload FD, offset, input size | Writable payload FD, offset, capacity |
| Decrypt to secure memory | Payload FD, offset, input size | HAL-issued secure handle |
| Decode clear input | Payload FD, offset, valid size | N/A |
| Decode secure input | HAL-issued secure handle | N/A |

Preserve crypto parameters, frame metadata and any required valid length
separately. The vendor needs neither an XP client nor a shared control table.
Never pass a process-local pointer, an `XPHandle` or an `XPTransfer` to a HAL.
Test this with a vendor fixture that accepts its own FD and a fake HAL
handle. Use different numeric values for the XP and HAL identities.

#### Host input at the vendor boundary

For the host `(FD, offset, size)` form, transfer the payload descriptor
using the IPC transport's FD support. Sending the sender's integer value
alone cannot transfer an FD. Keep the ownership table out of the exported
storage. Verify the sample is within the authorized allocation before
adding its relative offset to the block's FD-relative start. Check for
overflow. The HAL validates `offset <= capacity` and
`size <= capacity - offset` with nonnegative byte counts. A range describes
the requested access. It cannot isolate other bytes in the same backing.

Exercise a block at 4096, sample offset 128 and length 3000. The HAL
must read exactly 3000 bytes at FD offset 4224 without a middleware
lookup. Test invalid ranges, duplicate offset application, and premature
reuse. Compare direct FD delivery with optional registration once per
pool. A registered ID can stand in for the FD only on a connection that
already has that backing. Invalidate registrations on disconnect.

For synchronous decrypt, end the loan when the input is no longer in use.
For asynchronous decoder borrowing, require per-submission completion before
ring reuse. The queue-space callback[^src43]
cannot identify a completed input. An extension must also reconcile borrowing
with ownership on acceptance[^src44].
The current decoder signature[^src45]
takes a `long` buffer handle. Agree on a compatible extension or import
adapter for FD ranges before integration.

### Secure destination and decoder ownership

Phase 2 needs two distinct decisions from the decoder. The public HAL
accepts responsibility for a managed input. The native hardware interface
then accepts responsibility for the detached secure resource. The second
handoff is a proposed provider contract. The checked-in AIDL specifies
only the first.

**Decrypt.** DecryptArgs[^src46]
currently carries `sourceBufferHandle` and `destinationBufferHandle`
as two `long` values. It needs a compatible extension or import adapter
to represent an FD range. Never pack an FD number into either field.
ICryptoPlugin.decrypt[^src47]
is synchronous, returns the decrypted byte count and leaves source cleanup
with the caller. Validate the count against the destination capacity.
The caller already knows the middleware destination. For secure output
the wrapper supplies the HAL-issued handle in both deployments. The DRM
HAL resolves the native object in its own process at the SoC entry point.
The middleware identity remains unchanged on the return path.

#### Native secure pointer at the SoC call

The current OpenCDMi call site[^src25]
uses a payload pointer and result parameters. The proposed handle-aware
path needs a platform binding that accepts a preallocated native secure
destination. The x86 helper's CPU mapping[^src48]
does not establish that capability.

This C++ sketch shows the direct call inside a middleware DRM service
when it binds the SoC library itself. A separate DRM HAL would instead
resolve the HAL-issued handle with its own vendor code. The names
illustrate the contract. The target binding supplies the actual SoC types,
function signature and completion mechanism. The outer attempt manages the
source loan and the destination handoff on every exit.

```cpp
auto write = helper.acquireSecureWrite(destinationHandle);
if (!write)
    return failAttempt(write.status());

// Valid only in this DRM process while write is active.
SocSecureBuffer* nativeDst = write.nativePointer();
const auto capacity = write.capacity();
auto result = socDrm.decrypt(source, nativeDst, capacity,
                             sampleInfo, streamProperties);

// End access even when decrypt fails. Wait for the final device write.
auto status = write.finish(result.completion);
if (status != XP_OK)
    return quarantineAttempt(status);
if (!result.ok())
    return failAttempt(result.status);
if (result.bytesWritten > capacity)
    return failAttempt(XP_INVALID);
return completeAttempt(result.bytesWritten);
```

The helper checks provider capability, destination bounds and exclusive
write authority before exposing a pointer. Keep the allocation pinned and
block transfer, reuse and terminal release during native access. A failed
import must unwind any partial local state. If the provider cannot confirm
that writes have stopped, keep the resource unavailable until reconciled.
Never report partial bytes as successful output. The source retains its
own read-only lifetime and may need a separate mapping for a pointer-based
SoC input.

#### Returning the managed destination

For a transport that passes ownership explicitly, send a read loan for
the source and a separate `XP_EXPORT_TRANSFER` for the destination.
After DRM finishes writing, transfer the destination back with a fresh
ticket. Only the source loan ends through `xp_return_handle`. Correlate
both with the decrypt attempt. On failure, settle the destination even
when the reply contains zero result bytes. A preallocated SVP header
describes the result and must never create another owning reference.

**Decoder admission.** decodeBufferWithMetadata[^src44]
transfers ownership on `true`. On `false` or an exception the caller retains
the input. On queue full, wait for onDecodeBufferAvailable[^src49]
and resubmit the same handle and metadata. Keep the handle managed through
admission. An implementation that stages a transfer must undo it on a
confirmed rejection. A lost transport reply requires reconciliation.

**Native submission.** Only the accepting decoder calls `release()`.
On success it owns the native resource until the device takes it. The
provider must retire the handle without returning the storage to a free
list. Hardware then frees the native resource after consumption. Verify
the SoC ownership contract. If the device only borrows the input, the
decoder HAL must perform final disposal after confirmed device completion.
Choose one cleanup path per submission.

**Flush and teardown.** The decoder flush contract[^src50]
requires cleanup of accepted, undecoded inputs. Route cleanup to the
current managed or native owner. Track decoded output handles separately.
Check the empty pool precondition[^src51]
and confirm that detachment updates accounting without recycling storage
that hardware still uses.

**Standalone test first.** Use a fake secure provider with no CPU mapping,
a DRM writer and a decoder that can reject a submission, delay completion
or flush. Record the backing identity, current owner and final free count.
Exercise the following cases before connecting a vendor decoder.

## 3. Integration acceptance tests

| Test | Evidence required |
|---|---|
| Firebolt native and direct GStreamer producers | Build the native client without GStreamer. For each producer, trace the same backing and range through both IPC hops and count zero payload copies after writing. |
| Ordinary GstBuffer | Count exactly one copy per input byte, including multi-block input and a `NO_SPACE` retry. |
| Extract and release | Destroy GstMemory immediately after extraction. Confirm the handle still maps and that exactly one reference remains. Abandon the segment and verify exactly one release. Check that failed extraction leaves the wrapper usable. |
| Submission and IPC retry | Force `NO_SPACE`, then a failed send before import. Cancel, resubmit the same segment with a fresh ticket and verify the original backing, range and metadata. Require no GstMemory access. |
| Partial or ambiguous delivery | Race import against cancellation. Reconcile each ticket in a partial batch and ensure a lost reply cannot produce a duplicate frame. |
| Provider selection | Register multiple providers. Reject unsupported capabilities. Hold a ring entry across wraparound and verify later releases cannot overwrite it. Check independent FD cleanup and secure isolation on capable platforms. |
| AVBuffer allocation and free | Allocate through one session. Forward without mapping, then flush while a third session holds a loan. Verify one service allocation, no payload FD in the forwarder and exactly one service free after return. Check that the service reports space only when the provider can reuse it. |
| Temporary native FD access | Exercise an FD-only consumer with zero CPU maps. Delay its completion. Verify that transfer, terminal release and loan return cannot race the active use. End access and verify the handle remains managed. |
| Terminal release | Release an independent allocation, reject the retired handle, stop the service and read the original bytes through the returned FD. Close it without contacting the service. Reject a pool slice and a borrowed handle. Inject failed delivery and a lost acknowledgement. |
| Native pointer resolution | Give a fake SoC decryptor a process-local secure object from the provider. Require its exact pointer at the call site, no pointer in IPC, no CPU map of the destination and no terminal release by DRM. Let the decoder resolve a different local object for the same backing. |
| Secure write failure and completion | Reject native import and verify zero SoC calls. Then inject a failed decrypt with delayed device completion. Check that access ends once after completion, no result is published and the allocation cannot be reused early. |
| Secure destination and backpressure | Verify one protected allocation from DRM write to hardware consumption. Reject the first decoder submission and accept the second. Require one decrypt, one terminal release, zero CPU maps of the secure allocation and one hardware free. |
| Secure handoff failures | Inject decrypt failure, flush before and after admission, failed detach, native rejection and late completion. Require exactly one final disposal by the current owner, no premature reuse and no managed free after detach. |
| Clear result | Return a header plus bytes. Verify the borrowed input stays unchanged throughout the call, then apply the result only after return. Count output copies separately. |
| SVP result | Return a token much smaller than the represented sample. Verify no protected payload enters DataExchange, the transform imports it once, and both fresh and preallocated destinations have a single owner. |
| Invalid or late result | Reject truncated headers, unsupported types, oversized lengths, stale attempts and clear output for protected requests. Flush between return and transform. Verify no leaked token or stale output. |
| Slice and decrypt retry | Use a nonzero offset and mixed clear/encrypted subsamples. Force failure after a partial result. Verify zero reply bytes, no transform and identical input and metadata on a new ticket. |
| Lazy access and flush | Observe zero payload mappings in a forwarding-only Rialto process. Flush before access and during DRM access. Verify one final release and no early reuse. |
| Disconnect and restart | Kill a sender and a borrower separately. Reject duplicate and old-session tickets. Drain pending work without leaking or double freeing. |

Instrument actual payload writes in the sink, frame writer, AppSrc,
parser, adapter, DataExchange and CDM integration before claiming an
end-to-end result.

## 4. Decisions for team review

1. **Rialto API and compatibility.** Finalize how native clients obtain the
   pipeline context, how `MediaSegment` adopts the handle and range without breaking
   existing clients, and how both IPC peers negotiate descriptor support.
2. **Lifecycle and platform support.** Define middleware startup, authentication
   and lost-reply recovery. Compare the shared-library provider with direct
   routing to `AVBufferHal`. For the latter, decide where to publish and
   resolve bindings, how to invalidate cached routes and how to handle
   vendor-originated frame buffers. Validate independent HAL tests, decoder
   takeover and native migration for both options.
3. **Provider registration and capacity.** Review capability matching and define pool retirement. Measure outstanding compressed bytes by stream profile and
   set default limits, quotas and pool replacement policy.
4. **DRM integration.** Confirm output metadata delivery to the session,
   the negotiated header and token layout, result release rules, read-only
   input support, representable AIDL ranges and completion semantics for each
   target CDM.

Original design proposal[^src52]

[^src1]: `xpalloc-poc/producer.c`
[^src2]: `xpalloc-poc/gst_examples.c`
[^src3]: `xpalloc-poc/sample.h`
[^src4]: `xpalloc-poc/client.cpp`
[^src5]: `xpalloc-poc/contracts.cpp`
[^src6]: `xpalloc-poc/socket.cpp`
[^src7]: `xpalloc-poc/server.cpp`
[^src8]: `xpalloc-poc/table_contracts.cpp`
[^src9]: `xpalloc-poc/demo.cpp`
[^src10]: `rdk-halif-aidl/avbuffer/current/avbufferhelper.h#L61`
[^src11]: `libsecurebuffer/src/allocator_unified.cpp#L293`
[^src12]: `rdk-halif-aidl/avbuffer/current/com/rdk/hal/avbuffer/IAVBuffer.aidl#L289`
[^src13]: `xpalloc-poc/Makefile`
[^src14]: `xpalloc-poc/recovery_contracts.cpp`
[^src15]: `xpalloc-poc/server.cpp#L17`
[^src16]: `libsecurebuffer/src/allocator_unified.cpp#L308`
[^src17]: `libsecurebuffer/common/shared_table.h#L16`
[^src18]: `avbuffer/avbuffer/RDKAVBuffer.cpp#L751`
[^src19]: `avbuffer/avbuffer/RDKAVBuffer.cpp#L705`
[^src20]: `avbuffer/avbuffer/RDKAVBuffer.cpp#L40`
[^src21]: `avbuffer/avbuffer/RDKAVBuffer.cpp#L117`
[^src22]: `avbuffer/avbuffer/RDKAVBuffer.h#L73`
[^src23]: `rialto-gstreamer/source/GStreamerMSEMediaPlayerClient.cpp#L1279`
[^src24]: `entservices-opencdmi/client/open_cdm_impl.h#L681`
[^src25]: `entservices-opencdmi/plugin/FrameworkRPC.cpp#L446`
[^src26]: `entservices-opencdmi/client/adapter/rdk/open_cdm_adapter.cpp#L332`
[^src27]: `entservices-opencdmi/client/adapter/rdk/open_cdm_adapter.cpp#L567`
[^src28]: `gst-svp-ext-common/gst_svp_header.h#L30`
[^src29]: `gst-svp-ext-common/gst_svp_header.cpp#L30`
[^src30]: `entservices-opencdmi/client/adapter/rdk/open_cdm_adapter.cpp#L612`
[^src31]: `gst-svp-ext-common/gst_svp_meta.cpp#L178`
[^src32]: `gst-svp-ext-common/gst_svp_header.cpp#L253`
[^src33]: `rdk-halif-aidl/drm/current/com/rdk/hal/drm/DecryptArgs.aidl`
[^src34]: `rdk-halif-aidl/avbuffer/current/docs/av_buffer.md#L3`
[^src35]: `rdk-halif-aidl/avbuffer/current/docs/av_buffer.md#L81`
[^src36]: `rdk-halif-aidl/avbuffer/current/com/rdk/hal/avbuffer/IAVBuffer.aidl#L230`
[^src37]: `rdk-halif-aidl/avbuffer/current/docs/av_buffer.md#L172`
[^src38]: `rdk-halif-aidl/avbuffer/current/docs/av_buffer.md#L328`
[^src39]: `rdk-halif-aidl/avbuffer/current/docs/av_buffer.md#L135`
[^src40]: `rdk-halif-aidl/avbuffer/current/com/rdk/hal/avbuffer/IAVBuffer.aidl`
[^src41]: `avbuffer/avbufferhelper/AVBufferHelper.h`
[^src42]: `rdk-halif-aidl/avbuffer/current/docs/av_buffer.md#L63`
[^src43]: `rdk-halif-aidl/videodecoder/current/com/rdk/hal/videodecoder/IVideoDecoderControllerListener.aidl#L114`
[^src44]: `rdk-halif-aidl/videodecoder/current/com/rdk/hal/videodecoder/IVideoDecoderController.aidl#L104`
[^src45]: `rdk-halif-aidl/videodecoder/current/com/rdk/hal/videodecoder/IVideoDecoderController.aidl#L149`
[^src46]: `rdk-halif-aidl/drm/current/com/rdk/hal/drm/DecryptArgs.aidl#L80`
[^src47]: `rdk-halif-aidl/drm/current/com/rdk/hal/drm/ICryptoPlugin.aidl#L41`
[^src48]: `avbuffer/avbufferhelper/AVBufferHelper.h#L67`
[^src49]: `rdk-halif-aidl/videodecoder/current/com/rdk/hal/videodecoder/IVideoDecoderController.aidl#L131`
[^src50]: `rdk-halif-aidl/videodecoder/current/com/rdk/hal/videodecoder/IVideoDecoderController.aidl#L154`
[^src51]: `rdk-halif-aidl/avbuffer/current/com/rdk/hal/avbuffer/IAVBuffer.aidl#L152`
[^src52]: `xpalloc-design-v1.md`
