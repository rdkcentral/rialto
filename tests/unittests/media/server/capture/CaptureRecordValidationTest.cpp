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

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <gtest/gtest.h>
#include <vector>

using firebolt::rialto::capture::CapturedFrame;
using firebolt::rialto::capture::test::CaptureRecordFixtures;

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
