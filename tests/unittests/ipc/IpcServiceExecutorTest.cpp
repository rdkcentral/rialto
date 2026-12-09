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

#include "IpcServiceExecutor.h"
#include <gtest/gtest.h>

#include <pthread.h>

#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using firebolt::rialto::ipc::ServiceExecutor;

namespace
{
constexpr std::chrono::milliseconds kReleaseDelay{50};

std::string getCurrentThreadName()
{
    char name[16]{};
    pthread_getname_np(pthread_self(), name, sizeof(name));
    return std::string{name};
}
} // namespace

TEST(IpcServiceExecutorTest, ShouldRunTasksInOrderOnOneExecutorThread)
{
    constexpr int kNumberOfTasks{10};
    std::mutex mutex;
    std::vector<int> order;
    std::vector<std::thread::id> threadIds;

    ServiceExecutor sut{"test-executor"};
    for (int i = 0; i < kNumberOfTasks; ++i)
    {
        sut.enqueue(
            [&, i]()
            {
                std::lock_guard<std::mutex> lock{mutex};
                order.push_back(i);
                threadIds.push_back(std::this_thread::get_id());
            });
    }
    sut.waitUntilIdle();

    std::lock_guard<std::mutex> lock{mutex};
    ASSERT_EQ(order.size(), static_cast<size_t>(kNumberOfTasks));
    for (int i = 0; i < kNumberOfTasks; ++i)
    {
        EXPECT_EQ(order[i], i);
        EXPECT_EQ(threadIds[i], threadIds[0]);
    }
    EXPECT_NE(threadIds[0], std::this_thread::get_id());
}

TEST(IpcServiceExecutorTest, ShouldNameTheExecutorThread)
{
    std::string threadName;

    ServiceExecutor sut{"test-executor"};
    sut.enqueue([&]() { threadName = getCurrentThreadName(); });
    sut.waitUntilIdle();

    EXPECT_EQ(threadName, "test-executor");
}

TEST(IpcServiceExecutorTest, ShouldTruncateTheThreadNameTo15Characters)
{
    std::string threadName;

    ServiceExecutor sut{"test-executor-with-long-name"};
    sut.enqueue([&]() { threadName = getCurrentThreadName(); });
    sut.waitUntilIdle();

    EXPECT_EQ(threadName, "test-executor-w");
}

TEST(IpcServiceExecutorTest, ShouldWaitUntilRunningTaskCompletes)
{
    std::promise<void> taskStarted;
    std::promise<void> releaseTask;
    std::shared_future<void> releaseTaskFuture{releaseTask.get_future().share()};
    std::atomic<bool> isTaskFinished{false};

    ServiceExecutor sut{"test-executor"};
    sut.enqueue(
        [&]()
        {
            taskStarted.set_value();
            releaseTaskFuture.wait();
            isTaskFinished = true;
        });
    taskStarted.get_future().wait();

    std::thread releaser(
        [&]()
        {
            std::this_thread::sleep_for(kReleaseDelay);
            releaseTask.set_value();
        });
    sut.waitUntilIdle();

    EXPECT_TRUE(isTaskFinished);
    releaser.join();
}

TEST(IpcServiceExecutorTest, ShouldWaitUntilQueuedTasksComplete)
{
    constexpr int kNumberOfQueuedTasks{5};
    std::promise<void> releaseTask;
    std::shared_future<void> releaseTaskFuture{releaseTask.get_future().share()};
    std::atomic<int> numberOfCompletedTasks{0};

    ServiceExecutor sut{"test-executor"};
    sut.enqueue([releaseTaskFuture]() { releaseTaskFuture.wait(); });
    for (int i = 0; i < kNumberOfQueuedTasks; ++i)
    {
        sut.enqueue([&]() { ++numberOfCompletedTasks; });
    }

    std::thread releaser(
        [&]()
        {
            std::this_thread::sleep_for(kReleaseDelay);
            releaseTask.set_value();
        });
    sut.waitUntilIdle();

    EXPECT_EQ(numberOfCompletedTasks, kNumberOfQueuedTasks);
    releaser.join();
}

TEST(IpcServiceExecutorTest, ShouldReturnImmediatelyFromWaitWhenIdle)
{
    ServiceExecutor sut{"test-executor"};
    sut.waitUntilIdle();
}

TEST(IpcServiceExecutorTest, ShouldRunQueuedTasksBeforeDestruction)
{
    constexpr int kNumberOfQueuedTasks{5};
    std::promise<void> releaseTask;
    std::shared_future<void> releaseTaskFuture{releaseTask.get_future().share()};
    std::atomic<int> numberOfCompletedTasks{0};

    std::thread releaser(
        [&]()
        {
            std::this_thread::sleep_for(kReleaseDelay);
            releaseTask.set_value();
        });
    {
        ServiceExecutor sut{"test-executor"};
        sut.enqueue([releaseTaskFuture]() { releaseTaskFuture.wait(); });
        for (int i = 0; i < kNumberOfQueuedTasks; ++i)
        {
            sut.enqueue([&]() { ++numberOfCompletedTasks; });
        }
    }

    EXPECT_EQ(numberOfCompletedTasks, kNumberOfQueuedTasks);
    releaser.join();
}

TEST(IpcServiceExecutorTest, ShouldKeepRunningTasksAfterTaskThrows)
{
    std::atomic<bool> isNextTaskRun{false};

    ServiceExecutor sut{"test-executor"};
    sut.enqueue([]() { throw std::runtime_error("test exception"); });
    sut.enqueue([&]() { isNextTaskRun = true; });
    sut.waitUntilIdle();

    EXPECT_TRUE(isNextTaskRun);
}
