/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2022 Sky UK
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#ifndef FIREBOLT_RIALTO_WRAPPERS_GLIB_WRAPPER_H_
#define FIREBOLT_RIALTO_WRAPPERS_GLIB_WRAPPER_H_

#include "IGlibWrapper.h"
#include <memory>
#include <mutex>

namespace firebolt::rialto::wrappers
{
/**
 * @brief IGlibWrapper factory class definition.
 */
class GlibWrapperFactory : public IGlibWrapperFactory
{
public:
    /**
     * @brief Weak pointer to the singleton factroy object.
     */
    static std::weak_ptr<IGlibWrapperFactory> m_factory;

    /**
     * @brief Weak pointer to the singleton object.
     */
    static std::weak_ptr<IGlibWrapper> m_gstWrapper;

    /**
     * @brief Mutex protection for creation of the GlibWrapper object.
     */
    static std::mutex m_creationMutex;

    std::shared_ptr<IGlibWrapper> getGlibWrapper() override;
};

/**
 * @brief The definition of the GlibWrapper.
 */
class GlibWrapper : public IGlibWrapper
{
public:
    /**
     * @brief The constructor.
     */
    GlibWrapper() {}

    /**
     * @brief Virtual destructor.
     */
    virtual ~GlibWrapper() {}

    void gObjectSet(gpointer object, const gchar *first_property_name, ...) override;

    void gObjectGet(gpointer object, const gchar *first_property_name, ...) override;

    GParamSpec *gObjectClassFindProperty(GObjectClass *oclass, const gchar *property_name) override;

    GParamSpec **gObjectClassListProperties(GObjectClass *oclass, guint *nProps) override;

    gpointer gTypeClassRef(GType type) override { return g_type_class_ref(type); }

    void gTypeClassUnref(gpointer g_class) override { g_type_class_unref(g_class); }

    GType gTypeFromName(const gchar *name) override { return g_type_from_name(name); }

    GFlagsValue *gFlagsGetValueByNick(GFlagsClass *flags_class, const gchar *nick) override
    {
        return g_flags_get_value_by_nick(flags_class, nick);
    }

    void gObjectUnref(gpointer object) override { g_object_unref(object); }

    gulong gSignalConnect(gpointer instance, const gchar *detailed_signal, GCallback c_handler, gpointer data) override
    {
        return g_signal_connect(instance, detailed_signal, c_handler, data);
    }

    gchar *gStrdupPrintf(const gchar *format, ...) override;

    gboolean gStrHasPrefix(const gchar *str, const gchar *prefix) override;

    void gFree(gpointer mem) const override { g_free(mem); }

    guint *gSignalListIds(GType itype, guint *n_ids) const override { return g_signal_list_ids(itype, n_ids); }

    void gSignalQuery(guint signal_id, GSignalQuery *query) const override { g_signal_query(signal_id, query); }

    GType gTypeParent(GType type) const override { return g_type_parent(type); }

    GType gObjectType(gpointer object) const override { return G_OBJECT_TYPE(object); }

    gpointer gMalloc(gsize n_bytes) const override { return g_malloc(n_bytes); }

    gpointer gMemdup(gconstpointer mem, guint byte_size) const override
    {
#if (GLIB_CHECK_VERSION(2, 67, 3))
        return g_memdup2(mem, byte_size);
#else
        return g_memdup(mem, byte_size);
#endif
    }

    gboolean gOnceInitEnter(gsize *location) const override { return g_once_init_enter(location); }

    void gOnceInitLeave(gsize *location, gsize result) const override { g_once_init_leave(location, result); }

    gchar *gStrrstr(const gchar *haystack, const gchar *needle) const override { return g_strrstr(haystack, needle); }

    void gErrorFree(GError *error) const override { g_error_free(error); }

    const gchar *gTypeName(GType type) const override { return g_type_name(type); }

    int gStrcmp0(const char *str1, const char *str2) const override { return g_strcmp0(str1, str2); }

    gpointer gValueGetObject(const GValue *value) const override { return g_value_get_object(value); }

    void gValueUnset(GValue *value) const override { return g_value_unset(value); }

    GError *gErrorNewLiteral(GQuark domain, gint code, const gchar *message) const override
    {
        return g_error_new_literal(domain, code, message);
    }

    GValue *gValueInit(GValue *value, GType type) const override { return g_value_init(value, type); }

    gboolean gValueHolds(const GValue *value, GType type) const override { return G_VALUE_HOLDS(value, type); }

    guint gValueGetUint(const GValue *value) const override { return g_value_get_uint(value); }

    gint64 gValueGetInt64(const GValue *value) const override { return g_value_get_int64(value); }

    guint64 gValueGetUint64(const GValue *value) const override { return g_value_get_uint64(value); }

    void gThreadPoolStopUnusedThreads() const override { g_thread_pool_stop_unused_threads(); }

    void gThreadPoolSetMaxUnusedThreads(gint maxThreads) const override
    {
        g_thread_pool_set_max_unused_threads(maxThreads);
    }

    void gThreadPoolSetMaxIdleTime(guint interval) const override { g_thread_pool_set_max_idle_time(interval); }

    void gThreadPoolStartSharedThread() const override;

    GMainContext *gMainContextNew() const override { return g_main_context_new(); }

    void gMainContextUnref(GMainContext *context) const override { g_main_context_unref(context); }

    void gMainContextPushThreadDefault(GMainContext *context) const override
    {
        g_main_context_push_thread_default(context);
    }

    void gMainContextPopThreadDefault(GMainContext *context) const override
    {
        g_main_context_pop_thread_default(context);
    }

    GMainLoop *gMainLoopNew(GMainContext *context, gboolean isRunning) const override
    {
        return g_main_loop_new(context, isRunning);
    }

    void gMainLoopRun(GMainLoop *loop) const override { g_main_loop_run(loop); }

    void gMainLoopQuit(GMainLoop *loop) const override { g_main_loop_quit(loop); }

    void gMainLoopUnref(GMainLoop *loop) const override { g_main_loop_unref(loop); }

    void gSourceSetCallback(GSource *source, GSourceFunc func, gpointer data, GDestroyNotify notify) const override
    {
        g_source_set_callback(source, func, data, notify);
    }

    guint gSourceAttach(GSource *source, GMainContext *context) const override
    {
        return g_source_attach(source, context);
    }

    void gSourceUnref(GSource *source) const override { g_source_unref(source); }

    GSource *gIdleSourceNew() const override { return g_idle_source_new(); }
};

}; // namespace firebolt::rialto::wrappers

#endif // FIREBOLT_RIALTO_WRAPPERS_GLIB_WRAPPER_H_
