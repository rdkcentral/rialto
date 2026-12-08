/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2022 Sky UK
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

#ifndef FIREBOLT_RIALTO_SERVER_MEDIA_KEY_SESSION_MOCK_H_
#define FIREBOLT_RIALTO_SERVER_MEDIA_KEY_SESSION_MOCK_H_

#include "IMediaKeySession.h"
#include <gmock/gmock.h>
#include <memory>
#include <string>
#include <vector>

namespace firebolt::rialto::server
{
class MediaKeySessionMock : public IMediaKeySession
{
public:
    MOCK_METHOD(MediaKeyErrorStatus, generateRequest,
                (InitDataType initDataType, const std::vector<uint8_t> &initData, const LimitedDurationLicense &ldlState),
                (override));
    MOCK_METHOD(MediaKeyErrorStatus, loadSession, (const std::string &cdmKeySessionId), (override));
    MOCK_METHOD(MediaKeyErrorStatus, updateSession, (const std::vector<uint8_t> &responseData), (override));
    MOCK_METHOD(wrappers::DecryptionStatus, decrypt, (GstBuffer * encrypted, GstCaps *caps), (override));
    MOCK_METHOD(wrappers::DecryptionStatus, decryptMulti, (std::vector<GstBuffer *> & bufferVec, GstCaps *caps),
                (override));
    MOCK_METHOD(MediaKeyErrorStatus, closeKeySession, (), (override));
    MOCK_METHOD(MediaKeyErrorStatus, removeKeySession, (), (override));
    MOCK_METHOD(MediaKeyErrorStatus, getCdmKeySessionId, (std::string & cdmKeySessionId), (override));
    MOCK_METHOD(bool, containsKey, (const std::vector<uint8_t> &keyId), (override));
    MOCK_METHOD(MediaKeyErrorStatus, setDrmHeader, (const std::vector<uint8_t> &requestData), (override));
    MOCK_METHOD(MediaKeyErrorStatus, getLastDrmError, (uint32_t & errorCode), (override));
    MOCK_METHOD(MediaKeyErrorStatus, selectKeyId, (const std::vector<uint8_t> &keyId), (override));
    MOCK_METHOD(void, subscribeForKeyStatusChange,
                (const std::vector<uint8_t> &key, IDecryptionServiceClient *client, KeyStatus &currentState), (override));
    MOCK_METHOD(void, unsubscribeFromKeyStatusChange,
                (const std::vector<uint8_t> &key, IDecryptionServiceClient *client), (override));
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_MEDIA_KEY_SESSION_MOCK_H_
