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

#ifndef FIREBOLT_RIALTO_SERVER_GST_DECRYPTOR_PRIVATE_H_
#define FIREBOLT_RIALTO_SERVER_GST_DECRYPTOR_PRIVATE_H_

#include "IDecryptionService.h"
#include "IGlibWrapper.h"
#include "IGstProtectionMetadataHelper.h"
#include "IGstWrapper.h"
#include <atomic>
#include <condition_variable>
#include <functional>
#include <gst/gst.h>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace firebolt::rialto::server
{
class GstRialtoDecryptorPrivate : public IDecryptionServiceClient
{
public:
    /**
     * @brief The constructor.

     * @param[in] parentElement         : The parent decryptor element.
     * @param[in] gstWrapperFactory     : The gstreamer wrapper factory.
     * @param[in] glibWrapperFactory    : The glib wrapper factory.
     */
    GstRialtoDecryptorPrivate(GstElement *parentElement,
                              const std::shared_ptr<firebolt::rialto::wrappers::IGstWrapperFactory> &gstWrapperFactory,
                              const std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapperFactory> &glibWrapperFactory);

    /**
     * @brief The destructor.
     */
    ~GstRialtoDecryptorPrivate() override;

    /**
     * @brief Decrypts the gst buffer.
     *
     * @param[in] buffer   : The gst buffer to decrypt.
     * @param[in] caps     : The gst caps of buffer.
     *
     * @retval the gst flow return status.
     */
    GstFlowReturn decrypt(GstBuffer *buffer, GstCaps *caps);

    /**
     * @brief Set the decryption service object.
     *
     * @param[in] decryptionService     : The service that performs decryption.
     */
    void setDecryptionService(IDecryptionService *decryptionService);

    /**
     * @brief Set the protection metadata object
     *
     * @param[in] metadataWrapper     : The protection metadata object
     */
    void setProtectionMetadataWrapper(std::unique_ptr<IGstProtectionMetadataHelper> &&metadataWrapper);

    /**
     * @brief Informs GstRialtoDecryptorPrivate that state change to null was requested
     */
    void onStateChangeToNull();

    /**
     * @brief Informs GstRialtoDecryptorPrivate that state change to paused was requested
     */
    void onStateChangeToPaused();

    /**
     * @brief Informs GstRialtoDecryptorPrivate that the flush has started
     */
    void onFlushStart();

    /**
     * @brief Informs GstRialtoDecryptorPrivate that the flush has stopped
     */
    void onFlushStop();

    /**
     * @brief Callback for key status change.
     *
     * @param[in] key      : The key that changed the status.
     * @param[in] status   : The new key status.
     */
    void onKeyStatusChanged(const std::vector<uint8_t> &key, KeyStatus status) override;

    /**
     * @brief Subscribes for a key status change if needed
     *
     * @param[in] keySessionId : The session id
     * @param[in] key          : The key that we need to subscribe for
     *
     * @retval true if already subscribed or subscription succeeded
     */
    bool subscribeForKeyStatusChange(int32_t keySessionId, const std::vector<uint8_t> &key);

protected:
    /**
     * @brief The result of the decryption with retries.
     */
    enum class DecryptResult
    {
        OK,                ///< Decryption successful
        FAILED,            ///< Decryption failed, the frames shall be dropped and the failure reported
        OUTPUT_RESTRICTED, ///< HDCP output restricted after all retries, the frames shall be dropped silently
        FLUSHING           ///< The flush was started during the wait for the usable key
    };

    /**
     * @brief Decrypts with the retries, waiting for the usable key when subscribed for its status changes.
     *
     * Retries OUTPUT_RESTRICTED up to the max decryption retries and KEY_NOT_USABLE until the key becomes usable.
     * Posts the HDCP output restricted and restored messages.
     *
     * @param[in] decryptionService   : The service used for the decryption.
     * @param[in] keyStatusSubscribed : True if subscribed for the current key status changes.
     * @param[in] decryptFunction     : The function that performs a single decryption attempt.
     *
     * @retval the decryption result.
     */
    DecryptResult decryptWithRetries(IDecryptionService &decryptionService, bool keyStatusSubscribed,
                                     const std::function<firebolt::rialto::wrappers::DecryptionStatus()> &decryptFunction);

    /**
     * @brief Creates the protection meta structure.
     *
     * @param[in]  protectionData   : The rialto protection data.
     *
     * @retval the gst structure of the protection meta.
     */
    GstStructure *createProtectionMetaInfo(GstRialtoProtectionData *protectionData);

    /**
     * @brief Posts a non-fatal warning message, that decryption failed and frames are dropped.
     *
     * @param[in] message : The warning message.
     */
    void postDecryptWarning(const std::string &message);

protected:
    /**
     * @brief The parent decryptor element.
     */
    GstElement *m_decryptorElement;

    /**
     * @brief The service to perform decryption.
     */
    IDecryptionService *m_decryptionService;

    /**
     * @brief The gstreamer wrapper object.
     */
    std::shared_ptr<firebolt::rialto::wrappers::IGstWrapper> m_gstWrapper;

    /**
     * @brief The glib wrapper object.
     */
    std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapper> m_glibWrapper;

    /**
     * @brief The protection metadata object
     */
    std::unique_ptr<IGstProtectionMetadataHelper> m_metadataWrapper;

private:
    /**
     * @brief Posts an application message, that HDCP output protection failed.
     */
    void postHdcpFailure();

    /**
     * @brief Posts an application message, that HDCP output is restricted and protected frames are dropped.
     */
    void postHdcpOutputRestricted();

    /**
     * @brief The flag indicating if the output restricted error occurred in the previous decryption attempt.
     */
    bool m_hdcpOutputRestricted{false};

    /**
     * @brief The flag indicating if the output restricted message was already posted for the current restriction.
     */
    bool m_hdcpRestrictedNotified{false};

    /**
     * @brief The mutex to synchronize the access to the key state
     */
    std::mutex m_keyStateMutex;

    /**
     * @brief The condition variable to synchronize the access to the key state
     */
    std::condition_variable m_keyStateCv;

    /**
     * @brief The current key used for decryption
     */
    std::vector<uint8_t> m_currentKey;

    /**
     * @brief The state of the key that is currently used for decryption.
     */
    KeyStatus m_currentKeyState{KeyStatus::USABLE};
    std::map<std::vector<uint8_t>, std::pair<KeyStatus, std::unique_ptr<IDecryptionServiceSubscription>>> m_keyStates;

    /**
     * @brief The flag indicating if the state change to NULL was requested or we are shutting down
     */
    std::atomic<bool> m_stopping{false};

    /**
     * @brief The flag indicating if we are flushing
     */
    std::atomic<bool> m_flushing{false};
};
}; // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_GST_DECRYPTOR_PRIVATE_H_
