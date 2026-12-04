/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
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

class RialtoClientMediaPipelinePublicInterfaceDefaultsTest : public MediaPipelineTestBase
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
 * Test that the default IMediaPipeline::getFrameCounters, used by implementations built against older headers,
 * returns false.
 */
TEST_F(RialtoClientMediaPipelinePublicInterfaceDefaultsTest, DefaultGetFrameCountersReturnsFalse)
{
    uint64_t renderedFrames{0};
    uint64_t droppedFrames{0};
    uint64_t corruptedFrames{0};
    uint64_t timestamp{0};
    EXPECT_FALSE(m_mediaPipeline->firebolt::rialto::IMediaPipeline::getFrameCounters(0, renderedFrames, droppedFrames,
                                                                                     corruptedFrames, timestamp));
}

/**
 * Test that the default IMediaPipeline::setMetricSubscription, used by implementations built against older headers,
 * returns false.
 */
TEST_F(RialtoClientMediaPipelinePublicInterfaceDefaultsTest, DefaultSetMetricSubscriptionReturnsFalse)
{
    EXPECT_FALSE(m_mediaPipeline->firebolt::rialto::IMediaPipeline::setMetricSubscription(
        {firebolt::rialto::MetricType::VIDEO_FRAME_DROP}));
}

/**
 * Test that the default IMediaPipelineClient::notifyMetric, used by clients that do not handle metrics, does nothing.
 */
TEST_F(RialtoClientMediaPipelinePublicInterfaceDefaultsTest, DefaultNotifyMetricDoesNothing)
{
    m_mediaPipelineClientMock->firebolt::rialto::IMediaPipelineClient::notifyMetric(firebolt::rialto::MetricEvent{});
}
