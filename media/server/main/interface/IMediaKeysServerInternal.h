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

#ifndef FIREBOLT_RIALTO_SERVER_I_MEDIA_KEYS_SERVER_INTERNAL_H_
#define FIREBOLT_RIALTO_SERVER_I_MEDIA_KEYS_SERVER_INTERNAL_H_

/**
 * @file IMediaKeysServerInternal.h
 *
 * The definition of the IMediaKeys interface.
 *
 * This interface defines the server internal API of Rialto for EME decryption of AV content.
 */

#include "DecryptionStatus.h"
#include "IDecryptionService.h"
#include "IHeartbeatHandler.h"
#include "IMainThread.h"
#include "IMediaKeys.h"
#include "MediaCommon.h"
#include <cstdint>
#include <functional>
#include <gst/gst.h>
#include <memory>
#include <string>
#include <vector>

namespace firebolt::rialto::server
{
class IMediaKeysServerInternal;
/**
 * @brief IMediaKeysServerInternal factory class, returns a concrete implementation of IMediaKeysServerInternal
 */
class IMediaKeysServerInternalFactory : public IMediaKeysFactory
{
public:
    IMediaKeysServerInternalFactory() = default;
    ~IMediaKeysServerInternalFactory() override = default;

    /**
     * @brief Create a IMediaKeysServerInternalFactory instance.
     *
     * @retval the factory instance or null on error.
     */
    static std::shared_ptr<IMediaKeysServerInternalFactory> createFactory();

    /**
     * @brief IMediaKeysServerInternal factory method, returns a concrete implementation of IMediaKeysServerInternal
     *
     * @param[in] keySystem : The key system for which to create a Media Keys instance
     * @param[in] mainThread : The main thread instance to be used by the media keys
     *
     * @retval the new media keys instance or null on error.
     */
    virtual std::unique_ptr<IMediaKeysServerInternal>
    createMediaKeysServerInternal(const std::string &keySystem, const std::shared_ptr<IMainThread> &mainThread) const = 0;
};

/**
 * @brief The definition of the IMediaKeysServerInternal interface.
 *
 * This interface defines the public API of Rialto for EME decryption of AV content
 * which should be implemented by Rialto Server.
 */
class IMediaKeysServerInternal : public IMediaKeys
{
public:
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
     * Encryption metadata shall be attached to the encrypted buffer as protection meta prior to this call.
     *
     * @param[in] keySessionId    : The session id for the session.
     * @param[in] bufferVec       : Vector of gstreamer buffers containing encrypted data and related meta data. If
     *                              applicable, decrypted data will be stored here after this call returns.
     * @param[in] caps            : The gst caps shared by all buffers.
     *
     * @retval an error status.
     */
    virtual wrappers::DecryptionStatus decryptMulti(int32_t keySessionId, std::vector<GstBuffer *> &bufferVec,
                                                    GstCaps *caps) = 0;

    /**
     * @brief Generates a licence request asynchronously.
     *
     * @param[in] keySessionId : The key session id for the session.
     * @param[in] initDataType : The init data type.
     * @param[in] initData     : The init data.
     * @param[in] ldlState     : The Limited Duration License state. Most of key systems do not need this parameter.
     * @param[in] onDone       : Callback called with the result on the media keys thread.
     */
    virtual void generateRequestAsync(int32_t keySessionId, InitDataType initDataType,
                                      const std::vector<uint8_t> &initData, const LimitedDurationLicense &ldlState,
                                      std::function<void(MediaKeyErrorStatus)> onDone) = 0;

    /**
     * @brief Checks, if MediaKeys main thread is not deadlocked
     *
     * @param[in] heartbeatHandler    : The heartbeat handler instance.
     *
     */
    virtual void ping(std::unique_ptr<IHeartbeatHandler> &&heartbeatHandler) = 0;

    /**
     * @brief Subscribes for key status change notifications.
     *
     * @param[in]  keySessionId   : The session id for the session.
     * @param[in]  key            : The key for the session.
     * @param[in]  client         : The decryption service client.
     * @param[out] currentState   : The current state of the key.
     */
    virtual void subscribeForKeyStatusChange(int32_t keySessionId, const std::vector<uint8_t> &key,
                                             IDecryptionServiceClient *client, KeyStatus &currentState) = 0;

    /**
     * @brief Unsubscribes from key status change notifications.
     *
     * @param[in] keySessionId : The session id for the session.
     * @param[in] key          : The subscribed key
     * @param[in] client       : The client to unsubscribe.
     */
    virtual void unsubscribeFromKeyStatusChange(int32_t keySessionId, const std::vector<uint8_t> &key,
                                                IDecryptionServiceClient *client) = 0;
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_I_MEDIA_KEYS_SERVER_INTERNAL_H_
