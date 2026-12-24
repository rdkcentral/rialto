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

#include "DataReaderFactory.h"
#include "DataReaderV1.h"
#include "DataReaderV2.h"
#include "IMediaFrameWriter.h"
#include "ShmUtils.h"
#include <gtest/gtest.h>
#include <memory>
#include <vector>

class DataReaderFactoryTests : public testing::Test
{
protected:
    firebolt::rialto::server::DataReaderFactory m_sut;
};

TEST_F(DataReaderFactoryTests, shouldFailToCreateDataReaderForUnknownVersion)
{
    constexpr auto kMediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    constexpr std::uint32_t kNumFrames{1};
    constexpr bool kIsBufferFull{true};
    std::uint32_t version{23};
    std::uint8_t *data{reinterpret_cast<std::uint8_t *>(&version)};
    auto reader = m_sut.createDataReader(kMediaSourceType, data, 0, sizeof(version), kNumFrames, kIsBufferFull);
    ASSERT_EQ(nullptr, reader);
}

TEST_F(DataReaderFactoryTests, shouldCreateDataReaderV1)
{
    constexpr auto kMediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    constexpr std::uint32_t kNumFrames{1};
    constexpr bool kIsBufferFull{true};
    std::uint32_t version{1};
    std::uint8_t *data{reinterpret_cast<std::uint8_t *>(&version)};
    auto reader = m_sut.createDataReader(kMediaSourceType, data, 0, sizeof(version), kNumFrames, kIsBufferFull);
    ASSERT_NE(nullptr, reader);
    const firebolt::rialto::server::DataReaderV1 *v1Reader =
        dynamic_cast<const firebolt::rialto::server::DataReaderV1 *>(reader.get());
    ASSERT_NE(nullptr, v1Reader);
}

TEST_F(DataReaderFactoryTests, shouldCreateDataReaderV2)
{
    constexpr auto kMediaSourceType = firebolt::rialto::MediaSourceType::VIDEO;
    constexpr std::uint32_t kNumFrames{1};
    constexpr bool kIsBufferFull{true};
    std::uint32_t version{2};
    std::uint8_t *data{reinterpret_cast<std::uint8_t *>(&version)};
    auto reader = m_sut.createDataReader(kMediaSourceType, data, 0, sizeof(version), kNumFrames, kIsBufferFull);
    ASSERT_NE(nullptr, reader);
    const firebolt::rialto::server::DataReaderV2 *v2Reader =
        dynamic_cast<const firebolt::rialto::server::DataReaderV2 *>(reader.get());
    ASSERT_NE(nullptr, v2Reader);
}

TEST_F(DataReaderFactoryTests, shouldLimitDataReaderV2ToRegionLengthWithoutMetadataHeader)
{
    constexpr auto kMediaSourceType = firebolt::rialto::MediaSourceType::SUBTITLE;
    constexpr std::uint32_t kNumFrames{1};
    constexpr bool kIsBufferFull{true};
    constexpr std::uint32_t kHeaderSize{firebolt::rialto::server::getMaxMetadataBytes()};
    constexpr std::uint32_t kMaxMediaBytes{256};
    const std::vector<std::uint8_t> kMediaData{1, 2, 3, 4};
    std::vector<std::uint8_t> shm(kHeaderSize + kMaxMediaBytes);

    auto segment{std::make_unique<firebolt::rialto::IMediaPipeline::MediaSegment>(1, kMediaSourceType, 0, 0)};
    segment->setData(kMediaData.size(), kMediaData.data());
    auto shmInfo{std::make_shared<firebolt::rialto::MediaPlayerShmInfo>(
        firebolt::rialto::MediaPlayerShmInfo{kHeaderSize, 0, kHeaderSize, kMaxMediaBytes})};
    auto frameWriter{
        firebolt::rialto::common::IMediaFrameWriterFactory::getFactory()->createFrameWriter(shm.data(), shmInfo)};
    ASSERT_EQ(firebolt::rialto::AddSegmentStatus::OK, frameWriter->writeFrame(segment));

    // Metadata size is stored in the first byte after the header, as it is smaller than 256
    const std::uint32_t kFrameSize{static_cast<std::uint32_t>(sizeof(std::uint32_t)) + shm[kHeaderSize] +
                                   static_cast<std::uint32_t>(kMediaData.size())};

    auto reader = m_sut.createDataReader(kMediaSourceType, shm.data(), 0, kHeaderSize + kFrameSize, kNumFrames,
                                         kIsBufferFull);
    ASSERT_NE(nullptr, reader);
    EXPECT_EQ(1, reader->readData().size());

    reader = m_sut.createDataReader(kMediaSourceType, shm.data(), 0, kHeaderSize + kFrameSize - 1, kNumFrames,
                                    kIsBufferFull);
    ASSERT_NE(nullptr, reader);
    EXPECT_TRUE(reader->readData().empty());

    reader = m_sut.createDataReader(kMediaSourceType, shm.data(), 0, kHeaderSize - 1, kNumFrames, kIsBufferFull);
    ASSERT_NE(nullptr, reader);
    EXPECT_TRUE(reader->readData().empty());
}
