/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2023 Sky UK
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

#ifndef FIREBOLT_RIALTO_SERVER_CT_GSTREAMER_STUB_H_
#define FIREBOLT_RIALTO_SERVER_CT_GSTREAMER_STUB_H_

#include "GlibWrapperMock.h"
#include "GstWrapperMock.h"
#include <condition_variable>
#include <gmock/gmock.h>
#include <gst/gst.h>
#include <map>
#include <memory>
#include <mutex>
#include <optional>

namespace firebolt::rialto::server::ct
{
class GstreamerStub
{
public:
    GstreamerStub(const std::shared_ptr<testing::StrictMock<wrappers::GlibWrapperMock>> &glibWrapperMock,
                  const std::shared_ptr<testing::StrictMock<wrappers::GstWrapperMock>> &gstWrapperMock,
                  GstElement *pipeline, GstBus *bus, GstElement *rialtoSource);
    ~GstreamerStub() = default;

    void setupPipeline();
    void setupMessages(bool repeatedCallsToGstPipelineGetBus);
    void setupRialtoSource();
    void setupAppSrcCallbacks(GstAppSrc *appSrc);
    void setupElement(GstElement *element);
    void sendStateChanged(GstState oldState, GstState newState, GstState pendingState, bool handleParseCall = false);
    void sendEos();
    void sendQos(GstElement *src);
    void sendMetric(GstElement *src, guint metricType, guint observationKind, gint64 ptsNs,
                    std::optional<guint64> count = std::nullopt, std::optional<guint64> durationNs = std::nullopt);
    void sendWarning(GstElement *src, GError *error, const gchar *debug);
    void sendApplication(GstElement *src, GstStructure *structure);

private:
    // Runs on GstDispatcherThread's worker thread (as the mocked gMainLoopRun action), dispatching any
    // message sent via send*() to the captured bus-watch callback, exactly as a real GMainLoop would.
    void runFakeMainLoop();

private:
    std::shared_ptr<testing::StrictMock<wrappers::GlibWrapperMock>> m_glibWrapperMock;
    std::shared_ptr<testing::StrictMock<wrappers::GstWrapperMock>> m_gstWrapperMock;
    GstElement *m_pipeline;
    GstBus *m_bus;
    GstElement *m_rialtoSource;
    GstMessage *m_message;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    GSourceFunc m_busWatchFunc{nullptr};
    gpointer m_busWatchUserData{nullptr};
    GSourceFunc m_quitFunc{nullptr};
    gpointer m_quitUserData{nullptr};
    bool m_mainLoopShouldQuit{false};
    // Distinct non-null fake identities per stub instance (addresses only compared, never dereferenced).
    // DualVideoPlaybackTest creates two stubs sharing the same wrapper mocks, so these must not collide.
    char m_mainContextIdentity{};
    char m_mainLoopIdentity{};
    char m_busSourceIdentity{};
    char m_quitSourceIdentity{};
    GMainContext *m_fakeMainContext;
    GMainLoop *m_fakeMainLoop;
    GSource *m_fakeBusSource;
    GSource *m_fakeQuitSource;
    gpointer m_setupSourceUserData{nullptr};
    GCallback m_setupSourceFunc{};
    gpointer m_setupElementUserData{nullptr};
    GCallback m_setupElementFunc{};
    gpointer m_deepElementAddedUserData{nullptr};
    GCallback m_deepElementAddedFunc{};
    gpointer m_deepElementRemovedUserData{nullptr};
    GCallback m_deepElementRemovedFunc{};
    gulong m_setupSourceSignalId{0};
    gulong m_setupElementSignalId{1};
    gulong m_deepElementAddedSignalId{2};
    gulong m_deepElementRemovedSignalId{3};
    std::map<GstAppSrc *, GstAppSrcCallbacks> m_appSrcCallbacks;
    std::map<GstAppSrc *, gpointer> m_appSrcCallbacksUserDatas;
};
} // namespace firebolt::rialto::server::ct

#endif // FIREBOLT_RIALTO_SERVER_CT_GSTREAMER_STUB_H_
