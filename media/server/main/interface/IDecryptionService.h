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

#ifndef FIREBOLT_RIALTO_SERVER_I_DECRYPTION_SERVICE_H_
#define FIREBOLT_RIALTO_SERVER_I_DECRYPTION_SERVICE_H_

#include "DecryptionStatus.h"
#include "MediaCommon.h"
#include <chrono>
#include <cstdint>
#include <functional>
#include <gst/gst.h>
#include <memory>
#include <vector>

namespace firebolt::rialto::server
{
class IDecryptionServiceClient
{
public:
    virtual ~IDecryptionServiceClient() = default;

    /**
     * @brief Callback for key status change.
     *
     * @param[in] key      : The key that changed the status.
     * @param[in] status   : The new key status.
     */
    virtual void onKeyStatusChanged(const std::vector<uint8_t> &key, KeyStatus status) = 0;
};

class IDecryptionServiceSubscription
{
public:
    virtual ~IDecryptionServiceSubscription() = default;
};

class IDecryptionService
{
public:
    virtual ~IDecryptionService() = default;

    /**
     * @brief Decrypts the buffer.
     *
     * Encryption metadata shall be attached to the encrypted buffer as protection meta prior to this call.
     *
     * @param[in] keySessionId    : The session id for the session.
     * @param[in] encrypted       : Gstreamer buffer containing encrypted data and related meta data. If applicable,
     *                              decrypted data will be stored here after this call returns.
     * @param[in] caps            : The gst caps of buffer.
     *
     * @retval an error status.
     */
    virtual wrappers::DecryptionStatus decrypt(int32_t keySessionId, GstBuffer *encrypted, GstCaps *caps) = 0;

    /**
     * @brief Decrypts vector of buffers.
     *
     * Encryption metadata shall be attached to the encrypted buffers as protection meta prior to this call.
     *
     * @param[in] keySessionId    : The session id for the session.
     * @param[in] bufferVec       : Vector of gstreamer buffers containing encrypted data and related meta data.
     *                              If applicable, decrypted data will be stored here after this call returns.
     * @param[in] caps            : The gst caps of buffer.
     *
     * @retval an error status.
     */
    virtual wrappers::DecryptionStatus decryptMulti(int32_t keySessionId, std::vector<GstBuffer *> &bufferVec,
                                                    GstCaps *caps) = 0;

    /**
     * @brief Checks if the functions from open_cdm_ext.h are in use. Usually true for Netflix Playready KeySystem
     *
     * @param[in] keySessionId    : The session id for the session.
     *
     * @retval true if an extended interface is used
     */
    virtual bool isExtendedInterfaceUsed(int32_t keySessionId) = 0;

    /**
     * @brief Checks if the batch decryption is supported - open_cdm adapter has multidecryption function.
     *
     * @retval true if an batch decryption is supported
     */
    virtual bool isBatchDecryptionSupported() = 0;

    /**
     * @brief Initializes the decryption context of a session via (unused Key ID).
     *        Some applications (e.g. Netflix) require to call this function for some DRM
     *        systems (e.g. PlayReady 2.0).
     *
     * @param[in] keySessionId    : The session id for the session.
     * @param[in] keyId           : The key for the session.
     *
     * @retval an error status
     */
    virtual MediaKeyErrorStatus selectKeyId(int32_t keySessionId, const std::vector<uint8_t> &keyId) = 0;

    /**
     * @brief Increments the usage counter of the session. If the usage counter does not reach 0, session cannot be closed.
     *
     * @param[in] keySessionId    : The session id for the session.
     */
    virtual void incrementSessionIdUsageCounter(int32_t keySessionId) = 0;

    /**
     * @brief Decrements the usage counter of the session. If the usage counter does not reach 0, session cannot be closed.
     *
     * @param[in] keySessionId    : The session id for the session.
     */
    virtual void decrementSessionIdUsageCounter(int32_t keySessionId) = 0;

    /**
     * @brief Subscribes for key status change notifications.
     *
     * @param[in]  keySessionId   : The session id for the session.
     * @param[in]  key            : The key for the session.
     * @param[in]  client         : The decryption service client.
     * @param[out] currentState   : The current state of the key.
     *
     * @retval a RAII subscription object, unsubscribe will be called when the object is destroyed.
     */
    virtual std::unique_ptr<IDecryptionServiceSubscription> subscribeForKeyStatusChange(int32_t keySessionId,
                                                                                        const std::vector<uint8_t> &key,
                                                                                        IDecryptionServiceClient *client,
                                                                                        KeyStatus &currentState) = 0;

    /**
     * @brief Gets the time to wait for a usable key before retrying decryption, when output is restricted.
     *
     * @retval the decryption wait time.
     */
    virtual std::chrono::milliseconds getDecryptionWaitTime() const = 0;

    /**
     * @brief Gets the max number of decryption attempts, when output is restricted, before the frame is dropped.
     *
     * @retval the max number of decryption retries.
     */
    virtual unsigned int getDecryptionMaxRetries() const = 0;
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_I_DECRYPTION_SERVICE_H_
