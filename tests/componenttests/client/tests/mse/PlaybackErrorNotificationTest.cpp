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

#include "ClientComponentTest.h"
#include <gtest/gtest.h>

namespace firebolt::rialto::client::ct
{
class PlaybackErrorNotificationTest : public ClientComponentTest
{
public:
    PlaybackErrorNotificationTest() : ClientComponentTest()
    {
        ClientComponentTest::startApplicationRunning();
        MediaPipelineTestMethods::startAudioVideoMediaSessionPrerollPaused();

        // Play
        MediaPipelineTestMethods::shouldPlay();
        MediaPipelineTestMethods::play();
        MediaPipelineTestMethods::shouldNotifyPlaybackStatePlaying();
        MediaPipelineTestMethods::sendNotifyPlaybackStatePlaying();
    }

    ~PlaybackErrorNotificationTest()
    {
        MediaPipelineTestMethods::endAudioVideoMediaSession();
        ClientComponentTest::stopApplication();
    }
};

/*
 * Component Test: PlaybackError Notification
 * Test Objective:
 *  Test the PlaybackError notification for all sources.
 *
 * Sequence Diagrams:
 * Non-fatal Errors - https://wiki.rdkcentral.com/display/ASP/Rialto+Playback+Design
 *
 * Test Setup:
 *  Language: C++
 *  Testing Framework: Google Test
 *  Components: MediaPipelineClient
 *
 * Test Initialize:
 *  Create memory region for the shared buffer.
 *  Create a server that handles Control IPC requests.
 *  Initalise the control state to running for this test application.
 *  Initalise a audio video media session playing.
 *
 * Test Steps:
 *  Step 1: Notify playback error audio
 *   Server notifies the client playback error for audio.
 *   Expect that the playback error notification is propagated to the client.
 *
 *  Step 2: Notify playback error video
 *   Server notify the client playback error for video.
 *   Expect that the playback error notification is propagated to the client.
 *
 * Test Tear-down:
 *  Terminate the media session.
 *  Memory region created for the shared buffer is closed.
 *  Server is terminated.
 *
 * Expected Results:
 *  PlaybackError notifications for audio or video are handled by rialto client and the information is sent to the application.
 *
 * Code:
 */
TEST_F(PlaybackErrorNotificationTest, notifications)
{
    // Step 1: Notify playback error audio
    MediaPipelineTestMethods::shouldNotifyPlaybackErrorAudio();
    MediaPipelineTestMethods::sendNotifyPlaybackErrorAudio();

    // Step 2: Notify playback error video
    MediaPipelineTestMethods::shouldNotifyPlaybackErrorVideo();
    MediaPipelineTestMethods::sendNotifyPlaybackErrorVideo();
}

/*
 * Component Test: Output restriction notifications
 * Test Objective:
 *  Test that output protection (HDCP) loss is reported as PlaybackError::OUTPUT_RESTRICTED and that its recovery is
 *  reported as notifyVideoData(true) / notifyAudioData(true), not as a playback error.
 *
 * Test Setup:
 *  Language: C++
 *  Testing Framework: Google Test
 *  Components: MediaPipelineClient
 *
 * Test Initialize:
 *  Initalise a audio video media session playing.
 *
 * Test Steps:
 *  Step 1: Notify output restricted video
 *   Server notifies the client OUTPUT_RESTRICTED for video.
 *   Expect that the notification is propagated to the client.
 *
 *  Step 2: Notify video data
 *   Server notifies the client that video data is available again.
 *   Expect that notifyVideoData(true) is propagated to the client.
 *
 *  Step 3: Notify audio data
 *   Server notifies the client that audio data is available again.
 *   Expect that notifyAudioData(true) is propagated to the client.
 *
 * Test Tear-down:
 *  Terminate the media session.
 *
 * Expected Results:
 *  Output restriction loss and recovery are propagated to the application.
 *
 * Code:
 */
TEST_F(PlaybackErrorNotificationTest, outputRestrictionNotifications)
{
    // Step 1: Notify output restricted video
    MediaPipelineTestMethods::shouldNotifyOutputRestrictedVideo();
    MediaPipelineTestMethods::sendNotifyOutputRestrictedVideo();

    // Step 2: Notify video data
    MediaPipelineTestMethods::shouldNotifyVideoData();
    MediaPipelineTestMethods::sendNotifyVideoData();

    // Step 3: Notify audio data
    MediaPipelineTestMethods::shouldNotifyAudioData();
    MediaPipelineTestMethods::sendNotifyAudioData();
}
} // namespace firebolt::rialto::client::ct
