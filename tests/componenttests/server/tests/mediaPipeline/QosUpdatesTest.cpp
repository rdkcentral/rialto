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

#include <optional>

#include "ActionTraits.h"
#include "ConfigureAction.h"
#include "Constants.h"
#include "ExpectMessage.h"
#include "MediaPipelineTest.h"
#include "MessageBuilders.h"

using testing::_;
using testing::DoAll;
using testing::Invoke;
using testing::Return;
using testing::SetArgPointee;
using testing::SetArgumentPointee;
using testing::StrEq;

namespace
{
constexpr unsigned kFramesToPush{1};
constexpr guint kVideoDecodeErrorMetric{3};
constexpr guint kMetricPhaseOccurrence{1};
constexpr gint64 kMetricPtsNs{1234567890};
constexpr guint64 kEpisodeCount{4};
constexpr guint64 kEpisodeDurationNs{1000};
const std::string kAudioSourceName{"Audio"};
const std::string kVideoSourceName{"Video"};
const std::string kElementTypeName{"GenericSink"};
} // namespace

namespace firebolt::rialto::server::ct
{
class QosUpdatesTest : public MediaPipelineTest
{
public:
    QosUpdatesTest()
    {
        GstElementFactory *elementFactory = gst_element_factory_find("fakesrc");
        m_videoSink = gst_element_factory_create(elementFactory, nullptr);
        gst_object_unref(elementFactory);
    }

    ~QosUpdatesTest() override { gst_object_unref(m_videoSink); }

    void willQos(const std::string &sourceName)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstMessageParseQos(_, _, _, _, _, _));
        EXPECT_CALL(*m_gstWrapperMock, gstMessageParseQosStats(_, _, _, _))
            .WillOnce(DoAll(SetArgPointee<1>(GST_FORMAT_BUFFERS), SetArgPointee<2>(kQosInfo.processed),
                            SetArgPointee<3>(kQosInfo.dropped)));
        EXPECT_CALL(*m_gstWrapperMock, gstElementClassGetMetadata(_, _)).WillOnce(Return(sourceName.c_str()));
    }

    void qos(int sourceId)
    {
        ExpectMessage<QosEvent> expectedQos{m_clientStub};

        m_gstreamerStub.sendQos(&m_src);

        auto receivedQos = expectedQos.getMessage();
        ASSERT_TRUE(receivedQos);
        EXPECT_EQ(receivedQos->session_id(), m_sessionId);
        EXPECT_EQ(receivedQos->source_id(), sourceId);
        EXPECT_EQ(receivedQos->qos_info().processed(), kQosInfo.processed);
        EXPECT_EQ(receivedQos->qos_info().dropped(), kQosInfo.dropped);
    }

    void subscribeToAllMetrics()
    {
        firebolt::rialto::SetMediaMetricsRequest request;
        request.set_session_id(m_sessionId);
        for (int type = firebolt::rialto::MediaPipelineMetricEvent::VIDEO_FRAME_DROP;
             type <= firebolt::rialto::MediaPipelineMetricEvent::BUFFER_UNDERFLOW; ++type)
        {
            request.add_types(static_cast<firebolt::rialto::MediaPipelineMetricEvent::MetricType>(type));
        }
        ConfigureAction<SetMetricSubscription>(m_clientStub).send(request).expectSuccess();
    }

    void sendVideoDecodeErrorMetric()
    {
        m_gstreamerStub.sendMetric(m_videoSink, kVideoDecodeErrorMetric, kMetricPhaseOccurrence, kMetricPtsNs);
    }

    void expectVideoSinkMetricsLookups()
    {
        EXPECT_CALL(*m_glibWrapperMock, gObjectGetStub(_, StrEq("video-sink"), _))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([&](gpointer, const gchar *, void *element)
                                   { *reinterpret_cast<GstElement **>(element) = m_videoSink; }));
        EXPECT_CALL(*m_glibWrapperMock, gTypeName(G_OBJECT_TYPE(m_videoSink)))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Return(kElementTypeName.c_str()));
        EXPECT_CALL(*m_glibWrapperMock, gObjectClassFindProperty(_, StrEq("metrics-session-id")))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Return(nullptr));
        EXPECT_CALL(*m_glibWrapperMock, gObjectClassFindProperty(_, StrEq("metrics-source-id")))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Return(nullptr));
        EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(m_videoSink)).Times(testing::AtLeast(0));

        // RialtoMetrics parses metric messages through the wrappers; forward them to the real GStreamer/GLib calls.
        EXPECT_CALL(*m_gstWrapperMock, gstMessageGetStructure(_))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](GstMessage *message) { return gst_message_get_structure(message); }));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureHasName(_, _))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GstStructure *structure, const gchar *name)
                                   { return gst_structure_has_name(structure, name); }));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureGetName(_))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GstStructure *structure) { return gst_structure_get_name(structure); }));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureHasField(_, _))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GstStructure *structure, const gchar *field)
                                   { return gst_structure_has_field(structure, field); }));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureGetValue(_, _))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GstStructure *structure, const gchar *field)
                                   { return gst_structure_get_value(structure, field); }));
        EXPECT_CALL(*m_gstWrapperMock, gstIsElement(_))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](GstObject *object) { return GST_IS_ELEMENT(object); }));
        EXPECT_CALL(*m_glibWrapperMock, gValueHolds(_, _))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GValue *value, GType type) { return G_VALUE_HOLDS(value, type); }));
        EXPECT_CALL(*m_glibWrapperMock, gValueGetUint(_))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GValue *value) { return g_value_get_uint(value); }));
        EXPECT_CALL(*m_glibWrapperMock, gValueGetInt64(_))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GValue *value) { return g_value_get_int64(value); }));
        EXPECT_CALL(*m_glibWrapperMock, gValueGetUint64(_))
            .Times(testing::AtLeast(0))
            .WillRepeatedly(Invoke([](const GValue *value) { return g_value_get_uint64(value); }));
    }

    void willGetStats()
    {
        EXPECT_CALL(*m_glibWrapperMock, gObjectGetStub(&m_pipeline, StrEq("video-sink"), _))
            .WillOnce(Invoke(
                [&](gpointer object, const gchar *first_property_name, void *element)
                {
                    GstElement **elementPtr = reinterpret_cast<GstElement **>(element);
                    *elementPtr = m_videoSink;
                }));
        EXPECT_CALL(*m_glibWrapperMock, gTypeName(G_OBJECT_TYPE(m_videoSink))).WillOnce(Return(kElementTypeName.c_str()));

        EXPECT_CALL(*m_glibWrapperMock, gObjectGetStub(_, StrEq("stats"), _))
            .WillOnce(Invoke(
                [&](gpointer object, const gchar *first_property_name, void *element)
                {
                    GstStructure **elementPtr = reinterpret_cast<GstStructure **>(element);
                    *elementPtr = &m_testStructure;
                }));

        EXPECT_CALL(*m_gstWrapperMock, gstStructureGetUint64(&m_testStructure, StrEq("rendered"), _))
            .WillOnce(DoAll(SetArgumentPointee<2>(kRenderedFrames), Return(true)));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureGetUint64(&m_testStructure, StrEq("dropped"), _))
            .WillOnce(DoAll(SetArgumentPointee<2>(kDroppedFrames), Return(true)));
        EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(m_videoSink)).Times(1);
        EXPECT_CALL(*m_gstWrapperMock, gstStructureFree(&m_testStructure)).Times(1);
    }

    void getStats()
    {
        auto req{createGetStatsRequest(m_sessionId, m_videoSourceId)};
        ConfigureAction<GetStats>(m_clientStub)
            .send(req)
            .expectSuccess()
            .matchResponse(
                [&](const auto &resp)
                {
                    EXPECT_EQ(resp.rendered_frames(), kRenderedFrames);
                    EXPECT_EQ(resp.dropped_frames(), kDroppedFrames);
                });
    }

    void willFailToGetStats()
    {
        EXPECT_CALL(*m_glibWrapperMock, gObjectGetStub(&m_pipeline, StrEq("video-sink"), _))
            .WillOnce(Invoke(
                [&](gpointer object, const gchar *first_property_name, void *element)
                {
                    GstElement **elementPtr = reinterpret_cast<GstElement **>(element);
                    *elementPtr = m_videoSink;
                }));
        EXPECT_CALL(*m_glibWrapperMock, gTypeName(G_OBJECT_TYPE(m_videoSink))).WillOnce(Return(kElementTypeName.c_str()));

        EXPECT_CALL(*m_glibWrapperMock, gObjectGetStub(_, StrEq("stats"), _))
            .WillOnce(Invoke(
                [&](gpointer object, const gchar *first_property_name, void *element)
                {
                    GstStructure **elementPtr = reinterpret_cast<GstStructure **>(element);
                    *elementPtr = &m_testStructure;
                }));

        // Emulate a situation that the stats structure doesn't contain the number
        // of rendered frames...
        EXPECT_CALL(*m_gstWrapperMock, gstStructureGetUint64(&m_testStructure, StrEq("rendered"), _)).WillOnce(Return(false));
        EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(m_videoSink)).Times(1);
        EXPECT_CALL(*m_gstWrapperMock, gstStructureFree(&m_testStructure)).Times(1);
    }

    void getStatsFailure()
    {
        auto req{createGetStatsRequest(m_sessionId, m_videoSourceId)};
        ConfigureAction<GetStats>(m_clientStub).send(req).expectFailure();
    }

protected:
    GstElement *m_videoSink{nullptr};
    GstElement m_src{};
    GstStructure m_testStructure;
};

/*
 * Component Test: Qos Updates Test
 * Test Objective:
 *  Test the notifyQos API. After receiving GST_MESSAGE_QOS, RialtoServer should send notifyQos to RialtoClient
 *
 * Sequence Diagrams:
 *  Create, Destroy - https://wiki.rdkcentral.com/pages/viewpage.action?pageId=226375556
 *  Quality of Service
 *  - https://wiki.rdkcentral.com/display/ASP/Rialto+MSE+Misc+Sequence+Diagrams
 *  Stats
 *  - https://wiki.rdkcentral.com/display/ASP/Rialto+MSE+Misc+Sequence+Diagrams#RialtoMSEMiscSequenceDiagrams-Stats
 *
 * Test Setup:
 *  Language: C++
 *  Testing Framework: Google Test
 *  Components: MediaPipeline
 *
 * Test Initialize:
 *  Set Rialto Server to Active
 *  Connect Rialto Client Stub
 *  Map Shared Memory
 *
 * Test Steps:
 *  Step 1: Create a new media session
 *   Send CreateSessionRequest to Rialto Server
 *   Expect that successful CreateSessionResponse is received
 *   Save returned session id
 *
 *  Step 2: Load content
 *   Send LoadRequest to Rialto Server
 *   Expect that successful LoadResponse is received
 *   Expect that GstPlayer instance is created.
 *   Expect that client is notified that the NetworkState has changed to BUFFERING.
 *
 *  Step 3: Attach all sources
 *   Attach the audio source.
 *   Expect that audio source is attached.
 *   Attach the video source.
 *   Expect that video source is attached.
 *   Expect that rialto source is setup
 *   Expect that all sources are attached.
 *   Expect that the Playback state has changed to IDLE.
 *
 *  Step 4: Pause
 *   Pause the content.
 *   Expect that gstreamer pipeline is paused.
 *
 *  Step 5: Write 1 audio frame
 *   Gstreamer Stub notifies, that it needs audio data
 *   Expect that server notifies the client that it needs 3 frames of audio data.
 *   Write 1 frame of audio data to the shared buffer.
 *   Send HaveData message
 *   Expect that server notifies the client that it needs 3 frames of audio data.
 *
 *  Step 6: Write 1 video frame
 *   Gstreamer Stub notifies, that it needs video data
 *   Expect that server notifies the client that it needs 3 frames of video data.
 *   Write 1 frame of video data to the shared buffer.
 *   Send HaveData message
 *   Expect that server notifies the client that it needs 3 frames of video data.
 *
 *  Step 7: Notify buffered and Paused
 *   Expect that server notifies the client that the Network state has changed to BUFFERED.
 *   Gstreamer Stub notifies, that pipeline state is in PAUSED state
 *   Expect that server notifies the client that the Network state has changed to PAUSED.
 *
 *  Step 8: Play
 *   Play the content.
 *   Expect that gstreamer pipeline is in playing state
 *   Expect that server notifies the client that the Playback state has changed to PLAYING.
 *
 *  Step 9: Audio QoS
 *   GST_MESSAGE_QOS should be received from audio source
 *   Rialto Server should send NotifyQos to Rialto Client
 *
 *  Step 10: Video QoS
 *   GST_MESSAGE_QOS should be received from video source
 *   Rialto Server should send NotifyQos to Rialto Client
 *
 *  Step 11: Get Stats
 *   Rialto should send GetStats request and wait for response
 *   GetStatsResponse should contain the number of rendered and dropped frames
 *
 *  Step 12: End of audio stream
 *   Send audio haveData with one frame and EOS status
 *   Expect that Gstreamer is notified about end of stream
 *
 *  Step 13: End of video stream
 *   Send video haveData with one frame and EOS status
 *   Expect that Gstreamer is notified about end of stream
 *
 *  Step 14: Notify end of stream
 *   Simulate, that gst_message_eos is received by Rialto Server
 *   Expect that server notifies the client that the Network state has changed to END_OF_STREAM.
 *
 *  Step 15: Remove sources
 *   Remove the audio source.
 *   Expect that audio source is removed.
 *   Remove the video source.
 *   Expect that video source is removed.
 *
 *  Step 16: Stop
 *   Stop the playback.
 *   Expect that stop propagated to the gstreamer pipeline.
 *   Expect that server notifies the client that the Playback state has changed to STOPPED.
 *
 *  Step 17: Destroy media session
 *   Send DestroySessionRequest.
 *   Expect that the session is destroyed on the server.
 *
 * Test Teardown:
 *  Memory region created for the shared buffer is unmapped.
 *  Server is terminated.
 *
 * Expected Results:
 *  Qos information from GStreamer is forwarded to Rialto Client
 *
 * Code:
 */
TEST_F(QosUpdatesTest, QosUpdates)
{
    expectVideoSinkMetricsLookups();

    // Step 1: Create a new media session
    createSession();

    // Step 2: Load content
    gstPlayerWillBeCreated();
    load();

    // Step 3: Attach all sources
    audioSourceWillBeAttached();
    attachAudioSource();
    videoSourceWillBeAttached();
    attachVideoSource();
    sourceWillBeSetup();
    setupSource();
    willSetupAndAddSource(&m_audioAppSrc);
    willSetupAndAddSource(&m_videoAppSrc);
    willFinishSetupAndAddSource();
    indicateAllSourcesAttached({&m_audioAppSrc, &m_videoAppSrc});

    // Step 4: Pause
    willPause();
    pause();

    // Step 5: Write 1 audio frame
    // Step 6: Write 1 video frame
    // Step 7: Notify buffered and Paused
    {
        ExpectMessage<firebolt::rialto::NetworkStateChangeEvent> expectedNetworkStateChange{m_clientStub};

        pushAudioData(kFramesToPush);
        pushVideoData(kFramesToPush);

        auto receivedNetworkStateChange{expectedNetworkStateChange.getMessage()};
        ASSERT_TRUE(receivedNetworkStateChange);
        EXPECT_EQ(receivedNetworkStateChange->session_id(), m_sessionId);
        EXPECT_EQ(receivedNetworkStateChange->state(), ::firebolt::rialto::NetworkStateChangeEvent_NetworkState_BUFFERED);
    }
    willNotifyPaused();
    notifyPaused();

    // Step 8: Play
    willPlay();
    play();

    // Step 9: Audio QoS
    willQos(kAudioSourceName);
    qos(m_audioSourceId);

    // Step 10: Video QoS
    willQos(kVideoSourceName);
    qos(m_videoSourceId);

    // Step 11: Get Stats
    willGetStats();
    getStats();

    // Playback metric message should be parsed and forwarded to the client.
    subscribeToAllMetrics();
    ExpectMessage<firebolt::rialto::MediaPipelineMetricEvent> expectedMetricEvent{m_clientStub};
    sendVideoDecodeErrorMetric();

    // The source element is not registered with the ElementToSourceMapper in this test, so the source id defaults to 0.
    const auto receivedMetricEvent{expectedMetricEvent.getMessage()};
    ASSERT_TRUE(receivedMetricEvent);
    EXPECT_EQ(receivedMetricEvent->session_id(), m_sessionId);
    EXPECT_EQ(receivedMetricEvent->source_id(), 0u);
    EXPECT_EQ(receivedMetricEvent->type(), firebolt::rialto::MediaPipelineMetricEvent::VIDEO_DECODE_ERROR);
    EXPECT_EQ(receivedMetricEvent->pts_ns(), kMetricPtsNs);
    EXPECT_EQ(receivedMetricEvent->phase(), firebolt::rialto::MediaPipelineMetricEvent::OCCURRENCE);

    // Step 12: End of audio stream
    // Step 13: End of video stream
    willEos(&m_audioAppSrc);
    eosAudio(kFramesToPush);
    willEos(&m_videoAppSrc);
    eosVideo(kFramesToPush);

    // Step 14: Notify end of stream
    gstNotifyEos();

    // Step 15: Remove sources
    removeSource(m_audioSourceId);
    removeSource(m_videoSourceId);

    // Step 16: Stop
    willStop();
    stop();

    // Step 16: Destroy media session
    gstPlayerWillBeDestructed();
    destroySession();
}

/*
 * Component Test: Test Failures
 * Test Objective:
 *  Test a failure to get stats from Rialto Server
 *
 * Sequence Diagrams:
 *  Create, Destroy - https://wiki.rdkcentral.com/pages/viewpage.action?pageId=226375556
 *  Stats
 *  - https://wiki.rdkcentral.com/display/ASP/Rialto+MSE+Misc+Sequence+Diagrams#RialtoMSEMiscSequenceDiagrams-Stats
 *
 * Test Setup:
 *  Language: C++
 *  Testing Framework: Google Test
 *  Components: MediaPipeline
 *
 * Test Initialize:
 *  Set Rialto Server to Active
 *  Connect Rialto Client Stub
 *  Map Shared Memory
 *
 * Test Steps:
 *  Step 1: Create a new media session
 *   Send CreateSessionRequest to Rialto Server
 *   Expect that successful CreateSessionResponse is received
 *   Save returned session id
 *
 *  Step 2: Load content
 *   Send LoadRequest to Rialto Server
 *   Expect that successful LoadResponse is received
 *   Expect that GstPlayer instance is created.
 *   Expect that client is notified that the NetworkState has changed to BUFFERING.
 *
 *  Step 3: Attach all sources
 *   Attach the audio source.
 *   Expect that audio source is attached.
 *   Attach the video source.
 *   Expect that video source is attached.
 *   Expect that rialto source is setup
 *   Expect that all sources are attached.
 *   Expect that the Playback state has changed to IDLE.
 *
 *  Step 4: Pause
 *   Pause the content.
 *   Expect that gstreamer pipeline is paused.
 *
 *  Step 5: Write 1 audio frame
 *   Gstreamer Stub notifies, that it needs audio data
 *   Expect that server notifies the client that it needs 3 frames of audio data.
 *   Write 1 frame of audio data to the shared buffer.
 *   Send HaveData message
 *   Expect that server notifies the client that it needs 3 frames of audio data.
 *
 *  Step 6: Write 1 video frame
 *   Gstreamer Stub notifies, that it needs video data
 *   Expect that server notifies the client that it needs 3 frames of video data.
 *   Write 1 frame of video data to the shared buffer.
 *   Send HaveData message
 *   Expect that server notifies the client that it needs 3 frames of video data.
 *
 *  Step 7: Notify buffered and Paused
 *   Expect that server notifies the client that the Network state has changed to BUFFERED.
 *   Gstreamer Stub notifies, that pipeline state is in PAUSED state
 *   Expect that server notifies the client that the Network state has changed to PAUSED.
 *
 *  Step 8: Play
 *   Play the content.
 *   Expect that gstreamer pipeline is in playing state
 *   Expect that server notifies the client that the Playback state has changed to PLAYING.
 *
 *  Step 9: Fail to get Stats
 *   Rialto client sends GetStats request and waits for response
 *   GetStatsResponse is false because the server couldn't obtain the
 *   relevant information from gstreamer
 *
 *  Step 10: End of audio stream
 *   Send audio haveData with one frame and EOS status
 *   Expect that Gstreamer is notified about end of stream
 *
 *  Step 11: End of video stream
 *   Send video haveData with one frame and EOS status
 *   Expect that Gstreamer is notified about end of stream
 *
 *  Step 12: Notify end of stream
 *   Simulate, that gst_message_eos is received by Rialto Server
 *   Expect that server notifies the client that the Network state has changed to END_OF_STREAM.
 *
 *  Step 13: Remove sources
 *   Remove the audio source.
 *   Expect that audio source is removed.
 *   Remove the video source.
 *   Expect that video source is removed.
 *
 *  Step 14: Stop
 *   Stop the playback.
 *   Expect that stop propagated to the gstreamer pipeline.
 *   Expect that server notifies the client that the Playback state has changed to STOPPED.
 *
 *  Step 15: Destroy media session
 *   Send DestroySessionRequest.
 *   Expect that the session is destroyed on the server.
 *
 * Test Teardown:
 *  Memory region created for the shared buffer is unmapped.
 *  Server is terminated.
 *
 * Expected Results:
 *  Qos information from GStreamer is forwarded to Rialto Client
 *
 * Code:
 */
TEST_F(QosUpdatesTest, StatsFailure)
{
    // Step 1: Create a new media session
    createSession();

    // Step 2: Load content
    gstPlayerWillBeCreated();
    load();

    // Step 3: Attach all sources
    audioSourceWillBeAttached();
    attachAudioSource();
    videoSourceWillBeAttached();
    attachVideoSource();
    sourceWillBeSetup();
    setupSource();
    willSetupAndAddSource(&m_audioAppSrc);
    willSetupAndAddSource(&m_videoAppSrc);
    willFinishSetupAndAddSource();
    indicateAllSourcesAttached({&m_audioAppSrc, &m_videoAppSrc});

    // Step 4: Pause
    willPause();
    pause();

    // Step 5: Write 1 audio frame
    // Step 6: Write 1 video frame
    // Step 7: Notify buffered and Paused
    {
        ExpectMessage<firebolt::rialto::NetworkStateChangeEvent> expectedNetworkStateChange{m_clientStub};

        pushAudioData(kFramesToPush);
        pushVideoData(kFramesToPush);

        auto receivedNetworkStateChange{expectedNetworkStateChange.getMessage()};
        ASSERT_TRUE(receivedNetworkStateChange);
        EXPECT_EQ(receivedNetworkStateChange->session_id(), m_sessionId);
        EXPECT_EQ(receivedNetworkStateChange->state(), ::firebolt::rialto::NetworkStateChangeEvent_NetworkState_BUFFERED);
    }
    willNotifyPaused();
    notifyPaused();

    // Step 8: Play
    willPlay();
    play();

    // Step 9: Fail to get Stats
    willFailToGetStats();
    getStatsFailure();

    // Step 10: End of audio stream
    // Step 11: End of video stream
    willEos(&m_audioAppSrc);
    eosAudio(kFramesToPush);
    willEos(&m_videoAppSrc);
    eosVideo(kFramesToPush);

    // Step 12: Notify end of stream
    gstNotifyEos();

    // Step 13: Remove sources
    removeSource(m_audioSourceId);
    removeSource(m_videoSourceId);

    // Step 14: Stop
    willStop();
    stop();

    // Step 15: Destroy media session
    gstPlayerWillBeDestructed();
    destroySession();
}

/**
 * Feeds every valid 0.7 metric/observation-kind pair through the stub, the parser and the IPC.
 *
 * Expected Results:
 *  Each message is parsed, forwarded to the client with its fields intact, and carries observed-at timestamps.
 *  Absent count and duration are not serialized.
 */
TEST_F(QosUpdatesTest, PlaybackMetricMatrixIsParsedAndForwardedThroughIpc)
{
    expectVideoSinkMetricsLookups();

    // Step 1: Create a new media session
    createSession();

    // Step 2: Load content
    gstPlayerWillBeCreated();
    load();

    subscribeToAllMetrics();

    constexpr guint kFirstMetric{1};
    constexpr guint kLastMetric{7};
    constexpr guint kOccurrence{1};
    constexpr guint kEpisodeStarted{2};
    constexpr guint kEpisodeResolved{3};
    constexpr guint kBufferUnderflowMetric{7};

    // Step 3: Send each valid metric/observation-kind pair and verify the client receives it
    for (guint metric = kFirstMetric; metric <= kLastMetric; ++metric)
    {
        for (guint observationKind : {kOccurrence, kEpisodeStarted, kEpisodeResolved})
        {
            // EPISODE_RESOLVED carries a duration, and a count unless it is BUFFER_UNDERFLOW.
            std::optional<guint64> count;
            std::optional<guint64> durationNs;
            if (observationKind == kEpisodeResolved)
            {
                durationNs = kEpisodeDurationNs;
                if (metric != kBufferUnderflowMetric)
                {
                    count = kEpisodeCount;
                }
            }

            ExpectMessage<firebolt::rialto::MediaPipelineMetricEvent> expectedMetricEvent{m_clientStub};
            m_gstreamerStub.sendMetric(m_videoSink, metric, observationKind, kMetricPtsNs, count, durationNs);

            const auto receivedMetricEvent{expectedMetricEvent.getMessage()};
            ASSERT_TRUE(receivedMetricEvent) << "metric " << metric << " observation-kind " << observationKind;
            EXPECT_EQ(receivedMetricEvent->type(),
                      static_cast<firebolt::rialto::MediaPipelineMetricEvent::MetricType>(metric));
            EXPECT_EQ(receivedMetricEvent->phase(),
                      static_cast<firebolt::rialto::MediaPipelineMetricEvent::MetricPhase>(observationKind));
            EXPECT_EQ(receivedMetricEvent->pts_ns(), kMetricPtsNs);
            EXPECT_EQ(receivedMetricEvent->has_count(), count.has_value());
            EXPECT_EQ(receivedMetricEvent->count(), count.value_or(0));
            EXPECT_EQ(receivedMetricEvent->has_duration_ns(), durationNs.has_value());
            EXPECT_EQ(receivedMetricEvent->duration_ns(), durationNs.value_or(0));
            EXPECT_GT(receivedMetricEvent->observed_at_monotonic_ns(), 0u);
            EXPECT_GT(receivedMetricEvent->observed_at_unix_ns(), 0u);
        }
    }

    // Step 4: Destroy media session
    gstPlayerWillBeDestructed();
    destroySession();
}
} // namespace firebolt::rialto::server::ct
