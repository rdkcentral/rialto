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

#include "DecryptionServiceMock.h"
#include "MediaKeysTestBase.h"

class RialtoServerMediaKeysSubscribeForKeyStatusChangeTest : public MediaKeysTestBase
{
protected:
    const std::vector<uint8_t> m_key{1, 2, 3};
    firebolt::rialto::server::DecryptionServiceClientMock m_client;
    firebolt::rialto::KeyStatus m_currentState{KeyStatus::USABLE};

    RialtoServerMediaKeysSubscribeForKeyStatusChangeTest()
    {
        createMediaKeys(kNetflixKeySystem);
        createKeySession(kNetflixKeySystem);
    }
    ~RialtoServerMediaKeysSubscribeForKeyStatusChangeTest() { destroyMediaKeys(); }
};

/**
 * Test that subscribeForKeyStatusChange finishes successfully.
 */
TEST_F(RialtoServerMediaKeysSubscribeForKeyStatusChangeTest, Success)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_mediaKeySessionMock, subscribeForKeyStatusChange(m_key, &m_client, m_currentState))
        .WillOnce(Return(std::make_unique<firebolt::rialto::server::DecryptionServiceSubscriptionMock>()));

    EXPECT_NE(nullptr, m_mediaKeys->subscribeForKeyStatusChange(m_kKeySessionId, m_key, &m_client, m_currentState));
}

/**
 * Test that subscribeForKeyStatusChange fails if the key session does not exsist.
 */
TEST_F(RialtoServerMediaKeysSubscribeForKeyStatusChangeTest, SessionDoesNotExistFailure)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_EQ(nullptr, m_mediaKeys->subscribeForKeyStatusChange(m_kKeySessionId + 1, m_key, &m_client, m_currentState));
}

/**
 * Test that subscribeForKeyStatusChange fails if the session api fails.
 */
TEST_F(RialtoServerMediaKeysSubscribeForKeyStatusChangeTest, getLastDrmErrorFailure)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_mediaKeySessionMock, subscribeForKeyStatusChange(m_key, &m_client, m_currentState))
        .WillOnce(Return(nullptr));

    EXPECT_EQ(nullptr, m_mediaKeys->subscribeForKeyStatusChange(m_kKeySessionId, m_key, &m_client, m_currentState));
}
