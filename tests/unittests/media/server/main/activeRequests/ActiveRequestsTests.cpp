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

#include "ActiveRequests.h"
#include <gtest/gtest.h>

namespace
{
constexpr std::uint32_t kMaxFrames{10};
constexpr std::uint32_t kDefaultMaxFrames{24};
} // namespace

class ActiveRequestsTests : public testing::Test
{
protected:
    firebolt::rialto::server::ActiveRequests m_sut;
};

TEST_F(ActiveRequestsTests, getTypeShouldReturnUnknownForInvalidId)
{
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(123));
}

TEST_F(ActiveRequestsTests, getRequestShouldReturnNullForInvalidId)
{
    EXPECT_EQ(nullptr, m_sut.getRequest(123));
}

TEST_F(ActiveRequestsTests, addSegmentShouldReturnFalseForNullSegment)
{
    EXPECT_EQ(m_sut.addSegment(123, nullptr), firebolt::rialto::AddSegmentStatus::ERROR);
}

TEST_F(ActiveRequestsTests, addSegmentShouldReturnErrorForInvalidData)
{
    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSegment> segment =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSegment>();
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(m_sut.addSegment(0, segment), firebolt::rialto::AddSegmentStatus::ERROR);
}

TEST_F(ActiveRequestsTests, addSegmentShouldReturnErrorForInvalidId)
{
    std::vector<uint8_t> data{'T', 'E', 'S', 'T'};
    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSegment> segment =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSegment>();
    segment->setData(data.size(), data.data());
    EXPECT_EQ(m_sut.addSegment(123, segment), firebolt::rialto::AddSegmentStatus::ERROR);
}

TEST_F(ActiveRequestsTests, addSegmentsOverLimitShouldReturnNoSpace)
{
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, 5, kMaxFrames));
    std::vector<uint8_t> data{'T', 'E', 'S', 'T'};
    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSegment> segment =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSegment>();
    segment->setData(data.size(), data.data());
    EXPECT_EQ(m_sut.addSegment(0, segment), firebolt::rialto::AddSegmentStatus::OK);

    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSegment> segmentOverlimit =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSegment>();
    segmentOverlimit->setData(data.size(), data.data());
    EXPECT_EQ(m_sut.addSegment(0, segmentOverlimit), firebolt::rialto::AddSegmentStatus::NO_SPACE);
}

TEST_F(ActiveRequestsTests, shouldGenerateGetAndEraseIds)
{
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(0));
    EXPECT_EQ(kDefaultMaxFrames, m_sut.getMaxFrames(0));
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(0));
    EXPECT_EQ(kMaxFrames, m_sut.getMaxFrames(0));
    m_sut.erase(0);
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(0));

    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(1));
    EXPECT_EQ(kDefaultMaxFrames, m_sut.getMaxFrames(1));
    EXPECT_EQ(1, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(1));
    EXPECT_EQ(kMaxFrames, m_sut.getMaxFrames(1));
    m_sut.erase(1);
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(1));
    EXPECT_EQ(kDefaultMaxFrames, m_sut.getMaxFrames(1));
}

TEST_F(ActiveRequestsTests, shouldClearIds)
{
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(0));
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(1, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(0));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(1));
    m_sut.clear();
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(0));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(1));
}

TEST_F(ActiveRequestsTests, hasRequestShouldReturnTrueOnlyForSourceWithRequest)
{
    EXPECT_FALSE(m_sut.hasRequest(firebolt::rialto::MediaSourceType::VIDEO));
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_TRUE(m_sut.hasRequest(firebolt::rialto::MediaSourceType::VIDEO));
    EXPECT_FALSE(m_sut.hasRequest(firebolt::rialto::MediaSourceType::AUDIO));
    m_sut.erase(0);
    EXPECT_FALSE(m_sut.hasRequest(firebolt::rialto::MediaSourceType::VIDEO));
}

TEST_F(ActiveRequestsTests, shouldEraseAudioIds)
{
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(0));
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(1, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(2, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(3, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(0));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(1));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(2));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(3));
    m_sut.erase(firebolt::rialto::MediaSourceType::AUDIO);
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(0));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(1));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(2));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(3));
}

TEST_F(ActiveRequestsTests, shouldEraseVideoIds)
{
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(0));
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(1, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(2, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(3, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(0));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(1));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(2));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(3));
    m_sut.erase(firebolt::rialto::MediaSourceType::VIDEO);
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(0));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(1));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(2));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::UNKNOWN, m_sut.getType(3));
}

TEST_F(ActiveRequestsTests, shouldAddAndGetSegments)
{
    std::vector<uint8_t> data{'T', 'E', 'S', 'T'};
    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSegment> segment =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSegmentAudio>();
    segment->setData(data.size(), data.data());
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(m_sut.addSegment(0, segment), firebolt::rialto::AddSegmentStatus::OK);
    std::shared_ptr<firebolt::rialto::server::ActiveRequestsData> requestData = m_sut.getRequest(0);
    ASSERT_NE(nullptr, requestData);
    requestData->withSegments(
        [](const firebolt::rialto::IMediaPipeline::MediaSegmentVector &kSegments)
        {
            ASSERT_EQ(1, kSegments.size());
            EXPECT_EQ(kSegments[0]->getType(), firebolt::rialto::MediaSourceType::AUDIO);
        });
}

TEST_F(ActiveRequestsTests, insertShouldHandleDuplicateId)
{
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, 100, kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(0));

    EXPECT_EQ(1, m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, 100, kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::VIDEO, m_sut.getType(1));

    EXPECT_EQ(2, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, 100, kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(2));
}

TEST_F(ActiveRequestsTests, insertShouldResolveDuplicateIdCollision)
{
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, 100, kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(0));

    m_sut.insert(firebolt::rialto::MediaSourceType::VIDEO, 100, kMaxFrames);

    EXPECT_EQ(2, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, 100, kMaxFrames));
    EXPECT_EQ(firebolt::rialto::MediaSourceType::AUDIO, m_sut.getType(2));
}

TEST_F(ActiveRequestsTests, shouldAddAndRemoveSegments)
{
    std::vector<uint8_t> data{'T', 'E', 'S', 'T'};
    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSegment> segment =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSegment>();
    segment->setData(data.size(), data.data());
    EXPECT_EQ(0, m_sut.insert(firebolt::rialto::MediaSourceType::AUDIO, std::numeric_limits<std::uint32_t>::max(),
                              kMaxFrames));
    EXPECT_EQ(m_sut.addSegment(0, segment), firebolt::rialto::AddSegmentStatus::OK);
    m_sut.clear();
    EXPECT_EQ(nullptr, m_sut.getRequest(0));
}
