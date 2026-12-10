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

#include "WorkerThread.h"
#include "PlayerTaskMock.h"
#include <condition_variable>
#include <future>
#include <gtest/gtest.h>
#include <memory>
#include <mutex>
#include <sched.h>
#include <thread>
#include <utility>

using firebolt::rialto::server::PlayerTaskMock;
using testing::Invoke;
using testing::StrictMock;

namespace
{
constexpr int kRealtimePriority{1};

/**
 * @brief Returns the scheduling policy that a thread is expected to have after it requested a real-time priority.
 *        The request is refused if the process has no permission for it.
 */
int getExpectedSchedulingPolicy(int priority)
{
    int policy{SCHED_OTHER};
    std::thread(
        [&]()
        {
            struct sched_param param = {};
            param.sched_priority = priority;
            const bool kIsPermitted{sched_setscheduler(0, SCHED_RR | SCHED_RESET_ON_FORK, &param) == 0};
            policy = kIsPermitted ? (SCHED_RR | SCHED_RESET_ON_FORK) : sched_getscheduler(0);
        })
        .join();
    return policy;
}
} // namespace

TEST(WorkerThreadTest, shouldEnqueueTaskAndExit)
{
    std::mutex m_taskMutex;
    std::condition_variable m_taskCv;
    bool m_taskDone{false};
    auto sut = firebolt::rialto::server::WorkerThreadFactory().createWorkerThread();

    std::unique_ptr<firebolt::rialto::server::IPlayerTask> someTask{std::make_unique<StrictMock<PlayerTaskMock>>()};
    EXPECT_CALL(dynamic_cast<StrictMock<PlayerTaskMock> &>(*someTask), execute())
        .WillOnce(Invoke(
            [&]()
            {
                std::unique_lock<std::mutex> lock{m_taskMutex};
                m_taskDone = true;
                m_taskCv.notify_one();
            }));
    sut->enqueueTask(std::move(someTask));

    std::unique_lock<std::mutex> lock{m_taskMutex};
    m_taskCv.wait_for(lock, std::chrono::milliseconds(200), [&]() { return m_taskDone; });

    std::unique_ptr<firebolt::rialto::server::IPlayerTask> shutdownTask{std::make_unique<StrictMock<PlayerTaskMock>>()};
    EXPECT_CALL(dynamic_cast<StrictMock<PlayerTaskMock> &>(*shutdownTask), execute())
        .WillOnce(Invoke([&]() { sut->stop(); }));
    sut->enqueueTask(std::move(shutdownTask));

    // sut.reset();
}

TEST(WorkerThreadTest, shouldSetRealtimePriorityBeforeNextTask)
{
    std::promise<int> policy;
    const int kCallerPolicy{sched_getscheduler(0)};
    auto sut = firebolt::rialto::server::WorkerThreadFactory().createWorkerThread();

    std::unique_ptr<firebolt::rialto::server::IPlayerTask> task{std::make_unique<StrictMock<PlayerTaskMock>>()};
    EXPECT_CALL(dynamic_cast<StrictMock<PlayerTaskMock> &>(*task), execute())
        .WillOnce(Invoke([&]() { policy.set_value(sched_getscheduler(0)); }));

    sut->setRealtimePriority(kRealtimePriority);
    sut->enqueueTask(std::move(task));

    EXPECT_EQ(getExpectedSchedulingPolicy(kRealtimePriority), policy.get_future().get());
    EXPECT_EQ(kCallerPolicy, sched_getscheduler(0));
}
