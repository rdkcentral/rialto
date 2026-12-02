// WPE WebProcess extension that exposes RialtoMediaPlayer to the page.
//
// It is a loader only. The class itself lives in libRialtoPlayerJSBindings.so, which this
// extension dlopens on the first page and drives through RialtoPlayer_LoadJS/UnloadJS.
//
// Like the EntOS UsbStorageExtension, an app opts in by shipping this module in its widget and
// naming it in rdk.config: {"key": "browserExtensions", "value": "libRialtoPlayerWebExtension.so"}.
// The browser launcher then loads it into that app's WebProcess only.

#include <wpe/webkit-web-extension.h>

#include <JavaScriptCore/JavaScript.h>
#include <glib.h>
#include <gmodule.h>

#include <dlfcn.h>

#include <map>

#ifndef RIALTO_JSBINDING_LIB
#define RIALTO_JSBINDING_LIB "libRialtoPlayerJSBindings.so"
#endif

// Private but exported by libWPEWebKit. Thunder's own WebKitBrowser extension relies on it too,
// as the public GLib API has no accessor for the C API context.
extern "C" JSGlobalContextRef jscContextGetJSContext(JSCContext *context);

namespace
{

using BindingFn = void (*)(void *);

struct Bindings
{
    bool attempted{false};
    BindingFn load{nullptr};
    BindingFn unload{nullptr};
};

Bindings g_bindings;

// One entry per page that has been seen. The context is null while no binding is loaded.
std::map<WebKitWebPage *, JSGlobalContextRef> g_pages;

// The library stays mapped for the life of the process. A player finalized on a GC thread
// after unload still runs code from it, so it is never dlclose()d.
bool resolveBindings()
{
    if (g_bindings.attempted)
    {
        return g_bindings.load && g_bindings.unload;
    }
    g_bindings.attempted = true;

    const char *override = g_getenv("RIALTO_REFPLAYER_JSBINDING_LIB");
    const char *path = (override && *override) ? override : RIALTO_JSBINDING_LIB;
    void *handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!handle)
    {
        g_warning("cannot load %s: %s", path, dlerror());
        return false;
    }
    g_bindings.load = reinterpret_cast<BindingFn>(dlsym(handle, "RialtoPlayer_LoadJS"));
    g_bindings.unload = reinterpret_cast<BindingFn>(dlsym(handle, "RialtoPlayer_UnloadJS"));
    if (!g_bindings.load || !g_bindings.unload)
    {
        g_warning("%s does not export RialtoPlayer_LoadJS/UnloadJS", path);
        g_bindings.load = nullptr;
        g_bindings.unload = nullptr;
    }
    return g_bindings.load && g_bindings.unload;
}

// Stops every player of the page's current context and drops our reference to it.
void unloadPage(WebKitWebPage *page)
{
    auto it = g_pages.find(page);
    if (it == g_pages.end() || !it->second)
    {
        return;
    }
    JSGlobalContextRef context = it->second;
    it->second = nullptr;
    g_bindings.unload(context);
    JSGlobalContextRelease(context);
}

void onPageDestroyed(gpointer /*data*/, GObject *page)
{
    unloadPage(reinterpret_cast<WebKitWebPage *>(page));
    g_pages.erase(reinterpret_cast<WebKitWebPage *>(page));
}

void onWindowObjectCleared(WebKitScriptWorld *world, WebKitWebPage *page, WebKitFrame *frame, gpointer /*userData*/)
{
    if (!webkit_frame_is_main_frame(frame) || !resolveBindings())
    {
        return;
    }

    // A navigation clears the window object. The previous context ends here.
    if (g_pages.find(page) == g_pages.end())
    {
        g_pages[page] = nullptr;
        g_object_weak_ref(G_OBJECT(page), onPageDestroyed, nullptr);
    }
    unloadPage(page);

    JSCContext *jsContext = webkit_frame_get_js_context_for_script_world(frame, world);
    if (!jsContext)
    {
        g_warning("no JS context for the main frame");
        return;
    }
    JSGlobalContextRef context = jscContextGetJSContext(jsContext);
    g_object_unref(jsContext);
    if (!context)
    {
        g_warning("no JSGlobalContextRef for the main frame");
        return;
    }

    // The retain keeps the global object valid until UnloadJS has run on it.
    g_pages[page] = JSGlobalContextRetain(context);
    g_bindings.load(context);
}

} // namespace

extern "C" G_MODULE_EXPORT void webkit_web_extension_initialize(WebKitWebExtension * /*extension*/)
{
    g_info("initialising rialto reference player extension");
    g_signal_connect(webkit_script_world_get_default(), "window-object-cleared", G_CALLBACK(onWindowObjectCleared), nullptr);
}
