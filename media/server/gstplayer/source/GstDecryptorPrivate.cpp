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

#include "GstDecryptorPrivate.h"
#include "GstProtectionMetadataHelperFactory.h"
#include "RialtoServerLogging.h"
#include <stdexcept>

namespace
{
inline GstDebugCategory *getDecryptorDebugCategory()
{
    static GstDebugCategory *category = []()
    {
        GstDebugCategory *result{nullptr};
        GST_DEBUG_CATEGORY_INIT(result, "rialtodecryptor", 0, "Decryptor for Rialto");
        return result;
    }();
    return category;
}
} // namespace
#define GST_CAT_DEFAULT getDecryptorDebugCategory()

namespace firebolt::rialto::server
{

namespace
{
const char *toString(const firebolt::rialto::CipherMode &cipherMode)
{
    switch (cipherMode)
    {
    case firebolt::rialto::CipherMode::CBCS:
    {
        return "cbcs";
    }
    case firebolt::rialto::CipherMode::CENC:
    {
        return "cenc";
    }
    case firebolt::rialto::CipherMode::CBC1:
    {
        return "cbc1";
    }
    case firebolt::rialto::CipherMode::CENS:
    {
        return "cens";
    }
    case firebolt::rialto::CipherMode::UNKNOWN:
    default:
    {
        return "unknown";
    }
    }
}
} // namespace

GstRialtoDecryptorPrivate::GstRialtoDecryptorPrivate(
    GstElement *parentElement, const std::shared_ptr<firebolt::rialto::wrappers::IGstWrapperFactory> &gstWrapperFactory,
    const std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapperFactory> &glibWrapperFactory)
    : m_decryptorElement(parentElement), m_decryptionService(nullptr)
{
    if ((!gstWrapperFactory) || (!(m_gstWrapper = gstWrapperFactory->getGstWrapper())))
    {
        throw std::runtime_error("Cannot create GstWrapper");
    }

    if ((!glibWrapperFactory) || (!(m_glibWrapper = glibWrapperFactory->getGlibWrapper())))
    {
        throw std::runtime_error("Cannot create GlibWrapper");
    }
}

GstRialtoDecryptorPrivate::~GstRialtoDecryptorPrivate()
{
    {
        std::lock_guard<std::mutex> lock(m_keyStateMutex);
        m_stopping = true;
    }
    m_keyStateCv.notify_one();
    std::vector<std::unique_ptr<IDecryptionServiceSubscription>> subscriptions;
    {
        std::lock_guard<std::mutex> lock(m_keyStateMutex);
        for (auto &entry : m_keyStates)
        {
            subscriptions.push_back(std::move(entry.second.second));
        }
    }
    // Unsubscribe outside the lock while callbacks can still safely access the map.
    subscriptions.clear();
}

GstFlowReturn GstRialtoDecryptorPrivate::decrypt(GstBuffer *buffer, GstCaps *caps)
{
    GstRialtoProtectionData *protectionData = m_metadataWrapper->getProtectionMetadataData(buffer);
    GstFlowReturn returnStatus = GST_BASE_TRANSFORM_FLOW_DROPPED; // By default drop frame on failure
    if (!protectionData)
    {
        GST_TRACE_OBJECT(m_decryptorElement, "Clear sample");
        returnStatus = GST_FLOW_OK;
    }
    else
    {
        IDecryptionService *decryptionService{m_decryptionService};
        if (!decryptionService)
        {
            GST_ERROR_OBJECT(m_decryptorElement, "No decryption service object");
        }
        else
        {
            if (protectionData->cipherMode == firebolt::rialto::CipherMode::CBC1 ||
                protectionData->cipherMode == firebolt::rialto::CipherMode::CENS)
            {
                GST_WARNING_OBJECT(m_decryptorElement, "Untested cipher mode '%s'", toString(protectionData->cipherMode));
            }

            if (protectionData->encryptionPatternSet)
            {
                if (protectionData->cipherMode == firebolt::rialto::CipherMode::CENC ||
                    protectionData->cipherMode == firebolt::rialto::CipherMode::CBC1)
                {
                    GST_WARNING_OBJECT(m_decryptorElement, "Encryption pattern set for non-pattern cipherMode '%s'",
                                       toString(protectionData->cipherMode));
                }
            }

            bool subscribed{false};
            if (protectionData->key)
            {
                GstMapInfo keyMap;
                if (m_gstWrapper->gstBufferMap(protectionData->key, &keyMap, GST_MAP_READ))
                {
                    std::vector<uint8_t> currentKey(keyMap.data, keyMap.data + keyMap.size);
                    m_gstWrapper->gstBufferUnmap(protectionData->key, &keyMap);
                    if (decryptionService->isExtendedInterfaceUsed(protectionData->keySessionId))
                    {
                        decryptionService->selectKeyId(protectionData->keySessionId, currentKey);
                        m_gstWrapper->gstBufferUnref(protectionData->key);
                        protectionData->key = m_gstWrapper->gstBufferNew();
                    }
                    subscribed = subscribeForKeyStatusChange(protectionData->keySessionId, currentKey);
                }
            }

            // Create new GstProtectionMeta decrypt
            GstStructure *info = createProtectionMetaInfo(protectionData);
            GstProtectionMeta *meta = m_gstWrapper->gstBufferAddProtectionMeta(buffer, info);
            if (meta == nullptr)
            {
                GST_ERROR_OBJECT(m_decryptorElement, "Failed to add protection meta to the buffer");
            }
            else
            {
                auto decryptBuffer = [&]()
                { return decryptionService->decrypt(protectionData->keySessionId, buffer, caps); };
                switch (decryptWithRetries(*decryptionService, subscribed, decryptBuffer))
                {
                case DecryptResult::OK:
                {
                    returnStatus = GST_FLOW_OK;
                    break;
                }
                case DecryptResult::OUTPUT_RESTRICTED:
                {
                    // The HDCP restriction is already reported, so the frame is dropped silently
                    m_metadataWrapper->removeProtectionMetadata(buffer);
                    return GST_BASE_TRANSFORM_FLOW_DROPPED;
                }
                case DecryptResult::FLUSHING:
                {
                    return GST_FLOW_FLUSHING;
                }
                case DecryptResult::FAILED:
                default:
                {
                    break;
                }
                }
            }
        }

        m_metadataWrapper->removeProtectionMetadata(buffer);
    }

    if (GST_BASE_TRANSFORM_FLOW_DROPPED == returnStatus)
    {
        // Notify dropped frame upstream as a non-fatal message
        postDecryptWarning("Failed to decrypt buffer, dropping frame and continuing");
    }
    return returnStatus;
}

GstRialtoDecryptorPrivate::DecryptResult GstRialtoDecryptorPrivate::decryptWithRetries(
    IDecryptionService &decryptionService, bool keyStatusSubscribed,
    const std::function<firebolt::rialto::wrappers::DecryptionStatus()> &decryptFunction)
{
    DecryptResult result{DecryptResult::FAILED};
    bool shouldContinueDecrypt{true};
    unsigned int numOfAttempts{0};
    while (shouldContinueDecrypt)
    {
        if (keyStatusSubscribed)
        {
            // Wait for the usable key
            std::unique_lock<std::mutex> lock(m_keyStateMutex);
            const bool kWaitNeeded{!m_flushing && !m_stopping &&
                                   (KeyStatus::EXPIRED == m_keyStates[m_currentKey].first ||
                                    KeyStatus::OUTPUT_RESTRICTED == m_keyStates[m_currentKey].first ||
                                    KeyStatus::PENDING == m_keyStates[m_currentKey].first)};
            if (kWaitNeeded)
            {
                const char *keyStatusStr = (KeyStatus::EXPIRED == m_keyStates[m_currentKey].first)
                                               ? "EXPIRED"
                                               : ((KeyStatus::OUTPUT_RESTRICTED == m_keyStates[m_currentKey].first)
                                                      ? "OUTPUT_RESTRICTED"
                                                      : "PENDING");
                RIALTO_SERVER_LOG_MIL("Waiting for the usable key, current status: %s", keyStatusStr);
            }
            if (m_keyStates[m_currentKey].first != KeyStatus::OUTPUT_RESTRICTED)
            {
                m_keyStateCv.wait(lock,
                                  [&]
                                  {
                                      return m_stopping || m_flushing ||
                                             (KeyStatus::EXPIRED != m_keyStates[m_currentKey].first &&
                                              KeyStatus::PENDING != m_keyStates[m_currentKey].first);
                                  });
            }
            else
            {
                m_keyStateCv.wait_for(lock, decryptionService.getDecryptionWaitTime(),
                                      [&] {
                                          return m_stopping || m_flushing ||
                                                 KeyStatus::OUTPUT_RESTRICTED != m_keyStates[m_currentKey].first;
                                      });
            }
            shouldContinueDecrypt = !m_stopping && !m_flushing;
            if (kWaitNeeded)
            {
                RIALTO_SERVER_LOG_MIL("Finished waiting for the usable key");
            }

            if (m_flushing)
            {
                return DecryptResult::FLUSHING;
            }
        }
        firebolt::rialto::wrappers::DecryptionStatus status = decryptFunction();
        if (firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED == status)
        {
            if (++numOfAttempts >= decryptionService.getDecryptionMaxRetries())
            {
                RIALTO_SERVER_LOG_WARN("Decryption failed due to output restriction, dropping after %d attempts",
                                       numOfAttempts);
                if (!m_hdcpRestrictedNotified)
                {
                    postHdcpOutputRestricted();
                    m_hdcpRestrictedNotified = true;
                }
                m_hdcpOutputRestricted = true;
                return DecryptResult::OUTPUT_RESTRICTED;
            }
            RIALTO_SERVER_LOG_WARN("Decryption failed due to output restriction, retrying (%d/%d)", numOfAttempts,
                                   decryptionService.getDecryptionMaxRetries());
        }
        else if (firebolt::rialto::wrappers::DecryptionStatus::KEY_NOT_USABLE == status)
        {
            // We should wait for the key to become usable and try again
            GST_WARNING_OBJECT(m_decryptorElement, "No key available for decryption");
        }
        else if (firebolt::rialto::wrappers::DecryptionStatus::OK != status)
        {
            GST_ERROR_OBJECT(m_decryptorElement, "Failed decrypt the buffer");
            shouldContinueDecrypt = false;
        }
        else
        {
            GST_TRACE_OBJECT(m_decryptorElement, "Decryption successful");
            result = DecryptResult::OK;
            shouldContinueDecrypt = false;

            if (m_hdcpOutputRestricted)
            {
                postHdcpFailure();
                m_hdcpOutputRestricted = false;
                m_hdcpRestrictedNotified = false;
            }
        }
    }
    return result;
}

GstStructure *GstRialtoDecryptorPrivate::createProtectionMetaInfo(GstRialtoProtectionData *protectionData)
{
    GstStructure *info = m_gstWrapper->gstStructureNew("application/x-cenc", "kid", GST_TYPE_BUFFER,
                                                       protectionData->key, "iv", GST_TYPE_BUFFER, protectionData->iv,
                                                       "subsample_count", G_TYPE_UINT, protectionData->subsampleCount,
                                                       "subsamples", GST_TYPE_BUFFER, protectionData->subsamples,
                                                       "encryption_scheme", G_TYPE_UINT, 0, "init_with_last_15",
                                                       G_TYPE_UINT, protectionData->initWithLast15, "cipher-mode",
                                                       G_TYPE_STRING, toString(protectionData->cipherMode), NULL);

    if (protectionData->encryptionPatternSet)
    {
        m_gstWrapper->gstStructureSet(info, "crypt_byte_block", G_TYPE_UINT, protectionData->crypt, NULL);
        m_gstWrapper->gstStructureSet(info, "skip_byte_block", G_TYPE_UINT, protectionData->skip, NULL);
    }
    return info;
}

void GstRialtoDecryptorPrivate::postDecryptWarning(const std::string &message)
{
    // Notify dropped frames upstream as a non-fatal message
    GError *gError{m_glibWrapper->gErrorNewLiteral(GST_STREAM_ERROR, GST_STREAM_ERROR_DECRYPT, message.c_str())};
    gboolean result =
        m_gstWrapper->gstElementPostMessage(m_decryptorElement,
                                            m_gstWrapper->gstMessageNewWarning(GST_OBJECT_CAST(m_decryptorElement),
                                                                               gError, message.c_str()));
    if (!result)
    {
        GST_WARNING_OBJECT(m_decryptorElement, "Could not post decrypt warning");
    }
    m_glibWrapper->gErrorFree(gError);
}

void GstRialtoDecryptorPrivate::postHdcpFailure()
{
    GST_WARNING_OBJECT(m_decryptorElement, "HDCP output protection restored");
    GstStructure *hdcpFailureMsg = m_gstWrapper->gstStructureNew("HDCPProtectionFailure", "message", G_TYPE_STRING,
                                                                 "HDCP Output Protection Error", NULL);
    gboolean result =
        m_gstWrapper->gstElementPostMessage(m_decryptorElement,
                                            m_gstWrapper->gstMessageNewApplication(GST_OBJECT_CAST(m_decryptorElement),
                                                                                   hdcpFailureMsg));
    if (!result)
    {
        GST_WARNING_OBJECT(m_decryptorElement, "Failed to post HDCP output protection restored message");
    }
}

void GstRialtoDecryptorPrivate::postHdcpOutputRestricted()
{
    GST_WARNING_OBJECT(m_decryptorElement, "HDCP output restricted, dropping protected frames");
    GstStructure *hdcpRestrictedMsg =
        m_gstWrapper->gstStructureNew("HDCPOutputRestricted", "message", G_TYPE_STRING, "HDCP Output Restricted", NULL);
    gboolean result =
        m_gstWrapper->gstElementPostMessage(m_decryptorElement,
                                            m_gstWrapper->gstMessageNewApplication(GST_OBJECT_CAST(m_decryptorElement),
                                                                                   hdcpRestrictedMsg));
    if (!result)
    {
        GST_WARNING_OBJECT(m_decryptorElement, "Failed to post HDCP output restricted message");
    }
}

void GstRialtoDecryptorPrivate::setDecryptionService(IDecryptionService *decryptionService)
{
    m_decryptionService = decryptionService;
}

void GstRialtoDecryptorPrivate::setProtectionMetadataWrapper(std::unique_ptr<IGstProtectionMetadataHelper> &&metadataWrapper)
{
    m_metadataWrapper = std::move(metadataWrapper);
}

void GstRialtoDecryptorPrivate::onKeyStatusChanged(const std::vector<uint8_t> &key, KeyStatus status)
{
    std::lock_guard<std::mutex> lock(m_keyStateMutex);
    m_keyStates[key].first = status;
    m_keyStateCv.notify_one();
}

void GstRialtoDecryptorPrivate::onStateChangeToNull()
{
    std::lock_guard<std::mutex> lock(m_keyStateMutex);
    m_stopping = true;
    m_keyStateCv.notify_one();
}

void GstRialtoDecryptorPrivate::onStateChangeToPaused()
{
    std::lock_guard<std::mutex> lock(m_keyStateMutex);
    m_stopping = false;
}

void GstRialtoDecryptorPrivate::onFlushStart()
{
    std::lock_guard<std::mutex> lock(m_keyStateMutex);
    m_flushing = true;
    m_keyStateCv.notify_one();
}

void GstRialtoDecryptorPrivate::onFlushStop()
{
    std::lock_guard<std::mutex> lock(m_keyStateMutex);
    m_flushing = false;
}

bool GstRialtoDecryptorPrivate::subscribeForKeyStatusChange(int32_t keySessionId, const std::vector<uint8_t> &key)
{
    // Every subscribe/unsubscribe queues new MainThread task, so we shouldn't do it
    // for decrypt call due to performance reasons, so it's better to cache subscriptions for all used keys
    std::unique_lock<std::mutex> lock(m_keyStateMutex);
    if (m_currentKey == key)
    {
        // Already subscribed, key hasn't change since last decrypt
        return true;
    }
    auto keyStatesIt{m_keyStates.find(key)};
    if (keyStatesIt != m_keyStates.end() && keyStatesIt->second.second)
    {
        // Already subscribed
        m_currentKey = key;
        return true;
    }
    auto &newKeyState = m_keyStates[key];
    // It is safe to initialise the new key state without lock because:
    //  - m_keyStates container size changes only in this function and in class destructor (this function is called by
    //  the gst thread only)
    //  - this function first initialises the key state and then sets up the subscription, so there will be no double
    //  write on callback
    //    (callback is exexuted on the MainThread).
    //  Unsubscribe will be executed on the subscription object destruction
    lock.unlock();
    IDecryptionService *decryptionService{m_decryptionService};
    if (decryptionService)
    {
        newKeyState.second = decryptionService->subscribeForKeyStatusChange(keySessionId, key, this, newKeyState.first);
    }
    lock.lock();
    if (newKeyState.second)
    {
        m_currentKey = key;
    }
    return static_cast<bool>(newKeyState.second);
}
}; // namespace firebolt::rialto::server
