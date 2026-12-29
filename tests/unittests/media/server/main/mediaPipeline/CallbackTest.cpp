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

#include "MediaPipelineTestBase.h"

MATCHER_P(QosInfoMatcher, expectedQosInfo, "")
{
    return ((expectedQosInfo.processed == arg.processed) && (expectedQosInfo.dropped == arg.dropped));
}

class RialtoServerMediaPipelineCallbackTest : public MediaPipelineTestBase
{
protected:
    RialtoServerMediaPipelineCallbackTest()
    {
        createMediaPipeline();

        loadGstPlayer();
    }

    ~RialtoServerMediaPipelineCallbackTest() { destroyMediaPipeline(); }

    void setPlaybackStatePlaying()
    {
        mainThreadWillEnqueueTask();
        EXPECT_CALL(*m_mediaPipelineClientMock, notifyPlaybackState(PlaybackState::PLAYING));

        m_gstPlayerCallback->notifyPlaybackState(PlaybackState::PLAYING);
    }
};

/**
 * Test a notification of the playback state is forwarded to the registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, NotifyPlaybackState)
{
    PlaybackState state = PlaybackState::IDLE;
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyPlaybackState(state));

    m_gstPlayerCallback->notifyPlaybackState(state);
}

/**
 * Test that active requests are cleared before the SEEK_DONE notification is forwarded to the registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, NotifyPlaybackStateSeekDoneClearsActiveRequests)
{
    ::testing::InSequence s;
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_activeRequestsMock, clear());
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyPlaybackState(PlaybackState::SEEK_DONE));

    m_gstPlayerCallback->notifyPlaybackState(PlaybackState::SEEK_DONE);
}

/**
 * Test a notification of the position is forwarded to the registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyPosition)
{
    int64_t position{12345};
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyPosition(position));

    m_gstPlayerCallback->notifyPosition(position);
}

/**
 * Test a notification of the network state is forwarded to the registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNetworkState)
{
    auto state{firebolt::rialto::NetworkState::BUFFERING};
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyNetworkState(state));

    m_gstPlayerCallback->notifyNetworkState(state);
}

/**
 * Test a notification of the need media data is forwarded to the registered client in prerolling state.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNeedMediaDataInPrerollingState)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    int sourceId = attachSource(mediaSourceType, "video/h264");
    constexpr int kNumFrames{3};

    expectNotifyNeedData(mediaSourceType, sourceId, kNumFrames);

    m_gstPlayerCallback->notifyNeedMediaData(mediaSourceType);
}

/**
 * Test a notification of the need media data is forwarded to the registered client in playing state.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNeedMediaDataInPlayingState)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    int sourceId = attachSource(mediaSourceType, "video/h264");
    int numFrames{24};

    setPlaybackStatePlaying();

    expectNotifyNeedData(mediaSourceType, sourceId, numFrames);

    m_gstPlayerCallback->notifyNeedMediaData(mediaSourceType);
}

/**
 * Test a notification of the need media data is not forwarded when a request for the source is already pending.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNeedMediaDataNotSentWhenRequestPending)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    attachSource(mediaSourceType, "video/h264");

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_activeRequestsMock, hasRequest(mediaSourceType)).WillOnce(Return(true));

    EXPECT_TRUE(m_gstPlayerCallback->notifyNeedMediaData(mediaSourceType));
}

/**
 * Test a notification of the need media data is scheduled
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyDelayedNeedMediaData)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    attachSource(mediaSourceType, "video/h264");

    setPlaybackStatePlaying();

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_activeRequestsMock, hasRequest(mediaSourceType)).WillOnce(Return(false));
    EXPECT_CALL(*m_sharedMemoryBufferMock,
                clearData(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_kSessionId, mediaSourceType))
        .WillOnce(Return(true));
    const std::chrono::milliseconds m_kDefaultNeedMediaDataResendTimeout{15};
    EXPECT_CALL(*m_timerMock, isActive()).WillOnce(Return(true));
    EXPECT_CALL(*m_timerMock, cancel());
    EXPECT_CALL(*m_timerFactoryMock, createTimer(m_kDefaultNeedMediaDataResendTimeout, _, _))
        .WillOnce(Return(ByMove(std::move(m_timerMock))));

    m_gstPlayerCallback->notifyNeedMediaDataWithDelay(mediaSourceType);
}

/**
 * Test a delayed notification of the need media data is not scheduled when a request for the source is already
 * pending.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyDelayedNeedMediaDataNotScheduledWhenRequestPending)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    attachSource(mediaSourceType, "video/h264");

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_activeRequestsMock, hasRequest(mediaSourceType)).WillOnce(Return(true));

    EXPECT_TRUE(m_gstPlayerCallback->notifyNeedMediaDataWithDelay(mediaSourceType));
}

/**
 * Test a notification of the need media data is not forwarded when source id is not present
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNeedMediaDataFailureDueToSourceIdNotPresent)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    mainThreadWillEnqueueTaskAndWait();
    ASSERT_TRUE(m_sharedMemoryBufferMock);
    ASSERT_TRUE(m_activeRequestsMock);
    EXPECT_CALL(*m_activeRequestsMock, hasRequest(mediaSourceType)).WillOnce(Return(false));
    EXPECT_CALL(*m_sharedMemoryBufferMock,
                clearData(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_kSessionId, mediaSourceType))
        .WillOnce(Return(true));

    m_gstPlayerCallback->notifyNeedMediaData(mediaSourceType);
}

/**
 * Test a notification of the delayed need media data is not forwarded when source id is not present
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyDelayedNeedMediaDataFailureDueToSourceIdNotPresent)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    mainThreadWillEnqueueTaskAndWait();
    ASSERT_TRUE(m_sharedMemoryBufferMock);
    ASSERT_TRUE(m_activeRequestsMock);
    EXPECT_CALL(*m_activeRequestsMock, hasRequest(mediaSourceType)).WillOnce(Return(false));
    EXPECT_CALL(*m_sharedMemoryBufferMock,
                clearData(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_kSessionId, mediaSourceType))
        .WillOnce(Return(true));

    m_gstPlayerCallback->notifyNeedMediaDataWithDelay(mediaSourceType);
}

/**
 * Test a notification of the need media data for audio is ignored if EOS.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNeedMediaDataAudioInEos)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::AUDIO;
    attachSource(mediaSourceType, "audio/x-opus");

    setPlaybackStatePlaying();
    setEos(mediaSourceType);

    expectNotifyNeedDataEos(mediaSourceType);

    m_gstPlayerCallback->notifyNeedMediaData(mediaSourceType);
}

/**
 * Test a notification of the delayed need media data for audio is ignored if EOS.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyDelayedNeedMediaDataAudioInEos)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::AUDIO;
    attachSource(mediaSourceType, "audio/x-opus");

    setPlaybackStatePlaying();
    setEos(mediaSourceType);

    expectNotifyNeedDataEos(mediaSourceType);

    m_gstPlayerCallback->notifyNeedMediaDataWithDelay(mediaSourceType);
}

/**
 * Test a notification of the need media data for video is ignored if EOS.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNeedMediaDataVideoInEos)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    attachSource(mediaSourceType, "video/h264");

    setPlaybackStatePlaying();
    setEos(mediaSourceType);

    expectNotifyNeedDataEos(mediaSourceType);

    m_gstPlayerCallback->notifyNeedMediaData(mediaSourceType);
}

/**
 * Test a notification of the need media data is sent if another source is Eos.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyNeedMediaDataOtherSourcesInEos)
{
    int videoSourceId = attachSource(firebolt::rialto::MediaSourceType::VIDEO, "video/h264");
    attachSource(firebolt::rialto::MediaSourceType::AUDIO, "audio/x-opus");

    int numFrames{24};

    setPlaybackStatePlaying();
    setEos(firebolt::rialto::MediaSourceType::AUDIO);

    expectNotifyNeedData(firebolt::rialto::MediaSourceType::VIDEO, videoSourceId, numFrames);

    m_gstPlayerCallback->notifyNeedMediaData(firebolt::rialto::MediaSourceType::VIDEO);
}

/**
 * Test a notification of qos is forwarded to the registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyQos)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    int sourceId = attachSource(mediaSourceType, "audio/x-opus");
    QosInfo qosInfo{5u, 2u};

    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyQos(sourceId, QosInfoMatcher(qosInfo)));

    m_gstPlayerCallback->notifyQos(mediaSourceType, qosInfo);
}

/**
 * Test a notification of qos fails when sourceid cannot be found.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyQosFailureSourceIdNotFound)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    QosInfo qosInfo{5u, 2u};

    mainThreadWillEnqueueTask();

    m_gstPlayerCallback->notifyQos(mediaSourceType, qosInfo);
}

TEST_F(RialtoServerMediaPipelineCallbackTest, notifyMetricMapsEveryOptionalFieldPresence)
{
    constexpr int32_t kSourceId{11};
    constexpr int64_t kPtsNs{9001};
    constexpr uint64_t kCount{4};
    constexpr uint64_t kDurationNs{5000};
    constexpr uint64_t kObservedAtMonotonicNs{42};
    constexpr int64_t kObservedAtUnixNs{1700000000};
    const auto metricType = firebolt::rialto::MetricType::AUDIO_GAP;
    const auto metricPhase = firebolt::rialto::MetricPhase::EPISODE_STARTED;

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_TRUE(m_mediaPipeline->setMetricSubscription({metricType}));

    // Bit 0: presentationTimeStampNs, bit 1: count, bit 2: durationNs. Absent fields stay unset.
    for (uint32_t mask = 0; mask < 8; ++mask)
    {
        SCOPED_TRACE("optional field mask " + std::to_string(mask));
        firebolt::rialto::MetricEvent metric;
        metric.sourceId = kSourceId;
        metric.type = metricType;
        metric.phase = metricPhase;
        if (mask & 1)
            metric.presentationTimeStampNs = kPtsNs;
        if (mask & 2)
            metric.count = kCount;
        if (mask & 4)
            metric.durationNs = kDurationNs;
        metric.observedAtMonotonicNs = kObservedAtMonotonicNs;
        metric.observedAtUnixNs = kObservedAtUnixNs;

        const std::optional<int64_t> expectedPts = (mask & 1) ? std::optional<int64_t>{kPtsNs} : std::nullopt;
        const std::optional<uint64_t> expectedCount = (mask & 2) ? std::optional<uint64_t>{kCount} : std::nullopt;
        const std::optional<uint64_t> expectedDuration = (mask & 4) ? std::optional<uint64_t>{kDurationNs} : std::nullopt;

        mainThreadWillEnqueueTask();
        EXPECT_CALL(*m_mediaPipelineClientMock,
                    notifyMetric(
                        ::testing::AllOf(::testing::Field(&firebolt::rialto::MetricEvent::sourceId, kSourceId),
                                         ::testing::Field(&firebolt::rialto::MetricEvent::type, metricType),
                                         ::testing::Field(&firebolt::rialto::MetricEvent::phase, metricPhase),
                                         ::testing::Field(&firebolt::rialto::MetricEvent::presentationTimeStampNs,
                                                          expectedPts),
                                         ::testing::Field(&firebolt::rialto::MetricEvent::count, expectedCount),
                                         ::testing::Field(&firebolt::rialto::MetricEvent::durationNs, expectedDuration),
                                         ::testing::Field(&firebolt::rialto::MetricEvent::observedAtMonotonicNs,
                                                          kObservedAtMonotonicNs),
                                         ::testing::Field(&firebolt::rialto::MetricEvent::observedAtUnixNs,
                                                          kObservedAtUnixNs))));

        m_gstPlayerCallback->notifyMetric(metric);
    }
}

/**
 * Test a metric is dropped when no subscription has been set (no metric types subscribed by default).
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyMetricDroppedByDefaultWithoutSubscription)
{
    firebolt::rialto::MetricEvent metric;
    metric.sourceId = 1;
    metric.type = firebolt::rialto::MetricType::AUDIO_GAP;
    metric.phase = firebolt::rialto::MetricPhase::OCCURRENCE;

    EXPECT_CALL(*m_mediaPipelineClientMock, notifyMetric(_)).Times(0);

    m_gstPlayerCallback->notifyMetric(metric);
}

/**
 * Test that only metric types in the subscription set are delivered to the client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyMetricFilteredBySubscription)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_TRUE(m_mediaPipeline->setMetricSubscription({firebolt::rialto::MetricType::VIDEO_FRAME_DROP}));

    firebolt::rialto::MetricEvent unsubscribedMetric;
    unsubscribedMetric.sourceId = 1;
    unsubscribedMetric.type = firebolt::rialto::MetricType::AUDIO_GAP;
    unsubscribedMetric.phase = firebolt::rialto::MetricPhase::OCCURRENCE;
    // No enqueueTask expectation: the StrictMock main thread fails the test if the dropped metric is queued.
    m_gstPlayerCallback->notifyMetric(unsubscribedMetric);

    firebolt::rialto::MetricEvent subscribedMetric = unsubscribedMetric;
    subscribedMetric.type = firebolt::rialto::MetricType::VIDEO_FRAME_DROP;
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock,
                notifyMetric(::testing::Field(&firebolt::rialto::MetricEvent::type,
                                              firebolt::rialto::MetricType::VIDEO_FRAME_DROP)));
    m_gstPlayerCallback->notifyMetric(subscribedMetric);
}

/**
 * Test a queued metric is dropped when its type is unsubscribed before the queued task runs.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyMetricDroppedWhenUnsubscribedBeforeDelivery)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_TRUE(m_mediaPipeline->setMetricSubscription({firebolt::rialto::MetricType::AUDIO_GAP}));

    firebolt::rialto::MetricEvent metric;
    metric.sourceId = 1;
    metric.type = firebolt::rialto::MetricType::AUDIO_GAP;
    metric.phase = firebolt::rialto::MetricPhase::OCCURRENCE;

    firebolt::rialto::server::IMainThread::Task queuedTask;
    EXPECT_CALL(*m_mainThreadMock, enqueueTask(m_kMainThreadClientId, _)).WillOnce(SaveArg<1>(&queuedTask));
    m_gstPlayerCallback->notifyMetric(metric);
    ASSERT_TRUE(queuedTask);

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_TRUE(m_mediaPipeline->setMetricSubscription({}));

    EXPECT_CALL(*m_mediaPipelineClientMock, notifyMetric(_)).Times(0);
    queuedTask();
}

/**
 * Test a notification of playback error is forwarded to the registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyPlaybackError)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    auto error = firebolt::rialto::PlaybackError::DECRYPTION;
    int sourceId = attachSource(mediaSourceType, "video/mp4");

    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyPlaybackError(sourceId, error));

    m_gstPlayerCallback->notifyPlaybackError(mediaSourceType, error);
}

/**
 * Test a notification of playback error fails when sourceid cannot be found.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyPlaybackErrorFailureSourceIdNotFound)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    auto error = firebolt::rialto::PlaybackError::DECRYPTION;

    mainThreadWillEnqueueTask();

    m_gstPlayerCallback->notifyPlaybackError(mediaSourceType, error);
}

/**
 * Test that output restriction cleared for video is forwarded as notifyVideoData(true).
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyOutputRestrictionClearedVideo)
{
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyVideoData(true));

    m_gstPlayerCallback->notifyOutputRestrictionCleared(firebolt::rialto::MediaSourceType::VIDEO);
}

/**
 * Test that output restriction cleared for audio is forwarded as notifyAudioData(true).
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyOutputRestrictionClearedAudio)
{
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyAudioData(true));

    m_gstPlayerCallback->notifyOutputRestrictionCleared(firebolt::rialto::MediaSourceType::AUDIO);
}

/**
 * Test that output restriction cleared for an unsupported source is not forwarded.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyOutputRestrictionClearedUnsupportedSource)
{
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyVideoData(_)).Times(0);
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyAudioData(_)).Times(0);

    m_gstPlayerCallback->notifyOutputRestrictionCleared(firebolt::rialto::MediaSourceType::SUBTITLE);
}

/**
 * Tests if active request cache is cleared.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, clearActiveRequestsCache)
{
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_activeRequestsMock, clear());

    m_gstPlayerCallback->clearActiveRequestsCache();
}

/**
 * Test that active requests of the source are erased before the notification of source flushed is forwarded to the
 * registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifySourceFlushed)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    int sourceId = attachSource(mediaSourceType, "video/mp4");

    ::testing::InSequence s;
    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_activeRequestsMock, erase(mediaSourceType));
    EXPECT_CALL(*m_mediaPipelineClientMock, notifySourceFlushed(sourceId));

    m_gstPlayerCallback->notifySourceFlushed(mediaSourceType);
}

/**
 * Test a notification of source flushed fails when sourceid cannot be found.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifySourceFlushedFailureSourceIdNotFound)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;

    mainThreadWillEnqueueTask();

    m_gstPlayerCallback->notifySourceFlushed(mediaSourceType);
}

/**
 * Test a notification of first frame received is forwarded to the registered client.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyFirstFrameReceived)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    int sourceId = attachSource(mediaSourceType, "video/mp4");

    mainThreadWillEnqueueTask();
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyFirstFrameReceived(sourceId));

    m_gstPlayerCallback->notifyFirstFrameReceived(mediaSourceType);
}

/**
 * Test a notification of first frame received fails when sourceid cannot be found.
 */
TEST_F(RialtoServerMediaPipelineCallbackTest, notifyFirstFrameReceivedFailureSourceIdNotFound)
{
    auto mediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;

    mainThreadWillEnqueueTask();

    m_gstPlayerCallback->notifyFirstFrameReceived(mediaSourceType);
}
