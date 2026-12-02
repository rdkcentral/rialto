/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2025 Sky UK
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

#include "FlushOnPrerollController.h"
#include <chrono>
#include <gtest/gtest.h>
#include <thread>

using firebolt::rialto::MediaSourceType;
using firebolt::rialto::server::FlushOnPrerollController;

class FlushOnPrerollControllerTest : public ::testing::Test
{
protected:
    FlushOnPrerollController m_sut;
};

TEST_F(FlushOnPrerollControllerTest, shouldNotWaithWhenNoFlushSet)
{
    m_sut.waitIfRequired(MediaSourceType::AUDIO);
    // No deadlock here
}

TEST_F(FlushOnPrerollControllerTest, shouldNotWaitWhenNotPrerolled)
{
    m_sut.setTargetState(GST_STATE_PLAYING);
    m_sut.setFlushing(MediaSourceType::AUDIO);
    m_sut.waitIfRequired(MediaSourceType::AUDIO);
    // No deadlock here
}

TEST_F(FlushOnPrerollControllerTest, shouldNotWaitWhenReset)
{
    m_sut.setTargetState(GST_STATE_PLAYING);
    m_sut.setFlushing(MediaSourceType::AUDIO);
    m_sut.stateReached(GST_STATE_PAUSED);
    m_sut.reset();
    m_sut.waitIfRequired(MediaSourceType::AUDIO);
    // No deadlock here
}

TEST_F(FlushOnPrerollControllerTest, shouldNotWaitWhenPrerolling)
{
    m_sut.setTargetState(GST_STATE_PLAYING);
    m_sut.setFlushing(MediaSourceType::AUDIO);
    m_sut.setPrerolling();
    m_sut.waitIfRequired(MediaSourceType::AUDIO);
    // No deadlock here
}

TEST_F(FlushOnPrerollControllerTest, shouldNotWaitWhenPreviousProcedureIsFinished)
{
    m_sut.setTargetState(GST_STATE_PLAYING);
    m_sut.setFlushing(MediaSourceType::AUDIO);
    m_sut.stateReached(GST_STATE_PAUSED);
    m_sut.stateReached(GST_STATE_PLAYING);
    m_sut.waitIfRequired(MediaSourceType::AUDIO);
    // No deadlock here
}

TEST_F(FlushOnPrerollControllerTest, shouldNotWaitWithVideoFlushWhenOnlyAudioIsOngoing)
{
    m_sut.setTargetState(GST_STATE_PLAYING);
    m_sut.setFlushing(MediaSourceType::AUDIO);
    m_sut.stateReached(GST_STATE_PAUSED);
    m_sut.waitIfRequired(MediaSourceType::VIDEO);
    // No deadlock here
}

TEST_F(FlushOnPrerollControllerTest, shouldWaitForAudioFlushFinish)
{
    m_sut.setTargetState(GST_STATE_PLAYING);
    m_sut.setFlushing(MediaSourceType::AUDIO);
    m_sut.stateReached(GST_STATE_PAUSED);
    std::thread waitThread([this]() { m_sut.waitIfRequired(MediaSourceType::AUDIO); });
    m_sut.stateReached(GST_STATE_PLAYING);
    waitThread.join();
    // No deadlock here
}

TEST_F(FlushOnPrerollControllerTest, shouldNotBlockForeverWhenPreviousFlushNeverSettles)
{
    // Target PLAYING is never reached after the audio flush, which is the deadlock seen on device.
    m_sut.setTargetState(GST_STATE_PLAYING);
    m_sut.setFlushing(MediaSourceType::AUDIO);
    m_sut.stateReached(GST_STATE_PAUSED);

    const auto start = std::chrono::steady_clock::now();
    m_sut.waitIfRequired(MediaSourceType::AUDIO);
    const auto elapsed = std::chrono::steady_clock::now() - start;

    // Returns after the bounded wait instead of hanging
    EXPECT_GE(elapsed, std::chrono::milliseconds(900));
    EXPECT_LT(elapsed, std::chrono::seconds(5));

    // Stale flag was dropped, so a subsequent flush does not wait again
    const auto start2 = std::chrono::steady_clock::now();
    m_sut.waitIfRequired(MediaSourceType::AUDIO);
    EXPECT_LT(std::chrono::steady_clock::now() - start2, std::chrono::milliseconds(500));
}
