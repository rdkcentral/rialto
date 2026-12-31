#pragma once

#include "JSEventListener.h"

#include "rialto_refplayer/IRefPlayer.h"
#include "rialto_refplayer/RefPlayerTypes.h"

#include <JavaScriptCore/JavaScript.h>

#include <memory>
#include <mutex>
#include <vector>

// The only two symbols this library exports. RialtoPlayerJSBindings.map enforces that.
#define RIALTO_JSBINDING_EXPORT __attribute__((visibility("default")))

namespace rialto_refplayer
{
namespace jsbinding
{

// Everything one player owns. Shared between the JS object and the instance registry, so
// that UnloadJS can shut a player down without touching the JS object's private data,
// which finalize frees on a GC thread.
struct PlayerCore
{
    std::shared_ptr<IRefPlayer> player;
    std::shared_ptr<JSEventListener> listener;
    Options options;          // JS thread only
    bool initialized{false};  // JS thread only
    std::mutex shutdownMutex;
    bool shutdownDone{false};
};

// Teardown state of one context, shared by the context registry and every player object in it.
// It outlives the registry entry, so finalize on a GC thread can hand callbacks over even while
// UnloadJS is removing the context. Its mutex is never held across a JavaScriptCore call.
struct ContextTeardown
{
    std::mutex mutex;
    // Callbacks detached by finalize that UnloadJS has yet to unprotect.
    std::vector<JSObjectRef> orphanedCallbacks;
    // Set once UnloadJS has claimed the callbacks. It then shuts down the remaining players itself.
    bool unloaded{false};
};

// Private data of a RialtoMediaPlayer object. Created by the constructor and freed by
// finalize. It is never touched by UnloadJS.
struct RialtoPlayerPrivate
{
    JSGlobalContextRef context; // identity only; not retained
    std::shared_ptr<PlayerCore> core;
    std::shared_ptr<ContextTeardown> teardown;
};

} // namespace jsbinding
} // namespace rialto_refplayer

extern "C" {
// JSGlobalContextRef passed as void*. Called from the WebProcess injected-bundle hook.
RIALTO_JSBINDING_EXPORT void RialtoPlayer_LoadJS(void *context);
RIALTO_JSBINDING_EXPORT void RialtoPlayer_UnloadJS(void *context);
}
