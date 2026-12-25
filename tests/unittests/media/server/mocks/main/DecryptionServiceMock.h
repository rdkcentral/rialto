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

#ifndef FIREBOLT_RIALTO_SERVER_DECRYPTION_SERVICE_MOCK_H_
#define FIREBOLT_RIALTO_SERVER_DECRYPTION_SERVICE_MOCK_H_

#include "IDecryptionService.h"
#include <gmock/gmock.h>
#include <memory>
#include <vector>

namespace firebolt::rialto::server
{
struct DecryptionServiceSubscriptionMock : public IDecryptionServiceSubscription
{
};

class DecryptionServiceClientMock : public IDecryptionServiceClient
{
public:
    MOCK_METHOD(void, onKeyStatusChanged, (const std::vector<uint8_t> &key, KeyStatus status), (override));
};

class DecryptionServiceMock : public IDecryptionService
{
public:
    MOCK_METHOD(wrappers::DecryptionStatus, decrypt, (int32_t keySessionId, GstBuffer *encrypted, GstCaps *caps),
                (override));
    MOCK_METHOD(wrappers::DecryptionStatus, decryptMulti,
                (int32_t keySessionId, std::vector<GstBuffer *> &bufferVec, GstCaps *caps), (override));
    MOCK_METHOD(bool, isExtendedInterfaceUsed, (int32_t keySessionId), (override));
    MOCK_METHOD(bool, isBatchDecryptionSupported, (), (override));
    MOCK_METHOD(MediaKeyErrorStatus, selectKeyId, (int32_t keySessionId, const std::vector<uint8_t> &keyId), (override));
    MOCK_METHOD(void, incrementSessionIdUsageCounter, (int32_t keySessionId), (override));
    MOCK_METHOD(void, decrementSessionIdUsageCounter, (int32_t keySessionId), (override));
    MOCK_METHOD(std::unique_ptr<IDecryptionServiceSubscription>, subscribeForKeyStatusChange,
                (int32_t keySessionId, const std::vector<uint8_t> &key, IDecryptionServiceClient *client,
                 KeyStatus &currentState),
                (override));
    MOCK_METHOD(std::chrono::milliseconds, getDecryptionWaitTime, (), (const, override));
    MOCK_METHOD(unsigned int, getDecryptionMaxRetries, (), (const, override));
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_DECRYPTION_SERVICE_MOCK_H_
