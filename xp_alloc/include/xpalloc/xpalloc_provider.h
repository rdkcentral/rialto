#pragma once

#include "xpalloc.h"
#include <cstdint>
#include <memory>

namespace xpalloc
{

// Backend contracts. Only service and platform adapters see these types.
enum class MemoryKind
{
    SharedMemory,
    DmaBuf,
    Secure
};

enum class Reuse
{
    Ordered,
    Independent
};

struct Capabilities
{
    MemoryKind memory;
    Reuse reuse;
    bool cpuRead;
    bool cpuWrite;
    bool transfer;
    bool borrow; // Can suspend and then restore the lender's access.
};

// A pool assigns its own allocation key. Offsets and native objects remain
// provider-private. A grant is valid only while the service holds a map pin.
struct Block
{
    uint64_t key;
    uint64_t reserved; // Must cover the requested bytes, including any alignment padding.
};

class PoolProvider
{
public:
    virtual ~PoolProvider() = default;
    virtual XPStatus reserve(uint64_t bytes, Block &block) = 0;
    // Exactly once per successful reserve, including teardown. A ring may
    // defer physical reuse until all earlier blocks have drained.
    virtual void release(Block block) = 0;
};

class Provider
{
public:
    virtual ~Provider() = default;
    virtual Capabilities capabilities() const = 0;
    // XP_UNSUPPORTED declines this stream. Other failures stop selection.
    virtual XPStatus open(const XPStreamConfig &stream, std::unique_ptr<PoolProvider> &pool) = 0;
};

} // namespace xpalloc
