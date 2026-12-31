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

#ifndef FIREBOLT_RIALTO_SERVER_GST_BATCH_DECRYPTOR_PRIVATE_H_
#define FIREBOLT_RIALTO_SERVER_GST_BATCH_DECRYPTOR_PRIVATE_H_

#include "GstDecryptorPrivate.h"
#include <gst/gst.h>
#include <memory>
#include <vector>

namespace firebolt::rialto::server
{
class GstRialtoBatchDecryptorPrivate : public GstRialtoDecryptorPrivate
{
public:
    /**
     * @brief The maximum number of buffers decrypted in one batch.
     */
    static constexpr size_t kMaxBatchSize{32};

    /**
     * @brief The result of the accumulated buffers decryption.
     */
    struct DecryptMultiResult
    {
        std::vector<bool> dropped; ///< For each accumulated buffer, true if it failed to decrypt and has to be dropped
        bool flushing{false}; ///< True if the decryption was interrupted by the flush, all buffers shall be dropped
    };

    /**
     * @brief The constructor.
     *
     * @param[in] parentElement         : The parent decryptor element.
     * @param[in] gstWrapperFactory     : The gstreamer wrapper factory.
     * @param[in] glibWrapperFactory    : The glib wrapper factory.
     */
    GstRialtoBatchDecryptorPrivate(
        GstElement *parentElement,
        const std::shared_ptr<firebolt::rialto::wrappers::IGstWrapperFactory> &gstWrapperFactory,
        const std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapperFactory> &glibWrapperFactory);

    /**
     * @brief The destructor. Releases the caps.
     */
    ~GstRialtoBatchDecryptorPrivate() override;

    /**
     * @brief Sets the source pad, that decrypted buffers are pushed to.
     *
     * @param[in] srcPad : The source pad of the decryptor element.
     */
    void setSrcPad(GstPad *srcPad);

    /**
     * @brief Handles a buffer received on the sink pad. Takes ownership of buffer.
     *
     * The buffer is accumulated and the batch is decrypted when it reaches kMaxBatchSize buffers
     * or when the buffer is marked with kBatchEndBufferFlag.
     *
     * @param[in] buffer : Received buffer.
     *
     * @retval the gst flow return status.
     */
    GstFlowReturn chain(GstBuffer *buffer);

    /**
     * @brief Handles an event received on the sink pad. Takes ownership of the event.
     *
     * @param[in] pad    : The sink pad.
     * @param[in] parent : The decryptor element.
     * @param[in] event  : The received event.
     *
     * @retval TRUE if the event was handled.
     */
    gboolean sinkEvent(GstPad *pad, GstObject *parent, GstEvent *event);

    /**
     * @brief Informs GstRialtoBatchDecryptorPrivate that the state was changed from paused to ready.
     *
     * Releases the accumulated buffers, so that they are not pushed when streaming starts again.
     * Shall be called after the pads are deactivated, when the streaming thread no longer uses the buffers.
     */
    void onStateChangeToReady();

    /**
     * @brief Decrypts the accumulated gst buffers.
     *
     * Consecutive encrypted buffers with the same decryption parameters are decrypted together as a group.
     * A failure only affects the buffers of the failed group, clear buffers and other groups are kept.
     * Each group is retried and waits for the usable key in the same way as GstRialtoDecryptorPrivate::decrypt().
     *
     * @param[in] caps      : The gst caps of the buffers.
     *
     * @retval the dropped buffers, or flushing if the decryption was interrupted by the flush.
     */
    virtual DecryptMultiResult decryptMulti(GstCaps *caps);

private:
    /**
     * @brief Decrypts the accumulated buffers and pushes them to the source pad in the received order.
     *        Buffers that failed to decrypt are dropped.
     *
     * @retval the gst flow return status.
     */
    GstFlowReturn processBuffers();

    /**
     * @brief Releases the accumulated buffers without pushing them.
     */
    void dropBuffers();

    /**
     * @brief Container for GstBuffer accumulation.
     */
    std::vector<GstBuffer *> m_buffers;

    /**
     * @brief The source pad of the decryptor element.
     */
    GstPad *m_srcPad{nullptr};

    /**
     * @brief The caps received on the sink pad.
     */
    GstCaps *m_sinkCaps{nullptr};
};
}; // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_GST_BATCH_DECRYPTOR_PRIVATE_H_
