/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
 * Copyright 2026 Liberty Global Service B.V.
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

#include "MediaKeysTestBase.h"

class RialtoServerMediaKeysDecryptMultiTest : public MediaKeysTestBase
{
protected:
    GstBuffer m_encrypted1{};
    GstBuffer m_encrypted2{};
    std::vector<GstBuffer *> m_bufferVec{&m_encrypted1, &m_encrypted2};
    GstCaps m_caps{};

    RialtoServerMediaKeysDecryptMultiTest()
    {
        createMediaKeys(kWidevineKeySystem);
        createKeySession(kWidevineKeySystem);
    }
    ~RialtoServerMediaKeysDecryptMultiTest() { destroyMediaKeys(); }
};

/**
 * Test that DecryptMulti can decrypt buffers successfully.
 */
TEST_F(RialtoServerMediaKeysDecryptMultiTest, Success)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_mediaKeySessionMock, decryptMulti(m_bufferVec, &m_caps)).WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(wrappers::DecryptionStatus::OK, m_mediaKeys->decryptMulti(m_kKeySessionId, m_bufferVec, &m_caps));
}

/**
 * Test that DecryptMulti fails if the key session does not exist.
 */
TEST_F(RialtoServerMediaKeysDecryptMultiTest, SessionDoesNotExistFailure)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_EQ(wrappers::DecryptionStatus::INVALID_SESSION,
              m_mediaKeys->decryptMulti(m_kKeySessionId + 1, m_bufferVec, &m_caps));
}

/**
 * Test that DecryptMulti fails if the session api fails.
 */
TEST_F(RialtoServerMediaKeysDecryptMultiTest, DecryptFailure)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_mediaKeySessionMock, decryptMulti(m_bufferVec, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::FAIL));

    EXPECT_EQ(wrappers::DecryptionStatus::FAIL, m_mediaKeys->decryptMulti(m_kKeySessionId, m_bufferVec, &m_caps));
}
