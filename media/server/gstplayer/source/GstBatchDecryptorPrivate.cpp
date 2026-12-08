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

#include "GstBatchDecryptorPrivate.h"
#include "GstBatchDecryptionFlags.h"

GST_DEBUG_CATEGORY_EXTERN(gst_rialto_batch_decryptor_debug_category);
#define GST_CAT_DEFAULT gst_rialto_batch_decryptor_debug_category

namespace
{
struct DecryptGroup
{
    int32_t keySessionId{-1};
    std::vector<uint8_t> keyId;
    firebolt::rialto::CipherMode cipherMode{firebolt::rialto::CipherMode::UNKNOWN};
    bool encryptionPatternSet{false};
    uint32_t crypt{0};
    uint32_t skip{0};
    std::vector<GstBuffer *> buffers;
    std::vector<size_t> bufferIndexes;

    bool matches(const GstRialtoProtectionData &protectionData, const std::vector<uint8_t> &otherKeyId) const
    {
        return keySessionId == protectionData.keySessionId && keyId == otherKeyId &&
               cipherMode == protectionData.cipherMode && encryptionPatternSet == protectionData.encryptionPatternSet &&
               crypt == protectionData.crypt && skip == protectionData.skip;
    }
};
} // namespace

namespace firebolt::rialto::server
{
GstRialtoBatchDecryptorPrivate::GstRialtoBatchDecryptorPrivate(
    GstElement *parentElement, const std::shared_ptr<firebolt::rialto::wrappers::IGstWrapperFactory> &gstWrapperFactory,
    const std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapperFactory> &glibWrapperFactory)
    : GstRialtoDecryptorPrivate(parentElement, gstWrapperFactory, glibWrapperFactory)
{
    m_buffers.reserve(kMaxBatchSize);
}

GstRialtoBatchDecryptorPrivate::~GstRialtoBatchDecryptorPrivate()
{
    dropBuffers();
    if (m_sinkCaps)
    {
        m_gstWrapper->gstCapsUnref(m_sinkCaps);
    }
}

void GstRialtoBatchDecryptorPrivate::setSrcPad(GstPad *srcPad)
{
    m_srcPad = srcPad;
}

GstFlowReturn GstRialtoBatchDecryptorPrivate::chain(GstBuffer *buffer)
{
    GstFlowReturn ret = GST_FLOW_OK;

    const bool isBatchEnd{GST_BUFFER_FLAG_IS_SET(buffer, kBatchEndBufferFlag)};
    if (isBatchEnd)
    {
        // The flag is only meaningful for this element, don't pass it downstream
        GST_BUFFER_FLAG_UNSET(buffer, kBatchEndBufferFlag);
    }

    m_buffers.push_back(buffer);
    if (isBatchEnd || m_buffers.size() >= kMaxBatchSize)
    {
        ret = processBuffers();
    }
    return ret;
}

gboolean GstRialtoBatchDecryptorPrivate::sinkEvent(GstPad *pad, GstObject *parent, GstEvent *event)
{
    GST_TRACE_OBJECT(m_decryptorElement, "Received event: %" GST_PTR_FORMAT, event);

    if (GST_EVENT_TYPE(event) == GST_EVENT_FLUSH_STOP)
    {
        // Buffers received before the flush must not be pushed after it
        dropBuffers();
    }
    else if (GST_EVENT_IS_SERIALIZED(event))
    {
        // Keep the order of buffers and serialized events (caps, segment, eos...)
        const GstFlowReturn flowRet = processBuffers();
        if (flowRet != GST_FLOW_OK)
        {
            GST_WARNING_OBJECT(m_decryptorElement, "Failed to push buffers before %s event: %s",
                               GST_EVENT_TYPE_NAME(event), gst_flow_get_name(flowRet));
        }
    }

    if (GST_EVENT_TYPE(event) == GST_EVENT_CAPS)
    {
        GstCaps *caps{nullptr};
        m_gstWrapper->gstEventParseCaps(event, &caps);
        // Keep encrypted caps for decryptMulti, as GstRialtoDecryptor does
        m_gstWrapper->gstCapsReplace(&m_sinkCaps, caps);

        const gboolean ret = m_gstWrapper->gstPadSetCaps(m_srcPad, caps);
        m_gstWrapper->gstEventUnref(event);
        return ret;
    }
    return m_gstWrapper->gstPadEventDefault(pad, parent, event);
}

GstFlowReturn GstRialtoBatchDecryptorPrivate::processBuffers()
{
    GstFlowReturn ret = GST_FLOW_OK;

    if (!m_buffers.empty())
    {
        const std::vector<bool> dropped = decryptMulti(m_sinkCaps);
        for (size_t i = 0; i < m_buffers.size(); ++i)
        {
            const bool isDropped{i < dropped.size() && dropped[i]};
            if (ret == GST_FLOW_OK && !isDropped)
            {
                ret = m_gstWrapper->gstPadPush(m_srcPad, m_buffers[i]);
            }
            else
            {
                // Dropped by decryption or not pushed after a push failure
                m_gstWrapper->gstBufferUnref(m_buffers[i]);
            }
        }
        m_buffers.clear();
    }
    return ret;
}

void GstRialtoBatchDecryptorPrivate::dropBuffers()
{
    for (GstBuffer *buffer : m_buffers)
    {
        m_gstWrapper->gstBufferUnref(buffer);
    }
    m_buffers.clear();
}

std::vector<bool> GstRialtoBatchDecryptorPrivate::decryptMulti(GstCaps *caps)
{
    std::vector<bool> dropped(m_buffers.size(), false);
    bool decryptionFailed{false};
    std::vector<DecryptGroup> decryptElements;

    for (size_t i = 0; i < m_buffers.size(); ++i)
    {
        GstBuffer *buffer = m_buffers[i];
        GstRialtoProtectionData *protectionData = m_metadataWrapper->getProtectionMetadataData(buffer);
        if (!protectionData)
        {
            GST_TRACE_OBJECT(m_decryptorElement, "Clear sample");
            continue;
        }

        // Create new GstProtectionMeta decrypt
        GstStructure *info = createProtectionMetaInfo(protectionData);
        GstProtectionMeta *meta = m_gstWrapper->gstBufferAddProtectionMeta(buffer, info);
        if (meta == nullptr)
        {
            GST_ERROR_OBJECT(m_decryptorElement, "Failed to add protection meta to the buffer");
            dropped[i] = true;
            decryptionFailed = true;
            continue;
        }
        GstMapInfo keyMap;
        std::vector<uint8_t> keyId;
        if (protectionData->key)
        {
            if (m_gstWrapper->gstBufferMap(protectionData->key, &keyMap, GST_MAP_READ))
            {
                keyId.assign(keyMap.data, keyMap.data + keyMap.size);
                m_gstWrapper->gstBufferUnmap(protectionData->key, &keyMap);
            }
            else
            {
                GST_ERROR_OBJECT(m_decryptorElement, "Failed to map key id");
            }
        }

        if (!decryptElements.empty() && decryptElements.back().matches(*protectionData, keyId))
        {
            decryptElements.back().buffers.push_back(buffer);
            decryptElements.back().bufferIndexes.push_back(i);
        }
        else
        {
            decryptElements.push_back({protectionData->keySessionId,
                                       std::move(keyId),
                                       protectionData->cipherMode,
                                       protectionData->encryptionPatternSet,
                                       protectionData->crypt,
                                       protectionData->skip,
                                       {buffer},
                                       {i}});
        }
    }

    // Groups are handled in order, so that the HDCP failure is reported in the same way as by GstRialtoDecryptor
    for (DecryptGroup &decryptElement : decryptElements)
    {
        bool isDecrypted{false};
        if (!m_decryptionService)
        {
            GST_ERROR_OBJECT(m_decryptorElement, "No decryption service object");
            decryptionFailed = true;
        }
        else
        {
            if (!decryptElement.keyId.empty() && m_decryptionService->isExtendedInterfaceUsed(decryptElement.keySessionId))
            {
                m_decryptionService->selectKeyId(decryptElement.keySessionId, decryptElement.keyId);
            }
            firebolt::rialto::wrappers::DecryptionStatus status =
                m_decryptionService->decryptMulti(decryptElement.keySessionId, decryptElement.buffers, caps);
            if (firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED == status)
            {
                // Reported once per restriction, the recovery is reported with the next successfully decrypted frames
                if (!m_hdcpRestrictedNotified)
                {
                    postHdcpOutputRestricted();
                    m_hdcpRestrictedNotified = true;
                }
                m_hdcpOutputRestricted = true;
            }
            else if (firebolt::rialto::wrappers::DecryptionStatus::OK != status)
            {
                GST_ERROR_OBJECT(m_decryptorElement, "Failed to decrypt %zu buffers of key session %d",
                                 decryptElement.buffers.size(), decryptElement.keySessionId);
                decryptionFailed = true;
            }
            else
            {
                GST_TRACE_OBJECT(m_decryptorElement, "Decryption successful");
                isDecrypted = true;
                if (m_hdcpOutputRestricted)
                {
                    postHdcpFailure();
                    m_hdcpOutputRestricted = false;
                    m_hdcpRestrictedNotified = false;
                }
            }
        }

        if (!isDecrypted)
        {
            // Only the buffers of the failed group are dropped
            for (size_t index : decryptElement.bufferIndexes)
            {
                dropped[index] = true;
            }
        }
    }

    for (GstBuffer *buffer : m_buffers)
    {
        m_metadataWrapper->removeProtectionMetadata(buffer);
    }

    if (decryptionFailed)
    {
        postDecryptWarning("Failed to decrypt buffers, dropping frames and continuing");
    }
    return dropped;
}
}; // namespace firebolt::rialto::server
