#pragma once

#include "xpalloc_ipc.h"
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>

// Internal contract between the service and trusted helpers on one host.
// Native byte order. Never put pointers, descriptor numbers, provider keys,
// process-local reference counts or protected resources in this mapping.
namespace xpalloc::shared
{

inline constexpr uint32_t tableMagic = 0x58505442; // XPTB
inline constexpr uint32_t tableVersion = 1;

enum class Backing : uint32_t
{
    SharedMemory = 1,
    FileDescriptor = 2
};

// Each bit permits local coordination for the entire operation, including
// its inverse. The service handles any operation with a clear bit.
enum LocalOperation : uint32_t
{
    LocalMap = 1u << 0,      // SHM map and unmap after attachment
    LocalTransfer = 1u << 1, // export, import and cancellation
    LocalBorrow = 1u << 2    // export, import, cancellation and return
};

// One table per pool. The control mapping contains this immutable prefix,
// syncBytes for one process-shared lock and RecoveryRecord, then slotCount
// SharedSlots. The service issues handles and owns allocation and free.
// The separate payload mapping is optional for a forwarding process.
struct alignas(8) TableHeader
{
    uint32_t magic;
    uint32_t version;
    uint32_t slotBytes;
    uint32_t slotCount;
    uint64_t epoch;          // Changes on service restart. Also used by XPTransfer.
    uint64_t poolId;         // Internal identity, independent of vendor pool tokens.
    uint64_t poolGeneration; // Changes on pool replacement.
    uint64_t payloadBytes;   // Size of the SHM region. Zero for per-allocation FDs.
    Backing backing;
    uint32_t localOps;
    uint32_t syncAbi;        // Negotiated platform synchronization format.
    uint32_t syncBytes;      // Includes padding up to the first slot.
};

enum class SlotPhase : uint32_t
{
    Free = 0,
    Held = 1,
    TransferPending = 2,
    LoanPending = 3,
    Borrowed = 4,
    Retiring = 5,
    Reclaiming = 6
};

// Read or change a live slot only under the pool lock. Connection IDs are
// nonzero and unique within the epoch. Zero means no such participant.
struct alignas(8) SharedSlot
{
    XPHandle handle;      // Fresh for each allocation in this epoch.
    uint64_t blockOffset; // Pool-relative bytes for SHM. Zero for an FD.
    uint64_t capacity;    // Backing bound. Does not grant access to padding.

    uint64_t holder;      // Zero in transit or after the last owner unref.
    uint64_t ownerOffset; // Both ranges are allocation-relative. Retain the
    uint64_t ownerLength; // original range until a transfer is claimed.

    uint64_t exporter;    // Preserved even if the sender disconnects.
    uint64_t ticketId;    // Nonzero while pending or borrowed. Phase gives mode.
    uint64_t ticketOffset;
    uint64_t ticketLength;
    uint64_t borrower;    // Nonzero only after a loan is imported.

    uint64_t mappedBy;    // One active pin. Independent of the holder's lifetime.
    uint64_t mapId;       // Increment on each map. Keep the counter on unmap.
    SlotPhase phase;
    uint32_t generation;  // Advance on reuse. Keep it when clearing a free slot.
};

enum class RecoveryState : uint32_t
{
    Clean = 0,
    Prepared = 1
};

// One per pool, inside syncBytes. The platform binding must support this
// atomic across processes. Only the initializer constructs the object.
// Under the mutex, save the index and previous slot before publishing
// Prepared. Order all slot writes after Prepared and before committing Clean.
// On owner death, only Prepared permits restoration. Check slotIndex against
// slotCount first. Zero is a valid index. Ignore the backup while Clean.
struct alignas(8) RecoveryRecord
{
    std::atomic<RecoveryState> state{RecoveryState::Clean};
    uint32_t slotIndex{};
    SharedSlot previous{};
};

static_assert(std::is_standard_layout_v<TableHeader> && std::is_trivially_copyable_v<TableHeader>);
static_assert(std::is_standard_layout_v<SharedSlot> && std::is_trivially_copyable_v<SharedSlot>);
static_assert(sizeof(TableHeader) == 64 && alignof(TableHeader) == 8);
static_assert(offsetof(TableHeader, epoch) == 16 && offsetof(TableHeader, backing) == 48);
static_assert(sizeof(SharedSlot) == 112 && alignof(SharedSlot) == 8);
static_assert(offsetof(SharedSlot, holder) == 24 && offsetof(SharedSlot, ticketId) == 56);
static_assert(offsetof(SharedSlot, mappedBy) == 88 && offsetof(SharedSlot, phase) == 104);
static_assert(std::is_standard_layout_v<RecoveryRecord> && sizeof(RecoveryRecord) == 120);
static_assert(offsetof(RecoveryRecord, slotIndex) == 4 && offsetof(RecoveryRecord, previous) == 8);

// Both counts are 32-bit. Widen before doing arithmetic, even on 32-bit hosts.
constexpr uint64_t tableBytes(uint32_t slotCount, uint32_t syncBytes)
{
    return sizeof(TableHeader) + uint64_t{syncBytes} + uint64_t{slotCount} * sizeof(SharedSlot);
}

// Compare with the layout negotiated at setup, before touching the lock or
// any slot. The adapter must support the expected syncAbi and syncBytes.
inline XPStatus validateTable(const void *base, std::size_t mappedBytes, const TableHeader &expected)
{
    if (!base || mappedBytes < sizeof(TableHeader) ||
        reinterpret_cast<std::uintptr_t>(base) % alignof(TableHeader))
        return XP_INVALID;

    TableHeader h;
    std::memcpy(&h, base, sizeof(h));
    if (h.magic != tableMagic || h.version != tableVersion || h.slotBytes != sizeof(SharedSlot) ||
        h.magic != expected.magic || h.version != expected.version || h.slotBytes != expected.slotBytes ||
        !h.syncAbi || h.syncAbi != expected.syncAbi || h.syncBytes != expected.syncBytes ||
        (h.localOps & ~(LocalMap | LocalTransfer | LocalBorrow)))
        return XP_UNSUPPORTED;
    if (!h.epoch || !h.poolId || !h.poolGeneration || !h.slotCount || h.syncBytes <= sizeof(RecoveryRecord) ||
        h.syncBytes % alignof(SharedSlot) || tableBytes(h.slotCount, h.syncBytes) > mappedBytes)
        return XP_INVALID;
    if (h.epoch != expected.epoch || h.poolId != expected.poolId ||
        h.poolGeneration != expected.poolGeneration)
        return XP_STALE;
    if (h.backing != expected.backing || h.localOps != expected.localOps ||
        h.slotCount != expected.slotCount || h.payloadBytes != expected.payloadBytes)
        return XP_INVALID;
    if (h.backing == Backing::SharedMemory)
        return h.payloadBytes ? XP_OK : XP_INVALID;
    if (h.backing == Backing::FileDescriptor)
        return !h.payloadBytes && !(h.localOps & LocalMap) ? XP_OK : XP_INVALID;
    return XP_UNSUPPORTED;
}

// Identity checks only. The caller still checks the operation, connection,
// range and access rights and commits the transition under the same lock.
constexpr bool matchesTicket(const TableHeader &h, const SharedSlot &s, const XPTransfer &ticket)
{
    const bool transfer = s.phase == SlotPhase::TransferPending;
    const bool loan = s.phase == SlotPhase::LoanPending || s.phase == SlotPhase::Borrowed;
    return ((transfer && ticket.mode == XP_EXPORT_TRANSFER) || (loan && ticket.mode == XP_EXPORT_BORROW)) &&
           ticket.epoch == h.epoch && s.handle && ticket.handle == s.handle && s.ticketId && ticket.id == s.ticketId &&
           ticket.offset == s.ticketOffset && ticket.length == s.ticketLength;
}

// Pure bounds check for an otherwise authorized SHM map. Check both extents
// before computing base + blockOffset + offset. Never add ownerOffset again.
constexpr bool validShmRange(const TableHeader &h, const SharedSlot &s, std::size_t mappedBytes,
                             uint64_t offset, uint64_t length)
{
    if (h.backing != Backing::SharedMemory || !(h.localOps & LocalMap) ||
        h.payloadBytes > mappedBytes || s.blockOffset > h.payloadBytes ||
        s.capacity > h.payloadBytes - s.blockOffset || s.ownerOffset > s.capacity ||
        s.ownerLength > s.capacity - s.ownerOffset || !length)
        return false;

    const auto within = [](uint64_t begin, uint64_t size, uint64_t start, uint64_t count) {
        return start >= begin && start - begin <= size && count <= size - (start - begin);
    };
    if (s.phase == SlotPhase::Borrowed)
        return within(s.ownerOffset, s.ownerLength, s.ticketOffset, s.ticketLength) &&
               within(s.ticketOffset, s.ticketLength, offset, length);
    return s.phase == SlotPhase::Held && within(s.ownerOffset, s.ownerLength, offset, length);
}

// Within a validated pool, match the original pin before clearing mappedBy.
// An owner may have dropped its last reference while this map was live.
constexpr bool matchesMap(const SharedSlot &s, XPHandle handle, uint32_t generation,
                          uint64_t client, uint64_t mapId)
{
    return (s.phase == SlotPhase::Held || s.phase == SlotPhase::Borrowed) &&
           handle && s.handle == handle && generation && s.generation == generation && client && s.mappedBy == client &&
           mapId && s.mapId == mapId;
}

// After clearing a ticket, restore Held and check this predicate before
// unlocking. Mark Retiring once. Only the service may claim and free it,
// after checking that any provider-managed native use has also ended.
constexpr bool canRetire(const SharedSlot &s)
{
    return s.phase == SlotPhase::Held && s.handle && !s.holder && !s.exporter &&
           !s.ticketId && !s.borrower && !s.mappedBy;
}

} // namespace xpalloc::shared
