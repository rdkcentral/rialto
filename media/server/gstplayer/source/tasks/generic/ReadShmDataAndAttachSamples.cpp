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

#include "tasks/generic/ReadShmDataAndAttachSamples.h"
#include "GenericPlayerContext.h"
#include "IDataReader.h"
#include "IGstGenericPlayerPrivate.h"
#include "IMediaPipeline.h"
#include "RialtoServerLogging.h"
#include "TypeConverters.h"
#include <map>

namespace
{
constexpr auto kDelayThreshold{5 * GST_SECOND};
} // namespace

namespace firebolt::rialto::server::tasks::generic
{
ReadShmDataAndAttachSamples::ReadShmDataAndAttachSamples(
    GenericPlayerContext &context, const std::shared_ptr<firebolt::rialto::wrappers::IGstWrapper> &gstWrapper,
    IGstGenericPlayerPrivate &player, const std::shared_ptr<IDataReader> &dataReader)
    : m_context{context}, m_gstWrapper{gstWrapper}, m_player{player}, m_dataReader{dataReader}
{
    RIALTO_SERVER_LOG_DEBUG("Constructing ReadShmDataAndAttachSamples");
}

ReadShmDataAndAttachSamples::~ReadShmDataAndAttachSamples()
{
    RIALTO_SERVER_LOG_DEBUG("ReadShmDataAndAttachSamples finished");
}

void ReadShmDataAndAttachSamples::execute() const
{
    RIALTO_SERVER_LOG_DEBUG("Executing ReadShmDataAndAttachSamples");
    // Read media segments from shared memory
    IMediaPipeline::MediaSegmentVector mediaSegments = m_dataReader->readData();
    RIALTO_SERVER_LOG_MIL("Naveen RIALTO SERVER received samples: count=%zu", mediaSegments.size());
    std::map<firebolt::rialto::MediaSourceType, const IMediaPipeline::MediaSegment *> lastSegments;
    for (const auto &mediaSegment : mediaSegments)
    {
        lastSegments[mediaSegment->getType()] = mediaSegment.get();
    }

    for (const auto &mediaSegment : mediaSegments)
    {
        RIALTO_SERVER_LOG_MIL("Naveen RIALTO SERVER received sample: type=%s pts=%" GST_TIME_FORMAT " size=%u",
                              common::convertMediaSourceType(mediaSegment->getType()),
                              GST_TIME_ARGS(mediaSegment->getTimeStamp()), mediaSegment->getDataLength());
        if (mediaSegment->getType() == firebolt::rialto::MediaSourceType::UNKNOWN)
        {
            RIALTO_SERVER_LOG_WARN("Unknown media segment type");
            continue;
        }

        GstBuffer *gstBuffer = m_player.createBuffer(*mediaSegment);
        if (mediaSegment->getType() == firebolt::rialto::MediaSourceType::VIDEO)
        {
            try
            {
                IMediaPipeline::MediaSegmentVideo &videoSegment =
                    dynamic_cast<IMediaPipeline::MediaSegmentVideo &>(*mediaSegment);
                m_player.updateVideoCaps(videoSegment.getWidth(), videoSegment.getHeight(), videoSegment.getFrameRate(),
                                         videoSegment.getCodecData());
            }
            catch (const std::exception &e)
            {
                RIALTO_SERVER_LOG_ERROR("Failed to get the video segment, reason: %s", e.what());
            }
        }
        else if (mediaSegment->getType() == firebolt::rialto::MediaSourceType::AUDIO)
        {
            try
            {
                IMediaPipeline::MediaSegmentAudio &audioSegment =
                    dynamic_cast<IMediaPipeline::MediaSegmentAudio &>(*mediaSegment);
                m_player.updateAudioCaps(audioSegment.getSampleRate(), audioSegment.getNumberOfChannels(),
                                         audioSegment.getCodecData());
                m_player.addAudioClippingToBuffer(gstBuffer, audioSegment.getClippingStart(),
                                                  audioSegment.getClippingEnd());
            }
            catch (const std::exception &e)
            {
                RIALTO_SERVER_LOG_ERROR("Failed to get the audio segment, reason: %s", e.what());
            }
        }
        else if (mediaSegment->getType() == firebolt::rialto::MediaSourceType::SUBTITLE)
        {
            if (mediaSegment->getDisplayOffset())
            {
                GST_BUFFER_OFFSET(gstBuffer) = mediaSegment->getDisplayOffset().value();
            }
        }

        const bool isAudioOrVideo{mediaSegment->getType() == firebolt::rialto::MediaSourceType::AUDIO ||
                                  mediaSegment->getType() == firebolt::rialto::MediaSourceType::VIDEO};
        if (isAudioOrVideo && lastSegments[mediaSegment->getType()] == mediaSegment.get())
        {
            m_player.markBatchEnd(mediaSegment->getType(), gstBuffer);
        }
        attachData(mediaSegment->getType(), gstBuffer);
    }

    // All segments in vector have the same type
    if (!mediaSegments.empty())
    {
        const auto kMediaType{mediaSegments.front()->getType()};
        const auto kFirstTimestamp{mediaSegments.front()->getTimeStamp()};
        const auto kLastTimestamp{mediaSegments.back()->getTimeStamp()};
        RIALTO_SERVER_LOG_DEBUG("%s data received. First ts: %" GST_TIME_FORMAT " last ts: %" GST_TIME_FORMAT,
                                common::convertMediaSourceType(kMediaType), GST_TIME_ARGS(kFirstTimestamp),
                                GST_TIME_ARGS(kLastTimestamp));
        if (!m_dataReader->isBufferFull() && m_context.streamPosition.load() != -1 &&
            kLastTimestamp >= m_context.streamPosition.load() + kDelayThreshold)
        {
            RIALTO_SERVER_LOG_DEBUG("Received %zu segments, current pos: %" GST_TIME_FORMAT
                                    " last received ts: %" GST_TIME_FORMAT ", scheduling NeedMediaData with delay",
                                    mediaSegments.size(), GST_TIME_ARGS(m_context.streamPosition.load()),
                                    GST_TIME_ARGS(kLastTimestamp));
            m_player.notifyNeedMediaDataWithDelay(kMediaType);
            return;
        }
        m_player.notifyNeedMediaData(kMediaType);
    }
}

void ReadShmDataAndAttachSamples::attachData(const firebolt::rialto::MediaSourceType mediaType, GstBuffer *buffer) const
{
    auto elem = m_context.streamInfo.find(mediaType);
    if (elem != m_context.streamInfo.end())
    {
        elem->second.buffers.push_back(buffer);
        m_player.attachData(mediaType);
    }
    else
    {
        RIALTO_SERVER_LOG_WARN("Could not find stream info for %s", common::convertMediaSourceType(mediaType));
        m_gstWrapper->gstBufferUnref(buffer);
    }
}

} // namespace firebolt::rialto::server::tasks::generic
