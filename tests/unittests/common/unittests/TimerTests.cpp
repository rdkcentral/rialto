/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2024 Sky UK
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

#include <atomic>
#include <condition_variable>
#include <gtest/gtest.h>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

#include "ITimer.h"

using firebolt::rialto::common::ITimer;
using firebolt::rialto::common::ITimerFactory;
using firebolt::rialto::common::TimerType;

namespace
{
// kEnoughTimeForTestToComplete must allow the test to complete under valgrind which runs slower
constexpr std::chrono::milliseconds kEnoughTimeForTestToComplete{200};
} // namespace

TEST(TimerTests, ShouldTimeoutOneShotTimer)
{
    std::mutex mtx;
    { // This scope is required to suppress a false warning from cppcheck (about the mutex above)
        std::condition_variable cv;
        std::unique_lock<std::mutex> lock{mtx};
        bool callFlag{false};
        std::unique_ptr<ITimer> timer{ITimerFactory::getFactory()->createTimer(std::chrono::milliseconds{100},
                                                                               [&]()
                                                                               {
                                                                                   std::unique_lock<std::mutex> lock{mtx};
                                                                                   callFlag = true;
                                                                                   cv.notify_one();
                                                                               })};
        EXPECT_TRUE(timer->isActive());
        cv.wait_for(lock, kEnoughTimeForTestToComplete);
        EXPECT_TRUE(callFlag);
    }
}

TEST(TimerTests, ShouldCancelTimer)
{
    std::atomic_bool callFlag{false};
    std::unique_ptr<ITimer> timer{
        ITimerFactory::getFactory()->createTimer(std::chrono::milliseconds{100}, [&]() { callFlag = true; })};
    EXPECT_TRUE(timer->isActive());
    timer->cancel();
    EXPECT_FALSE(timer->isActive());
    EXPECT_FALSE(callFlag);
}

TEST(TimerTests, ShouldCancelFromSameThread)
{
    std::mutex mtx;
    std::condition_variable cv;
    bool cancelled = false;

    std::shared_ptr<ITimer> timer;
    timer = ITimerFactory::getFactory()->createTimer(
        std::chrono::milliseconds{50},
        [&]()
        {
            timer->cancel();
            {
                std::lock_guard<std::mutex> lock{mtx};
                cancelled = true;
            }
            cv.notify_one();
        },
        TimerType::ONE_SHOT);

    std::unique_lock<std::mutex> lock{mtx};
    cv.wait_for(lock, kEnoughTimeForTestToComplete, [&] { return cancelled; });

    EXPECT_TRUE(cancelled);
    EXPECT_FALSE(timer->isActive());
}

TEST(TimerTests, ShouldTimeoutPeriodicTimer)
{
    std::mutex mtx;
    { // This scope is required to suppress a false warning from cppcheck (about the mutex above)
        std::condition_variable cv;
        std::unique_lock<std::mutex> lock{mtx};
        unsigned callCounter{0};
        std::unique_ptr<ITimer> timer{ITimerFactory::getFactory()->createTimer(
            std::chrono::milliseconds{30},
            [&]()
            {
                std::unique_lock<std::mutex> lock{mtx};
                ++callCounter;
                if (callCounter >= 3)
                {
                    cv.notify_one();
                }
            },
            TimerType::PERIODIC)};
        EXPECT_TRUE(timer->isActive());
        cv.wait_for(lock, kEnoughTimeForTestToComplete);
        EXPECT_GE(callCounter, 3);
    }
}

TEST(TimerTests, ShouldCancelPeriodicTimerInCallback)
{
    std::mutex mtx;
    { // This scope is required to suppress a false warning from cppcheck (about the mutex above)
        std::condition_variable cv;
        std::unique_lock<std::mutex> lock{mtx};
        unsigned callCounter{0};
        std::unique_ptr<ITimer> timer{ITimerFactory::getFactory()->createTimer(
            std::chrono::milliseconds{30},
            [&]()
            {
                std::unique_lock<std::mutex> lock{mtx};
                ++callCounter;
                if (callCounter >= 3)
                {
                    timer->cancel();
                    cv.notify_one();
                }
            },
            TimerType::PERIODIC)};
        EXPECT_TRUE(timer->isActive());
        cv.wait_for(lock, kEnoughTimeForTestToComplete);
        std::this_thread::sleep_for(std::chrono::milliseconds{30});
        EXPECT_EQ(callCounter, 3);
    }
}

TEST(TimerTests, ShouldNotStartTimerWithEmptyCallback)
{
    std::unique_ptr<ITimer> timer{ITimerFactory::getFactory()->createTimer(std::chrono::milliseconds{10}, nullptr)};
    EXPECT_FALSE(timer->isActive());
    timer->cancel();
    EXPECT_FALSE(timer->isActive());
}

TEST(TimerTests, ShouldKeepPeriodicTimerRunningWhenCallbackThrows)
{
    std::mutex mtx;
    { // This scope is required to suppress a false warning from cppcheck (about the mutex above)
        std::condition_variable cv;
        std::unique_lock<std::mutex> lock{mtx};
        unsigned callCounter{0};
        std::unique_ptr<ITimer> timer{ITimerFactory::getFactory()->createTimer(
            std::chrono::milliseconds{30},
            [&]()
            {
                std::unique_lock<std::mutex> lock{mtx};
                ++callCounter;
                if (callCounter == 1)
                {
                    throw std::runtime_error("timer callback failure");
                }
                cv.notify_one();
            },
            TimerType::PERIODIC)};
        cv.wait_for(lock, kEnoughTimeForTestToComplete, [&] { return callCounter >= 2; });
        EXPECT_GE(callCounter, 2);
        EXPECT_TRUE(timer->isActive());
    }
}

TEST(TimerTests, ShouldFireConcurrentTimersInTimeoutOrder)
{
    std::mutex mtx;
    { // This scope is required to suppress a false warning from cppcheck (about the mutex above)
        std::condition_variable cv;
        std::unique_lock<std::mutex> lock{mtx};
        std::vector<int> firedOrder;
        auto makeCallback = [&](int id)
        {
            return [&, id]()
            {
                std::unique_lock<std::mutex> lock{mtx};
                firedOrder.push_back(id);
                cv.notify_one();
            };
        };
        std::unique_ptr<ITimer> slowTimer{
            ITimerFactory::getFactory()->createTimer(std::chrono::milliseconds{60}, makeCallback(2))};
        std::unique_ptr<ITimer> fastTimer{
            ITimerFactory::getFactory()->createTimer(std::chrono::milliseconds{20}, makeCallback(1))};
        cv.wait_for(lock, kEnoughTimeForTestToComplete, [&] { return firedOrder.size() >= 2; });
        EXPECT_EQ(firedOrder, (std::vector<int>{1, 2}));
    }
}

TEST(TimerTests, ShouldTimeoutLowLatencyTimer)
{
    std::mutex mtx;
    {
        std::condition_variable cv;
        std::unique_lock<std::mutex> lock{mtx};
        bool callFlag{false};
        std::unique_ptr<ITimer> timer{ITimerFactory::getFactory()->createTimer(
            std::chrono::milliseconds{10},
            [&]()
            {
                std::unique_lock<std::mutex> lock{mtx};
                callFlag = true;
                cv.notify_one();
            },
            TimerType::ONE_SHOT_LOW_LATENCY)};
        EXPECT_TRUE(timer->isActive());
        cv.wait_for(lock, kEnoughTimeForTestToComplete, [&]() { return callFlag; });
        EXPECT_TRUE(callFlag);
        EXPECT_FALSE(timer->isActive());
    }
}

TEST(TimerTests, ShouldCancelLowLatencyTimer)
{
    std::atomic_bool callFlag{false};
    std::unique_ptr<ITimer> timer{
        ITimerFactory::getFactory()
            ->createTimer(std::chrono::milliseconds{100}, [&]() { callFlag = true; }, TimerType::ONE_SHOT_LOW_LATENCY)};
    EXPECT_TRUE(timer->isActive());
    timer->cancel();
    EXPECT_FALSE(timer->isActive());
    EXPECT_FALSE(callFlag);
}

TEST(TimerTests, LowLatencyTimerIsNotBlockedBySlowSharedTimerCallback)
{
    std::mutex mtx;
    std::condition_variable cv;
    bool releaseSlowCallback{false};
    bool lowLatencyFired{false};

    std::unique_ptr<ITimer> slowTimer{
        ITimerFactory::getFactory()->createTimer(std::chrono::milliseconds{1},
                                                 [&]()
                                                 {
                                                     std::unique_lock<std::mutex> lock{mtx};
                                                     cv.wait_for(lock, kEnoughTimeForTestToComplete,
                                                                 [&]() { return releaseSlowCallback; });
                                                 })};
    std::this_thread::sleep_for(std::chrono::milliseconds{10});
    std::unique_ptr<ITimer> lowLatencyTimer{ITimerFactory::getFactory()->createTimer(
        std::chrono::milliseconds{5},
        [&]()
        {
            std::unique_lock<std::mutex> lock{mtx};
            lowLatencyFired = true;
            cv.notify_all();
        },
        TimerType::ONE_SHOT_LOW_LATENCY)};
    {
        std::unique_lock<std::mutex> lock{mtx};
        cv.wait_for(lock, std::chrono::milliseconds{100}, [&]() { return lowLatencyFired; });
        EXPECT_TRUE(lowLatencyFired);
        releaseSlowCallback = true;
    }
    cv.notify_all();
}
