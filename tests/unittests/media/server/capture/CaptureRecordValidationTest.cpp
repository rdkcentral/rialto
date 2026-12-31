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
#include <limits>
#include <tuple>
#include <vector>

using firebolt::rialto::capture::CapturedFrame;
using firebolt::rialto::capture::CapturePool;
using firebolt::rialto::capture::test::CaptureRecordFixtures;
using firebolt::rialto::server::capture::CaptureRecordValidationRule;
using firebolt::rialto::server::capture::CaptureRecordValidationWarning;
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

TEST(CaptureRecordValidation, AcceptsSharedAndSeparateObjectFrameIdentity)
{
    CaptureRecordFixtures fixtures;
    CapturePool pool;
    CaptureRecordFixtures::makeNv12Pool(pool, 2);

    CapturedFrame sharedObjectFrame;
    fixtures.makeExampleB(sharedObjectFrame);
    EXPECT_TRUE(CaptureRecordValidator::validateFrameIdentity(sharedObjectFrame, pool));

    CapturedFrame separateObjectsFrame;
    fixtures.makeExampleC(separateObjectsFrame);
    EXPECT_TRUE(CaptureRecordValidator::validateFrameIdentity(separateObjectsFrame, pool));
}

TEST(CaptureRecordValidation, RejectsInvalidFrameIdentityWithNamedRule)
{
    CaptureRecordFixtures fixtures;
    CapturePool pool;
    CaptureRecordFixtures::makeNv12Pool(pool, 2);

    const auto reject = [&fixtures, &pool](CaptureRecordValidationRule expectedRule, auto mutate)
    {
        CapturedFrame frame;
        fixtures.makeExampleC(frame);
        mutate(frame);
        const auto result = CaptureRecordValidator::validateFrameIdentity(frame, pool);
        EXPECT_FALSE(result) << "expected validation rule " << static_cast<int>(expectedRule);
        EXPECT_EQ(result.failedRule, expectedRule);
    };

    reject(CaptureRecordValidationRule::FRAME_SLOT, [](CapturedFrame &frame) { frame.slotIndex = 2; });
    reject(CaptureRecordValidationRule::FRAME_ACQUISITION_TOKEN,
           [](CapturedFrame &frame) { frame.acquisitionToken = 0; });
    reject(CaptureRecordValidationRule::FRAME_OBJECT_ID,
           [](CapturedFrame &frame) { frame.dmaBufObjects[0].objectId = 0; });
    reject(CaptureRecordValidationRule::FRAME_PLANE_OBJECT_REFERENCE,
           [](CapturedFrame &frame) { frame.planes[0].dmaBufObjectId = 999; });
    reject(CaptureRecordValidationRule::FRAME_DESCRIPTOR_MISSING,
           [](CapturedFrame &frame) { frame.exportedDmaBufs.pop_back(); });
    reject(CaptureRecordValidationRule::FRAME_DESCRIPTOR_DUPLICATE,
           [](CapturedFrame &frame) { frame.exportedDmaBufs.push_back(frame.exportedDmaBufs.front()); });
    reject(CaptureRecordValidationRule::FRAME_DESCRIPTOR_INVALID,
           [](CapturedFrame &frame) { frame.exportedDmaBufs[0].fd = -1; });
    reject(CaptureRecordValidationRule::FRAME_DESCRIPTOR_UNRELATED,
           [](CapturedFrame &frame) { frame.exportedDmaBufs[0].dmaBufObjectId = 999; });
}

TEST(CaptureRecordValidation, RejectsDuplicateFrameObjectIdentity)
{
    CaptureRecordFixtures fixtures;
    CapturePool pool;
    CaptureRecordFixtures::makeNv12Pool(pool, 2);
    CapturedFrame frame;
    fixtures.makeExampleC(frame);
    frame.dmaBufObjects[1].objectId = frame.dmaBufObjects[0].objectId;

    EXPECT_EQ(CaptureRecordValidator::validateFrameIdentity(frame, pool).failedRule,
              CaptureRecordValidationRule::FRAME_OBJECT_ID_DUPLICATE);
}

TEST(CaptureRecordValidation, RejectsZeroObjectReferenceInFrame)
{
    CaptureRecordFixtures fixtures;
    CapturePool pool;
    CaptureRecordFixtures::makeNv12Pool(pool, 2);
    CapturedFrame frame;
    fixtures.makeExampleB(frame);
    frame.planes[1].dmaBufObjectId = 0;

    EXPECT_EQ(CaptureRecordValidator::validateFrameIdentity(frame, pool).failedRule,
              CaptureRecordValidationRule::FRAME_PLANE_OBJECT_REFERENCE);
}

TEST(CaptureRecordValidation, AcceptsFrameLayoutsEndingAtObjectAndVisibleBoundaries)
{
    CaptureRecordFixtures fixtures;
    CapturedFrame frame;
    fixtures.makeExampleB(frame);

    EXPECT_TRUE(CaptureRecordValidator::validateFrameLayout(frame));

    const auto &object = frame.dmaBufObjects[0];
    frame.planes[1].lengthBytes = object.sizeBytes - frame.planes[1].offsetBytes;
    frame.visibleRegion.x = frame.backingSize.width - frame.visibleRegion.size.width;
    EXPECT_TRUE(CaptureRecordValidator::validateFrameLayout(frame));

    CapturedFrame rgbFrame;
    fixtures.makeExampleA(rgbFrame);
    EXPECT_TRUE(CaptureRecordValidator::validateFrameLayout(rgbFrame));

    CapturedFrame yuv420Frame;
    fixtures.makeExampleD(yuv420Frame);
    EXPECT_TRUE(CaptureRecordValidator::validateFrameLayout(yuv420Frame));
}

TEST(CaptureRecordValidation, RejectsInvalidFrameLayoutWithNamedRule)
{
    CaptureRecordFixtures fixtures;

    const auto reject = [&fixtures](CaptureRecordValidationRule expectedRule, auto mutate)
    {
        CapturedFrame frame;
        fixtures.makeExampleB(frame);
        mutate(frame);
        const auto result = CaptureRecordValidator::validateFrameLayout(frame);
        EXPECT_FALSE(result) << "expected validation rule " << static_cast<int>(expectedRule);
        EXPECT_EQ(result.failedRule, expectedRule);
    };

    reject(CaptureRecordValidationRule::FRAME_PLANE_COUNT, [](CapturedFrame &frame) { frame.planes.pop_back(); });
    reject(CaptureRecordValidationRule::FRAME_PLANE_INDEX, [](CapturedFrame &frame) { frame.planes[1].planeIndex = 0; });
    reject(CaptureRecordValidationRule::FRAME_PLANE_STRIDE,
           [](CapturedFrame &frame) { frame.planes[0].strideBytes = frame.backingSize.width - 1; });
    reject(CaptureRecordValidationRule::FRAME_OBJECT_RANGE,
           [](CapturedFrame &frame) { frame.planes[0].offsetBytes = frame.dmaBufObjects[0].sizeBytes + 1; });
    reject(CaptureRecordValidationRule::FRAME_OBJECT_RANGE,
           [](CapturedFrame &frame) { frame.planes[0].lengthBytes = std::numeric_limits<uint64_t>::max(); });
    reject(CaptureRecordValidationRule::FRAME_VISIBLE_REGION,
           [](CapturedFrame &frame) { frame.visibleRegion.x = frame.backingSize.width + 1; });
    reject(CaptureRecordValidationRule::FRAME_VISIBLE_REGION,
           [](CapturedFrame &frame) { frame.visibleRegion.y = frame.backingSize.height; });
    reject(CaptureRecordValidationRule::FRAME_VISIBLE_REGION,
           [](CapturedFrame &frame)
           {
               frame.visibleRegion.x = std::numeric_limits<uint32_t>::max();
               frame.visibleRegion.size.width = std::numeric_limits<uint32_t>::max();
           });
}

TEST(CaptureRecordValidation, TracksLockedRangesAndReleasesSlots)
{
    CaptureRecordFixtures fixtures;
    CaptureRecordValidator validator;
    CapturedFrame first;
    fixtures.makeExampleA(first, 0, 11);
    first.planes[0].lengthBytes = 100;
    EXPECT_TRUE(validator.validateAndLockFrame(first));

    CapturedFrame overlap;
    fixtures.makeExampleA(overlap, 1, 12);
    overlap.planes[0].offsetBytes = 99;
    overlap.planes[0].lengthBytes = 100;
    EXPECT_EQ(validator.validateAndLockFrame(overlap).failedRule,
              CaptureRecordValidationRule::FRAME_LOCKED_RANGE_OVERLAP);

    CapturedFrame adjacent;
    fixtures.makeExampleA(adjacent, 1, 13);
    adjacent.planes[0].offsetBytes = 100;
    adjacent.planes[0].lengthBytes = 100;
    EXPECT_TRUE(validator.validateAndLockFrame(adjacent));

    EXPECT_FALSE(validator.releaseFrame(0, 12));
    EXPECT_TRUE(validator.releaseFrame(0, 11));

    CapturedFrame reused;
    fixtures.makeExampleA(reused, 0, 14);
    reused.planes[0].offsetBytes = 0;
    reused.planes[0].lengthBytes = 100;
    EXPECT_TRUE(validator.validateAndLockFrame(reused));
}

TEST(CaptureRecordValidation, RejectsAlreadyLockedSlot)
{
    CaptureRecordFixtures fixtures;
    CaptureRecordValidator validator;
    CapturedFrame first;
    fixtures.makeExampleA(first, 0, 21);
    EXPECT_TRUE(validator.validateAndLockFrame(first));

    CapturedFrame second;
    fixtures.makeExampleA(second, 0, 22);
    EXPECT_EQ(validator.validateAndLockFrame(second).failedRule, CaptureRecordValidationRule::FRAME_SLOT_ALREADY_LOCKED);
}

TEST(CaptureRecordValidation, FlushedObjectIdentitiesStartNewGeneration)
{
    CaptureRecordFixtures fixtures;
    CaptureRecordValidator validator;
    CapturedFrame oldIdentity;
    fixtures.makeExampleA(oldIdentity, 0, 31);
    oldIdentity.planes[0].lengthBytes = 100;
    EXPECT_TRUE(validator.validateAndLockFrame(oldIdentity));

    CapturedFrame newIdentity;
    fixtures.makeExampleA(newIdentity, 1, 32);
    newIdentity.dmaBufObjectsFlushed = true;
    newIdentity.planes[0].offsetBytes = 0;
    newIdentity.planes[0].lengthBytes = 100;
    EXPECT_TRUE(validator.validateAndLockFrame(newIdentity));

    EXPECT_TRUE(validator.releaseFrame(0, 31));
    EXPECT_FALSE(validator.releaseFrame(1, 31));
    EXPECT_TRUE(validator.releaseFrame(1, 32));
}

TEST(CaptureRecordValidation, AcceptsCompleteYuvAndRgbWithUnknownColor)
{
    CaptureRecordFixtures fixtures;
    CapturedFrame nv12;
    fixtures.makeExampleB(nv12);
    EXPECT_TRUE(CaptureRecordValidator::validateFrameColor(nv12));

    CapturedFrame yuv420;
    fixtures.makeExampleD(yuv420);
    EXPECT_TRUE(CaptureRecordValidator::validateFrameColor(yuv420));

    CapturedFrame rgb;
    fixtures.makeExampleA(rgb);
    rgb.colorDescription = {};
    EXPECT_TRUE(CaptureRecordValidator::validateFrameColor(rgb));
}

TEST(CaptureRecordValidation, RejectsIncompleteYuvColorMetadata)
{
    using Matrix = firebolt::rialto::capture::CaptureYcbcrMatrix;
    using SampleRange = firebolt::rialto::capture::CaptureSampleRange;
    using ChromaSiting = firebolt::rialto::capture::CaptureChromaSiting;
    CaptureRecordFixtures fixtures;

    const auto reject = [&fixtures](CaptureRecordValidationRule expectedRule, auto mutate)
    {
        CapturedFrame frame;
        fixtures.makeExampleB(frame);
        mutate(frame.colorDescription);
        const auto result = CaptureRecordValidator::validateFrameColor(frame);
        EXPECT_FALSE(result) << "expected validation rule " << static_cast<int>(expectedRule);
        EXPECT_EQ(result.failedRule, expectedRule);
    };

    reject(CaptureRecordValidationRule::FRAME_COLOR_MATRIX, [](auto &color) { color.matrix = Matrix::UNKNOWN; });
    reject(CaptureRecordValidationRule::FRAME_COLOR_RANGE, [](auto &color) { color.range = SampleRange::UNKNOWN; });
    reject(CaptureRecordValidationRule::FRAME_COLOR_HORIZONTAL_SITING,
           [](auto &color) { color.horizontalSiting = ChromaSiting::UNKNOWN; });
    reject(CaptureRecordValidationRule::FRAME_COLOR_VERTICAL_SITING,
           [](auto &color) { color.verticalSiting = ChromaSiting::UNKNOWN; });
}

TEST(CaptureRecordValidation, TreatsUnrecognisedFormatConservatively)
{
    CaptureRecordFixtures fixtures;
    CapturedFrame frame;
    fixtures.makeExampleB(frame);
    frame.capabilities.drmFormat = 0;
    EXPECT_TRUE(CaptureRecordValidator::validateFrameColor(frame));
}

TEST(CaptureRecordValidation, ReportsNonZeroVisibleOriginOnceAndPreservesRecord)
{
    CaptureRecordFixtures fixtures;
    CaptureRecordValidator validator;
    CapturedFrame first;
    fixtures.makeExampleB(first);
    first.visibleRegion.x = 4;
    first.visibleRegion.size.width -= 4;
    const auto originalOffset = first.planes[0].offsetBytes;
    const auto originalLength = first.planes[0].lengthBytes;

    const auto firstResult = validator.validateFrameVisibleOrigin(first);
    EXPECT_TRUE(firstResult);
    EXPECT_EQ(firstResult.warning, CaptureRecordValidationWarning::NON_ZERO_VISIBLE_ORIGIN);
    EXPECT_EQ(first.visibleRegion.x, 4u);
    EXPECT_EQ(first.planes[0].offsetBytes, originalOffset);
    EXPECT_EQ(first.planes[0].lengthBytes, originalLength);

    CapturedFrame second;
    fixtures.makeExampleB(second);
    second.visibleRegion.y = 8;
    const auto secondResult = validator.validateFrameVisibleOrigin(second);
    EXPECT_TRUE(secondResult);
    EXPECT_EQ(secondResult.warning, CaptureRecordValidationWarning::NONE);
    EXPECT_EQ(second.visibleRegion.y, 8u);
}

TEST(CaptureRecordValidation, RejectsOutOfBoundsOriginWithoutWarning)
{
    CaptureRecordFixtures fixtures;
    CaptureRecordValidator validator;
    CapturedFrame frame;
    fixtures.makeExampleB(frame);
    frame.visibleRegion.x = frame.backingSize.width;

    const auto result = validator.validateFrameVisibleOrigin(frame);
    EXPECT_FALSE(result);
    EXPECT_EQ(result.failedRule, CaptureRecordValidationRule::FRAME_VISIBLE_REGION);
    EXPECT_EQ(result.warning, CaptureRecordValidationWarning::NONE);
}

TEST(CaptureRecordValidation, DoesNotReportZeroVisibleOrigin)
{
    CaptureRecordFixtures fixtures;
    CaptureRecordValidator validator;
    CapturedFrame frame;
    fixtures.makeExampleB(frame);

    const auto result = validator.validateFrameVisibleOrigin(frame);
    EXPECT_TRUE(result);
    EXPECT_EQ(result.warning, CaptureRecordValidationWarning::NONE);
}
