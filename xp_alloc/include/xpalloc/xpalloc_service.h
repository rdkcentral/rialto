#pragma once

#include "xpalloc_ipc.h"
#include "xpalloc_provider.h"
#include <vector>

namespace xpalloc
{

// The host assigns a nonzero connection ID, unique within this instance.
using ClientId = uint64_t;

// The standalone service supports one pool for each declared kind.
constexpr unsigned streamKindCount = static_cast<unsigned>(XP_OTHER) + 1;
constexpr bool validStreamKind(XPMediaKind kind)
{
    return static_cast<unsigned>(kind) < streamKindCount;
}

enum class Operation : uint32_t
{
    OpenPool,
    Allocate,
    DropReference,
    Export,
    Import,
    Cancel,
    Return,
    Map,
    Unmap
};

struct BufferView
{
    XPHandle handle;
    uint64_t offset;
    uint64_t length;
};

// Semantic commands. Only the local, same-build Linux fixture sends these
// as raw structs. The transport binds the client to its service instance.
struct Request
{
    Operation op;
    BufferView view{};
    uint64_t ticket{};
    uint64_t epoch{};
    XPExportMode mode{XP_EXPORT_TRANSFER};
    XPMapMode access{XP_READ};
    XPStreamConfig stream{}; // OpenPool and Allocate
};

struct Reply
{
    XPStatus status{XP_OK};
    BufferView view{};
    uint64_t ticket{};
    uint64_t epoch{};
};

// Service-local result of Map only. The provider's adapter resolves a block
// to a resource (e.g. a pool fd or vendor token). Never send this pointer.
struct MapGrant
{
    const PoolProvider *pool{};
    Block block{};
    XPMediaKind kind{};
};

class AllocationService
{
public:
    virtual ~AllocationService() = default;
    // The host serializes calls. Perform descriptor delivery outside execute.
    virtual Reply execute(ClientId client, const Request &request, MapGrant &grant) = 0;
    virtual void disconnected(ClientId client) = 0;
};

// Registration order is preference order. Supply a fresh nonzero epoch for
// each allocator instance, including restarts. All its clients share it.
// Stop accepting requests and drain connections before service destruction.
using Providers = std::vector<std::unique_ptr<Provider>>;
std::unique_ptr<AllocationService> createService(uint64_t epoch, Providers providers);

// Platform integration supplies a connected session. Its destruction signals
// disconnect. Only Map produces an address, already adjusted to the requested
// range. On local realization failure undo the pin or disconnect the session.
class ClientConnection
{
public:
    virtual ~ClientConnection() = default;
    virtual Reply call(const Request &request, void *&address) = 0;
};

// The deployment adapter owns the client and passes a borrowed XPClient* to
// producers. Destroy it after local pools, wrappers and mappings have drained.
XPClient *createClient(std::unique_ptr<ClientConnection> connection);
void destroyClient(XPClient *client);

} // namespace xpalloc
