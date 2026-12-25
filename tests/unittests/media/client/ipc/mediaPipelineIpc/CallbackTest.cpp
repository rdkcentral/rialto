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

#include "MediaPipelineIpcTestBase.h"
#include "MediaPipelineStructureMatchers.h"

class RialtoClientMediaPipelineIpcCallbackTest : public MediaPipelineIpcTestBase
{
protected:
    int32_t m_sourceId = 1;
    QosInfo m_qosInfo = {5U, 2U};

    virtual void SetUp()
    {
        MediaPipelineIpcTestBase::SetUp();

        createMediaPipelineIpc();
    }

    virtual void TearDown()
    {
        destroyMediaPipelineIpc();

        MediaPipelineIpcTestBase::TearDown();
    }
};

/**
 * Test that a playback state update over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyPlaybackState)
{
    auto updatePlaybackStateEvent = std::make_shared<firebolt::rialto::PlaybackStateChangeEvent>();
    updatePlaybackStateEvent->set_session_id(m_sessionId);
    updatePlaybackStateEvent->set_state(firebolt::rialto::PlaybackStateChangeEvent_PlaybackState_PLAYING);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyPlaybackState(PlaybackState::PLAYING));

    m_playbackStateCb(updatePlaybackStateEvent);
}

/**
 * Test that if the session id of the event is not the same as the playback session the event will be ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, InvalidSessionIdPlaybackState)
{
    auto updatePlaybackStateEvent = std::make_shared<firebolt::rialto::PlaybackStateChangeEvent>();
    updatePlaybackStateEvent->set_session_id(-1);
    updatePlaybackStateEvent->set_state(firebolt::rialto::PlaybackStateChangeEvent_PlaybackState_PLAYING);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_playbackStateCb(updatePlaybackStateEvent);
}

/**
 * Test that a network state update over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyNetworkState)
{
    auto updateNetworkStateEvent = std::make_shared<firebolt::rialto::NetworkStateChangeEvent>();
    updateNetworkStateEvent->set_session_id(m_sessionId);
    updateNetworkStateEvent->set_state(firebolt::rialto::NetworkStateChangeEvent_NetworkState_BUFFERING);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    EXPECT_CALL(*m_clientMock, notifyNetworkState(NetworkState::BUFFERING));

    m_networkStateCb(updateNetworkStateEvent);
}

/**
 * Test that if the session id of the event is not the same as the playback session the event will be ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, InvalidSessionIdNetworkState)
{
    auto updateNetworkStateEvent = std::make_shared<firebolt::rialto::NetworkStateChangeEvent>();
    updateNetworkStateEvent->set_session_id(-1);
    updateNetworkStateEvent->set_state(firebolt::rialto::NetworkStateChangeEvent_NetworkState_BUFFERING);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_networkStateCb(updateNetworkStateEvent);
}

/**
 * Test that a qos notification over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyQos)
{
    auto updateQosEvent = std::make_shared<firebolt::rialto::QosEvent>();
    updateQosEvent->set_session_id(m_sessionId);
    updateQosEvent->set_source_id(m_sourceId);
    updateQosEvent->mutable_qos_info()->set_processed(m_qosInfo.processed);
    updateQosEvent->mutable_qos_info()->set_dropped(m_qosInfo.dropped);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    EXPECT_CALL(*m_clientMock, notifyQos(m_sourceId, qosInfoMatcher(m_qosInfo)));

    m_qosCb(updateQosEvent);
}

/**
 * Test that a MediaPipelineMetricEvent serialized by the server is parsed and every field is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyMetricEventRoundTripsSerializedProto)
{
    firebolt::rialto::MediaPipelineMetricEvent sent;
    sent.set_session_id(m_sessionId);
    sent.set_source_id(m_sourceId);
    sent.set_type(firebolt::rialto::MediaPipelineMetricEvent::VIDEO_FRAME_REPEAT);
    sent.set_phase(firebolt::rialto::MediaPipelineMetricEvent::EPISODE_RESOLVED);
    sent.set_pts_ns(9001);
    sent.set_count(4);
    sent.set_duration_ns(8000000);
    sent.set_observed_at_monotonic_ns(42);
    sent.set_observed_at_unix_ns(1700000000);

    std::string payload;
    ASSERT_TRUE(sent.SerializeToString(&payload));
    auto received = std::make_shared<firebolt::rialto::MediaPipelineMetricEvent>();
    ASSERT_TRUE(received->ParseFromString(payload));

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyMetric(_))
        .WillOnce(Invoke(
            [this](const MetricEvent &metric)
            {
                EXPECT_EQ(metric.type, MetricType::VIDEO_FRAME_REPEAT);
                EXPECT_EQ(metric.phase, MetricPhase::EPISODE_RESOLVED);
                EXPECT_EQ(metric.sourceId, m_sourceId);
                ASSERT_TRUE(metric.presentationTimeStampNs.has_value());
                EXPECT_EQ(*metric.presentationTimeStampNs, 9001);
                ASSERT_TRUE(metric.count.has_value());
                EXPECT_EQ(*metric.count, 4u);
                ASSERT_TRUE(metric.durationNs.has_value());
                EXPECT_EQ(*metric.durationNs, 8000000u);
                EXPECT_EQ(metric.observedAtMonotonicNs, 42u);
                EXPECT_EQ(metric.observedAtUnixNs, 1700000000);
            }));

    m_metricEventCb(received);
}

/**
 * Test that if the session id of the event is not the same as the playback session the event will be ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, InvalidSessionIdQos)
{
    auto updateQosEvent = std::make_shared<firebolt::rialto::QosEvent>();
    updateQosEvent->set_session_id(-1);
    updateQosEvent->set_source_id(m_sourceId);
    updateQosEvent->mutable_qos_info()->set_processed(m_qosInfo.processed);
    updateQosEvent->mutable_qos_info()->set_dropped(m_qosInfo.dropped);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_qosCb(updateQosEvent);
}

/**
 * Test that a first frame received notification over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyFirstFrameReceived)
{
    auto firstFrameReceivedEvent = std::make_shared<firebolt::rialto::FirstFrameReceivedEvent>();
    firstFrameReceivedEvent->set_session_id(m_sessionId);
    firstFrameReceivedEvent->set_source_id(m_sourceId);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyFirstFrameReceived(m_sourceId));

    m_firstFrameReceivedCb(firstFrameReceivedEvent);
}

/**
 * Test that if the session id of the event is not the same as the playback session the event will be ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, InvalidSessionIdFirstFrameReceived)
{
    auto firstFrameReceivedEvent = std::make_shared<firebolt::rialto::FirstFrameReceivedEvent>();
    firstFrameReceivedEvent->set_session_id(-1);
    firstFrameReceivedEvent->set_source_id(m_sourceId);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_firstFrameReceivedCb(firstFrameReceivedEvent);
}

/**
 * Test that a playback error notification over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyPlaybackError)
{
    auto updatePlaybackErrorEvent = std::make_shared<firebolt::rialto::PlaybackErrorEvent>();
    updatePlaybackErrorEvent->set_session_id(m_sessionId);
    updatePlaybackErrorEvent->set_source_id(m_sourceId);
    updatePlaybackErrorEvent->set_error(firebolt::rialto::PlaybackErrorEvent_PlaybackError_DECRYPTION);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    EXPECT_CALL(*m_clientMock, notifyPlaybackError(m_sourceId, PlaybackError::DECRYPTION));

    m_playbackErrorCb(updatePlaybackErrorEvent);
}

/**
 * Test that if the session id of the event is not the same as the playback session the event will be ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, InvalidSessionIdPlaybackError)
{
    auto updatePlaybackErrorEvent = std::make_shared<firebolt::rialto::PlaybackErrorEvent>();
    updatePlaybackErrorEvent->set_session_id(-1);
    updatePlaybackErrorEvent->set_source_id(m_sourceId);
    updatePlaybackErrorEvent->set_error(firebolt::rialto::PlaybackErrorEvent_PlaybackError_DECRYPTION);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_playbackErrorCb(updatePlaybackErrorEvent);
}

/**
 * Test that an output protection playback error over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyPlaybackErrorOutputProtection)
{
    auto event = std::make_shared<firebolt::rialto::PlaybackErrorEvent>();
    event->set_session_id(m_sessionId);
    event->set_source_id(m_sourceId);
    event->set_error(firebolt::rialto::PlaybackErrorEvent_PlaybackError_OUTPUT_PROTECTION);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyPlaybackError(m_sourceId, PlaybackError::OUTPUT_PROTECTION));

    m_playbackErrorCb(event);
}

/**
 * Test that a video media data notification over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyVideoData)
{
    auto event = std::make_shared<firebolt::rialto::MediaDataEvent>();
    event->set_session_id(m_sessionId);
    event->set_media_type(firebolt::rialto::MediaDataEvent_MediaType_VIDEO);
    event->set_data_available(true);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyVideoData(true));

    m_mediaDataCb(event);
}

/**
 * Test that an audio media data notification over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyAudioData)
{
    auto event = std::make_shared<firebolt::rialto::MediaDataEvent>();
    event->set_session_id(m_sessionId);
    event->set_media_type(firebolt::rialto::MediaDataEvent_MediaType_AUDIO);
    event->set_data_available(false);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyAudioData(false));

    m_mediaDataCb(event);
}

/**
 * Test that a media data event with an unknown media type is ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, UnknownMediaTypeMediaData)
{
    auto event = std::make_shared<firebolt::rialto::MediaDataEvent>();
    event->set_session_id(m_sessionId);
    event->set_media_type(firebolt::rialto::MediaDataEvent_MediaType_UNKNOWN);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_mediaDataCb(event);
}

/**
 * Test that a media data event for another session is ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, InvalidSessionIdMediaData)
{
    auto event = std::make_shared<firebolt::rialto::MediaDataEvent>();
    event->set_session_id(-1);
    event->set_media_type(firebolt::rialto::MediaDataEvent_MediaType_VIDEO);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_mediaDataCb(event);
}

/**
 * Test that a source flushed notification over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifySourceFlushed)
{
    auto sourceFlushedEvent = std::make_shared<firebolt::rialto::SourceFlushedEvent>();
    sourceFlushedEvent->set_session_id(m_sessionId);
    sourceFlushedEvent->set_source_id(m_sourceId);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifySourceFlushed(m_sourceId));

    m_sourceFlushedCb(sourceFlushedEvent);
}

/**
 * Test that if the session id of the event is not the same as the playback session the event will be ignored.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, InvalidSessionIdSourceFlushed)
{
    auto sourceFlushedEvent = std::make_shared<firebolt::rialto::SourceFlushedEvent>();
    sourceFlushedEvent->set_session_id(-1);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));

    m_sourceFlushedCb(sourceFlushedEvent);
}

/**
 * Test that a playback info notification over IPC is forwarded to the client.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyPlaybackInfo)
{
    constexpr int64_t kPosition{1234};
    constexpr double kVolume{0.75};
    constexpr int64_t kVideoPosition{1235};
    constexpr int64_t kAudioPosition{1233};
    constexpr PlaybackInfo kPlaybackInfo{kPosition, kVolume, kVideoPosition, kAudioPosition};

    auto playbackInfoEvent = std::make_shared<firebolt::rialto::PlaybackInfoEvent>();
    playbackInfoEvent->set_session_id(m_sessionId);
    playbackInfoEvent->set_current_position(kPosition);
    playbackInfoEvent->set_volume(kVolume);
    playbackInfoEvent->set_video_position(kVideoPosition);
    playbackInfoEvent->set_audio_position(kAudioPosition);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyPlaybackInfo(playbackInfoMatcher(kPlaybackInfo)));

    m_playbackInfoCb(playbackInfoEvent);
}

/**
 * Test that a playback info notification without sink positions (e.g. from an older server) is forwarded to the client
 * with sink positions marked as unavailable.
 */
TEST_F(RialtoClientMediaPipelineIpcCallbackTest, NotifyPlaybackInfoWithoutSinkPositions)
{
    constexpr int64_t kPosition{1234};
    constexpr double kVolume{0.75};
    constexpr PlaybackInfo kPlaybackInfo{kPosition, kVolume, -1, -1};

    auto playbackInfoEvent = std::make_shared<firebolt::rialto::PlaybackInfoEvent>();
    playbackInfoEvent->set_session_id(m_sessionId);
    playbackInfoEvent->set_current_position(kPosition);
    playbackInfoEvent->set_volume(kVolume);

    EXPECT_CALL(*m_eventThreadMock, addImpl(_)).WillOnce(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*m_clientMock, notifyPlaybackInfo(playbackInfoMatcher(kPlaybackInfo)));

    m_playbackInfoCb(playbackInfoEvent);
}
