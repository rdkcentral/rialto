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

#ifndef FIREBOLT_RIALTO_WRAPPERS_I_OCDM_SESSION_H_
#define FIREBOLT_RIALTO_WRAPPERS_I_OCDM_SESSION_H_

#include "DecryptionStatus.h"
#include <MediaCommon.h>
#include <gst/gst.h>
#include <memory>
#include <stdint.h>
#include <string>
#include <vector>

namespace firebolt::rialto::wrappers
{
class IOcdmSession
{
public:
    IOcdmSession() = default;
    virtual ~IOcdmSession() = default;

    IOcdmSession(const IOcdmSession &) = delete;
    IOcdmSession &operator=(const IOcdmSession &) = delete;
    IOcdmSession(IOcdmSession &&) = delete;
    IOcdmSession &operator=(IOcdmSession &&) = delete;

    /**
     * @brief Construct an ocdm session.
     *
     * @param[in]  sessionType   : The session type.
     * @param[in]  initDataType  : The init data type.
     * @param[in]  initData      : The init data pointer.
     * @param[in]  initDataSize  : The size of the init data pointed too by initData.
     * @param[in]  CDMData       : The CDM data pointer.
     * @param[in]  cdmDataLength : The size of the CDM data pointed too by CDMData.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus constructSession(KeySessionType sessionType, InitDataType initDataType,
                                                 const uint8_t initData[], uint32_t initDataSize,
                                                 const uint8_t cdmData[] = nullptr, const uint16_t cdmDataLength = 0) = 0;

    /**
     * @brief Gets challenge data for session.
     *
     * If this API is called without challenge of nullptr, the challengeSize will
     * still be returned successfully.
     *
     * @param[in]   isLDL           : Is this an LDL.
     * @param[out]  challenge       : The chanllenge for the session.
     * @param[out]  challengeSize   : The size of the challenge.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus getChallengeData(bool isLDL, uint8_t *challenge, uint32_t *challengeSize) = 0;

    /**
     * @brief Stores license challenge data for session.
     *
     * @param[in]  challenge        : The challenge data pointer.
     * @param[in]  challengeSize    : The challenge size.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus storeLicenseData(const uint8_t challenge[], uint32_t challengeSize) = 0;

    /**
     * @brief Loads the data of the key session.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus load() = 0;

    /**
     * @brief Process a key session response.
     *
     * @param[in]  response     : The response data pointer.
     * @param[in]  responseSize : The response size.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus update(const uint8_t response[], uint32_t responseSize) = 0;

    /**
     * @brief Decrypts the buffer.
     *
     * @param[in]  encrypted        : Gstreamer buffer containing encrypted data and related meta data. If applicable,
     *                                decrypted data will be stored here after this call returns.
     * @param[in] caps              : The gst caps of buffer.
     *
     * @retval the return status.
     */
    virtual DecryptionStatus decryptBuffer(GstBuffer *encrypted, GstCaps *caps) = 0;

    /**
     * @brief Decrypts the buffer.
     *
     * @param[in]  bufferVec        : Vector of gstreamer buffers containing encrypted data and related meta data. If
     * applicable, decrypted data will be stored here after this call returns.
     * @param[in] caps              : The gst caps shared by all buffers.
     *
     * @retval the return status.
     */
    virtual DecryptionStatus decryptBufferMulti(std::vector<GstBuffer *> &bufferVec, GstCaps *caps) = 0;

    /**
     * @brief Removes all data related to a session.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus remove() = 0;

    /**
     * @brief Closes a session.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus close() = 0;

    /**
     * @brief Cancels a challenge data in progress.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus cancelChallengeData() = 0;

    /**
     * @brief Deinitializes the decryption context of a session.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus cleanDecryptContext() = 0;

    /**
     * @brief Destructs the session.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus destructSession() = 0;

    /**
     * @brief Get the status of the key in the session.
     *
     * @param[in]  keyId        : The key id buffer.
     * @param[in]  keyIdLength  : The length of the key id buffer.
     *
     * @retval the return status.
     */
    virtual KeyStatus getStatus(const uint8_t keyId[], const uint8_t keyIdLength) = 0;

    /**
     * @brief Get the internal CDM key session ID
     *
     * @param[out]  cdmKeySessionId  : The internal CDM key session ID
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus getCdmKeySessionId(std::string &cdmKeySessionId) = 0;

    /**
     * @brief Selects the specified keyId for the key session. Netflix specific API.
     *
     * @param[out]  keyLength : The size of key id
     * @param[out]  keyId     : The key id to select.
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus selectKeyId(uint8_t keyLength, const uint8_t keyId[]) = 0;

    /**
     * @brief Returns true if the Key Session object contains the specified key.
     *
     * @param[out]  keyId     : The key id to check.
     * @param[out]  keyIdSize : The size of key id
     *
     * @retval true if it contains the key.
     */
    virtual uint32_t hasKeyId(const uint8_t keyId[], const uint8_t keyIdSize) = 0;

    /**
     * @brief Set DRM Header for a key session
     *
     * @param[out]  drmHeader     : The drm header to be set
     * @param[out]  drmHeaderSize : The size of drm header
     *
     * @retval the return status.
     */
    virtual MediaKeyErrorStatus setDrmHeader(const uint8_t drmHeader[], uint32_t drmHeaderSize) = 0;

    /**
     * @brief Get the last cdm specific DRM error code
     *
     * @param[out] errorCode : the error code.
     *
     * @retval the return status value.
     */
    virtual MediaKeyErrorStatus getLastDrmError(uint32_t &errorCode) = 0;
};

}; // namespace firebolt::rialto::wrappers

#endif // FIREBOLT_RIALTO_WRAPPERS_I_OCDM_SESSION_H_
