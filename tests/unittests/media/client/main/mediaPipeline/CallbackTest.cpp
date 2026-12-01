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

#include "MediaPipelineStructureMatchers.h"
#include "MediaPipelineTestBase.h"

class RialtoClientMediaPipelineCallbackTest : public MediaPipelineTestBase
{
protected:
    virtual void SetUp()
    {
        MediaPipelineTestBase::SetUp();

        createMediaPipeline();
    }

    virtual void TearDown()
    {
        destroyMediaPipeline();

        MediaPipelineTestBase::TearDown();
    }
};

/**
 * Test a notification of the playback state is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, NotifyPlaybackState)
{
    PlaybackState state = PlaybackState::IDLE;
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyPlaybackState(state));

    m_mediaPipelineCallback->notifyPlaybackState(state);
}

/**
 * Test a notification of the network state is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, NotifyNetworkState)
{
    NetworkState state = NetworkState::IDLE;
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyNetworkState(state));

    m_mediaPipelineCallback->notifyNetworkState(state);
}

/**
 * Test a notification of qos is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, NotifyQos)
{
    QosInfo qosInfo{5u, 2u};
    int32_t sourceId = 1;

    EXPECT_CALL(*m_mediaPipelineClientMock, notifyQos(sourceId, qosInfoMatcher(qosInfo)));

    m_mediaPipelineCallback->notifyQos(sourceId, qosInfo);
}

/**
 * Test a notification of playback error is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, NotifyPlaybackError)
{
    int32_t sourceId = 1;
    PlaybackError error = PlaybackError::DECRYPTION;

    EXPECT_CALL(*m_mediaPipelineClientMock, notifyPlaybackError(sourceId, error));

    m_mediaPipelineCallback->notifyPlaybackError(sourceId, error);
}

/**
 * Test a notification of video data is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, NotifyVideoData)
{
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyVideoData(true));

    m_mediaPipelineCallback->notifyVideoData(true);
}

/**
 * Test a notification of audio data is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, NotifyAudioData)
{
    EXPECT_CALL(*m_mediaPipelineClientMock, notifyAudioData(true));

    m_mediaPipelineCallback->notifyAudioData(true);
}

/**
 * Test a notification of sourceFlushed is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, SourceFlushed)
{
    int32_t sourceId = 1;

    EXPECT_CALL(*m_mediaPipelineClientMock, notifySourceFlushed(sourceId));

    m_mediaPipelineCallback->notifySourceFlushed(sourceId);
}

/**
 * Test a notification of firstFrameReceived is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, FirstFrameReceived)
{
    int32_t sourceId = 1;

    EXPECT_CALL(*m_mediaPipelineClientMock, notifyFirstFrameReceived(sourceId));

    m_mediaPipelineCallback->notifyFirstFrameReceived(sourceId);
}

/**
 * Test a notification of playbackInfo is forwarded to the registered client.
 */
TEST_F(RialtoClientMediaPipelineCallbackTest, PlaybackInfo)
{
    int64_t position = 1234;
    double volume = 0.75;
    PlaybackInfo playbackInfo{position, volume};

    EXPECT_CALL(*m_mediaPipelineClientMock, notifyPlaybackInfo(playbackInfoMatcher(playbackInfo)));

    m_mediaPipelineCallback->notifyPlaybackInfo(playbackInfo);
}
