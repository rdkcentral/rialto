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

#include "CaptureRecordFixtures.h"
#include "CaptureRecordValidator.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <gtest/gtest.h>
#include <tuple>
#include <vector>

using firebolt::rialto::capture::CapturedFrame;
using firebolt::rialto::capture::CapturePool;
using firebolt::rialto::capture::test::CaptureRecordFixtures;
using firebolt::rialto::server::capture::CaptureRecordValidationRule;
using firebolt::rialto::server::capture::CaptureRecordValidator;

namespace
{
void expectValidDescriptor(int fd, uint64_t expectedSize)
{
    ASSERT_GE(fd, 0);
    EXPECT_NE(fcntl(fd, F_GETFD), -1);
    struct stat descriptorStat
    {
    };
    ASSERT_EQ(fstat(fd, &descriptorStat), 0);
    EXPECT_EQ(static_cast<uint64_t>(descriptorStat.st_size), expectedSize);
}
} // namespace

TEST(CaptureRecordValidation, TestSuiteIsRegistered)
{
    SUCCEED();
}

TEST(CaptureRecordValidation, FixturesOwnValidDescriptorsAndCloseThem)
{
    std::vector<int> ownedDescriptors;
    {
        CaptureRecordFixtures fixtures;
        CapturedFrame exampleA;
        CapturedFrame exampleB;
        CapturedFrame exampleC;
        CapturedFrame exampleD;

        fixtures.makeExampleA(exampleA);
        fixtures.makeExampleB(exampleB);
        fixtures.makeExampleC(exampleC);
        fixtures.makeExampleD(exampleD);

        for (const auto &frame : {&exampleA, &exampleB, &exampleC, &exampleD})
        {
            for (const auto &exported : frame->exportedDmaBufs)
            {
                const auto object = std::find_if(frame->dmaBufObjects.begin(), frame->dmaBufObjects.end(),
                                                 [objectId = exported.dmaBufObjectId](const auto &candidate)
                                                 { return candidate.objectId == objectId; });
                ASSERT_NE(object, frame->dmaBufObjects.end());
                expectValidDescriptor(exported.fd, object->sizeBytes);
                ownedDescriptors.push_back(exported.fd);
            }
        }
    }

    for (int fd : ownedDescriptors)
    {
        errno = 0;
        EXPECT_EQ(fcntl(fd, F_GETFD), -1);
        EXPECT_EQ(errno, EBADF);
    }
}

TEST(CaptureRecordValidation, AcceptsValidCapabilityLimits)
{
    auto capabilities = CaptureRecordFixtures::nv12Capabilities(1, 4);
    EXPECT_TRUE(CaptureRecordValidator::validateCapabilities(capabilities));

    capabilities = CaptureRecordFixtures::nv12Capabilities(2, 2);
    const auto result = CaptureRecordValidator::validateCapabilities(capabilities);
    EXPECT_TRUE(result);
    EXPECT_EQ(result.failedRule, CaptureRecordValidationRule::NONE);
}

TEST(CaptureRecordValidation, RejectsInvalidCapabilitiesWithNamedRule)
{
    using Capabilities = firebolt::rialto::capture::CaptureCapabilities;

    const std::vector<std::tuple<Capabilities, CaptureRecordValidationRule>> cases =
        {{[](Capabilities capabilities)
          {
              capabilities.size = sizeof(Capabilities) - 1;
              return capabilities;
          }(CaptureRecordFixtures::nv12Capabilities()),
          CaptureRecordValidationRule::CAPABILITIES_RECORD_SIZE},
         {[](Capabilities capabilities)
          {
              capabilities.minimumSlots = 0;
              return capabilities;
          }(CaptureRecordFixtures::nv12Capabilities()),
          CaptureRecordValidationRule::CAPABILITIES_MINIMUM_SLOTS},
         {CaptureRecordFixtures::nv12Capabilities(3, 2), CaptureRecordValidationRule::CAPABILITIES_SLOT_LIMIT_ORDER},
         {[](Capabilities capabilities)
          {
              capabilities.maximumContentSize.width = 0;
              return capabilities;
          }(CaptureRecordFixtures::nv12Capabilities()),
          CaptureRecordValidationRule::CAPABILITIES_MAXIMUM_CONTENT_WIDTH},
         {[](Capabilities capabilities)
          {
              capabilities.maximumContentSize.height = 0;
              return capabilities;
          }(CaptureRecordFixtures::nv12Capabilities()),
          CaptureRecordValidationRule::CAPABILITIES_MAXIMUM_CONTENT_HEIGHT}};

    for (const auto &[capabilities, expectedRule] : cases)
    {
        const auto result = CaptureRecordValidator::validateCapabilities(capabilities);
        EXPECT_FALSE(result) << "expected validation rule " << static_cast<int>(expectedRule);
        EXPECT_EQ(result.failedRule, expectedRule);
    }
}

TEST(CaptureRecordValidation, AcceptsValidPoolLayouts)
{
    const auto capabilities = CaptureRecordFixtures::nv12Capabilities(2, 4);
    CapturePool pool;
    CaptureRecordFixtures::makeNv12Pool(pool, 2);

    const auto result = CaptureRecordValidator::validatePool(pool, 2, capabilities);
    EXPECT_TRUE(result);
    EXPECT_EQ(result.failedRule, CaptureRecordValidationRule::NONE);
}

TEST(CaptureRecordValidation, RejectsInvalidPoolRecordsWithNamedRule)
{
    const auto capabilities = CaptureRecordFixtures::nv12Capabilities(2, 4);
    using Case = std::tuple<CapturePool, uint32_t, CaptureRecordValidationRule>;
    std::vector<Case> cases;

    CapturePool pool;
    CaptureRecordFixtures::makeNv12Pool(pool, 1);
    cases.emplace_back(pool, 2, CaptureRecordValidationRule::POOL_SLOT_COUNT);

    CaptureRecordFixtures::makeNv12Pool(pool, 2);
    pool.slotLayouts[1].slotIndex = 0;
    cases.emplace_back(pool, 2, CaptureRecordValidationRule::POOL_SLOT_INDEX);

    CaptureRecordFixtures::makeNv12Pool(pool, 2);
    pool.backingSize.width++;
    cases.emplace_back(pool, 2, CaptureRecordValidationRule::POOL_BACKING_WIDTH);

    CaptureRecordFixtures::makeNv12Pool(pool, 2);
    pool.backingSize.height++;
    cases.emplace_back(pool, 2, CaptureRecordValidationRule::POOL_BACKING_HEIGHT);

    CaptureRecordFixtures::makeNv12Pool(pool, 2);
    pool.slotLayouts[0].planes[0].dmaBufObjectId = 7;
    cases.emplace_back(pool, 2, CaptureRecordValidationRule::POOL_TEMPLATE_OBJECT_ID);

    for (const auto &[invalidPool, requestedSlots, expectedRule] : cases)
    {
        const auto result = CaptureRecordValidator::validatePool(invalidPool, requestedSlots, capabilities);
        EXPECT_FALSE(result) << "expected validation rule " << static_cast<int>(expectedRule);
        EXPECT_EQ(result.failedRule, expectedRule);
    }
}
