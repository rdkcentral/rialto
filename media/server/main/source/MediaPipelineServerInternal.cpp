/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2022 Sky UK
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

#include <algorithm>
#include <stdexcept>

#include "ActiveRequests.h"
#include "DataReaderFactory.h"
#include "IDataReader.h"
#include "IRdkGstreamerUtilsWrapper.h"
#include "IRialtoMetrics.h"
#include "ISharedMemoryBuffer.h"
#include "MediaPipelineServerInternal.h"
#include "NeedMediaData.h"
#include "RialtoServerLogging.h"
#include "TypeConverters.h"

namespace
{
const char *toString(const firebolt::rialto::MediaSourceStatus &status)
{
    switch (status)
    {
    case firebolt::rialto::MediaSourceStatus::OK:
        return "OK";
    case firebolt::rialto::MediaSourceStatus::EOS:
        return "EOS";
    case firebolt::rialto::MediaSourceStatus::ERROR:
        return "ERROR";
    case firebolt::rialto::MediaSourceStatus::CODEC_CHANGED:
        return "CODEC_CHANGED";
    case firebolt::rialto::MediaSourceStatus::NO_AVAILABLE_SAMPLES:
        return "NO_AVAILABLE_SAMPLES";
    case firebolt::rialto::MediaSourceStatus::NO_SPACE_FOR_SAMPLES:
        return "NO_SPACE_FOR_SAMPLES";
    }
    return "Unknown";
}

std::int32_t generateSourceId()
{
    static std::int32_t sourceId{1};
    return sourceId++;
}

using firebolt::rialto::MetricType;
} // namespace

namespace firebolt::rialto
{
std::shared_ptr<IMediaPipelineFactory> IMediaPipelineFactory::createFactory()
{
    return server::MediaPipelineServerInternalFactory::createFactory();
}
}; // namespace firebolt::rialto

namespace firebolt::rialto::server
{
std::shared_ptr<server::IMediaPipelineServerInternalFactory> IMediaPipelineServerInternalFactory::createFactory()
{
    return MediaPipelineServerInternalFactory::createFactory();
}

std::shared_ptr<MediaPipelineServerInternalFactory> MediaPipelineServerInternalFactory::createFactory()
{
    std::shared_ptr<MediaPipelineServerInternalFactory> factory;

    try
    {
        factory = std::make_shared<MediaPipelineServerInternalFactory>();
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the media player server internal factory, reason: %s", e.what());
    }

    return factory;
}

std::unique_ptr<IMediaPipeline>
MediaPipelineServerInternalFactory::createMediaPipeline(std::weak_ptr<IMediaPipelineClient> client,
                                                        const VideoRequirements &videoRequirements) const
{
    RIALTO_SERVER_LOG_ERROR(
        "This function can't be used by rialto server. Please use createMediaPipelineServerInternal");
    return nullptr;
}

std::unique_ptr<server::IMediaPipelineServerInternal> MediaPipelineServerInternalFactory::createMediaPipelineServerInternal(
    std::weak_ptr<IMediaPipelineClient> client, const VideoRequirements &videoRequirements, int sessionId,
    const std::shared_ptr<ISharedMemoryBuffer> &shmBuffer, IDecryptionService &decryptionService) const
{
    std::shared_ptr<IMediaPipelineClient> sharedClient = client.lock();
    if (!sharedClient)
    {
        RIALTO_SERVER_LOG_ERROR("Couldn't create client's shared pointer");
        return nullptr;
    }

    std::unique_ptr<server::MediaPipelineServerInternal> mediaPipeline;
    try
    {
        mediaPipeline =
            std::make_unique<server::MediaPipelineServerInternal>(sharedClient, videoRequirements,
                                                                  server::IGstGenericPlayerFactory::getFactory(),
                                                                  sessionId, shmBuffer,
                                                                  server::IMainThreadFactory::createFactory(),
                                                                  common::ITimerFactory::getFactory(),
                                                                  std::make_unique<DataReaderFactory>(),
                                                                  std::make_unique<ActiveRequests>(), decryptionService);
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the media player server internal, reason: %s", e.what());
    }

    return mediaPipeline;
}

MediaPipelineServerInternal::MediaPipelineServerInternal(
    const std::shared_ptr<IMediaPipelineClient> &client, const VideoRequirements &videoRequirements,
    const std::shared_ptr<IGstGenericPlayerFactory> &gstPlayerFactory, int sessionId,
    const std::shared_ptr<ISharedMemoryBuffer> &shmBuffer, const std::shared_ptr<IMainThreadFactory> &mainThreadFactory,
    const std::shared_ptr<common::ITimerFactory> &timerFactory, std::unique_ptr<IDataReaderFactory> &&dataReaderFactory,
    std::unique_ptr<IActiveRequests> &&activeRequests, IDecryptionService &decryptionService)
    : m_mediaPipelineClient(client), m_kGstPlayerFactory(gstPlayerFactory), m_kVideoRequirements(videoRequirements),
      m_sessionId{sessionId}, m_shmBuffer{shmBuffer}, m_dataReaderFactory{std::move(dataReaderFactory)},
      m_timerFactory{timerFactory}, m_activeRequests{std::move(activeRequests)}, m_decryptionService{decryptionService},
      m_currentPlaybackState{PlaybackState::UNKNOWN}, m_wasAllSourcesAttachedCalled{false}
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    m_mainThread = mainThreadFactory->getMainThread();
    if (!m_mainThread)
    {
        throw std::runtime_error("Failed to get the main thread");
    }
    m_mainThreadClientId = m_mainThread->registerClient();

    try
    {
        bool result = false;
        auto task = [&]()
        {
            if (!m_shmBuffer->mapPartition(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_sessionId))
            {
                RIALTO_SERVER_LOG_ERROR("Unable to map shm partition");
            }
            else
            {
                result = true;
            }
        };

        if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
        {
            throw std::runtime_error("MediaPipelineServerInternal construction failed: timeout");
        }
        if (!result)
        {
            throw std::runtime_error("MediaPipelineServerInternal construction failed");
        }
    }
    catch (...)
    {
        m_mainThread->unregisterClient(m_mainThreadClientId);
        throw;
    }
}

MediaPipelineServerInternal::~MediaPipelineServerInternal()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&]()
    {
        for (const auto &timer : m_needMediaDataTimers)
        {
            if (timer.second && timer.second->isActive())
            {
                timer.second->cancel();
            }
        }
        if (!m_shmBuffer->unmapPartition(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_sessionId))
        {
            RIALTO_SERVER_LOG_ERROR("Unable to unmap shm partition");
        }

        m_shmBuffer.reset();
        m_mainThread->unregisterClient(m_mainThreadClientId);
    };
    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("~MediaPipelineServerInternal: main-thread task failed or timed out");
        // Still need to unregister the client to prevent ID leaks
        m_mainThread->unregisterClient(m_mainThreadClientId);
    }
}

bool MediaPipelineServerInternal::load(MediaType type, const std::string &mimeType, const std::string &url, bool isLive)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result{false};
    auto task = [&]() { result = loadInternal(type, mimeType, url, isLive); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("load: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::loadInternal(MediaType type, const std::string &mimeType, const std::string &url,
                                               bool isLive)
{
    std::unique_lock lock{m_getPropertyMutex};
    /* If gstreamer player already created, destroy the old one first */
    if (m_gstPlayer)
    {
        m_gstPlayer.reset();
    }

    m_gstPlayer =
        m_kGstPlayerFactory
            ->createGstGenericPlayer(this, m_decryptionService, type, m_kVideoRequirements, isLive,
                                     firebolt::rialto::wrappers::IRdkGstreamerUtilsWrapperFactory::getFactory());
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to load gstreamer player");
        return false;
    }

    const auto metrics = m_gstPlayer->getRialtoMetrics();
    if (metrics)
    {
        RIALTO_SERVER_LOG_DEBUG("Assigning playback metrics sessionId: %d", m_sessionId);
        metrics->setSessionId(m_sessionId);
    }
    else
    {
        RIALTO_SERVER_LOG_WARN("Playback metrics unavailable for sessionId: %d", m_sessionId);
    }
    m_gstPlayer->setMetricSessionId(m_sessionId);

    notifyNetworkState(NetworkState::BUFFERING);

    return true;
}

bool MediaPipelineServerInternal::attachSource(const std::unique_ptr<MediaSource> &source)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result{false};
    auto task = [&]() { result = attachSourceInternal(source); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("attachSource: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::attachSourceInternal(const std::unique_ptr<MediaSource> &source)
{
    source->setId(-1);

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Gstreamer player has not been loaded");
        return false;
    }

    if (source->getType() == MediaSourceType::UNKNOWN)
    {
        RIALTO_SERVER_LOG_ERROR("Media source type unknown");
        return false;
    }

    const auto kSourceIter = m_attachedSources.find(source->getType());
    const bool kIsNewSource = m_attachedSources.cend() == kSourceIter;
    if (kIsNewSource)
    {
        source->setId(generateSourceId());
    }

    // Repeat attaches still reach the player so that an audio source can be re-attached with new caps
    m_gstPlayer->attachSource(source);

    if (!kIsNewSource)
    {
        RIALTO_SERVER_LOG_WARN("SourceType '%s' already attached", common::convertMediaSourceType(source->getType()));
        return false;
    }

    RIALTO_SERVER_LOG_DEBUG("New ID generated for MediaSourceType: %s: %d",
                            common::convertMediaSourceType(source->getType()), source->getId());
    m_attachedSources.emplace(source->getType(), source->getId());

    return true;
}

bool MediaPipelineServerInternal::removeSource(int32_t id)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = removeSourceInternal(id); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("removeSource: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::removeSourceInternal(int32_t id)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to remove source - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [id](const auto &src) { return src.second == id; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to remove source with id %d- Source not found", id);
        return false;
    }

    MediaSourceType type = sourceIter->first;

    m_gstPlayer->removeSource(type);
    m_needMediaDataTimers.erase(type);
    m_noAvailableSamplesCounter.erase(type);
    m_isMediaTypeEosMap.erase(type);

    m_attachedSources.erase(sourceIter);
    return true;
}

bool MediaPipelineServerInternal::allSourcesAttached()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = allSourcesAttachedInternal(); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("allSourcesAttached: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::allSourcesAttachedInternal()
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to notify all sources attached - Gstreamer player has not been loaded");
        return false;
    }

    if (m_wasAllSourcesAttachedCalled)
    {
        RIALTO_SERVER_LOG_WARN("Failed to notify all sources attached - It was already called");
        return false;
    }

    m_gstPlayer->allSourcesAttached();
    m_wasAllSourcesAttachedCalled = true;
    return true;
}

bool MediaPipelineServerInternal::play(bool &async)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = playInternal(async); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("play: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::playInternal(bool &async)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to play - Gstreamer player has not been loaded");
        return false;
    }

    m_gstPlayer->play(async);
    return true;
}

bool MediaPipelineServerInternal::pause()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = pauseInternal(); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("pause: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::pauseInternal()
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to pause - Gstreamer player has not been loaded");
        return false;
    }

    m_gstPlayer->pause();
    return true;
}

bool MediaPipelineServerInternal::stop()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = stopInternal(); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("stop: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::stopInternal()
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to stop - Gstreamer player has not been loaded");
        return false;
    }

    m_gstPlayer->stop();
    return true;
}

bool MediaPipelineServerInternal::setPlaybackRate(double rate)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setPlaybackRateInternal(rate); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setPlaybackRate: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setPlaybackRateInternal(double rate)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set playback rate - Gstreamer player has not been loaded");
        return false;
    }

    if (0.0 == rate)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set playback rate to 0.0 - pause method should be used instead.");
        return false;
    }

    m_gstPlayer->setPlaybackRate(rate);
    return true;
}

bool MediaPipelineServerInternal::setPosition(int64_t position)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setPositionInternal(position); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setPosition: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setPositionInternal(int64_t position)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set position - Gstreamer player has not been loaded");
        return false;
    }

    m_gstPlayer->setPosition(position);

    // Reset Eos on seek
    for (auto &isMediaTypeEos : m_isMediaTypeEosMap)
    {
        isMediaTypeEos.second = false;
    }

    m_needDataDelayCalculator.resetMediaDataDelay();

    return true;
}

bool MediaPipelineServerInternal::getPosition(int64_t &position)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    std::shared_lock lock{m_getPropertyMutex};

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get position - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->getPosition(position);
}

bool MediaPipelineServerInternal::getDuration(int64_t &duration)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    std::shared_lock lock{m_getPropertyMutex};

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get duration - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->getDuration(duration);
}

bool MediaPipelineServerInternal::getStats(int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getStatsInternal(sourceId, renderedFrames, droppedFrames); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getStats: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getStatsInternal(int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get stats - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get stats - Source not found");
        return false;
    }
    return m_gstPlayer->getStats(sourceIter->first, renderedFrames, droppedFrames);
}

bool MediaPipelineServerInternal::getFrameCounters(int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames,
                                                   uint64_t &corruptedFrames, uint64_t &timestamp)
{
    return getFrameCounters(m_sessionId, sourceId, renderedFrames, droppedFrames, corruptedFrames, timestamp);
}

bool MediaPipelineServerInternal::getFrameCounters(int32_t sessionId, int32_t sourceId, uint64_t &renderedFrames,
                                                   uint64_t &droppedFrames, uint64_t &corruptedFrames,
                                                   uint64_t &timestamp)
{
    bool result;
    auto task = [&]() {
        result = getFrameCountersInternal(sessionId, sourceId, renderedFrames, droppedFrames, corruptedFrames, timestamp);
    };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return result;
}

bool MediaPipelineServerInternal::getFrameCountersInternal(int32_t sessionId, int32_t sourceId,
                                                           uint64_t &renderedFrames, uint64_t &droppedFrames,
                                                           uint64_t &corruptedFrames, uint64_t &timestamp)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get frame counters - Gstreamer player has not been loaded");
        return false;
    }

    if (sessionId != m_sessionId)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get frame counters - sessionId: %d does not match pipeline sessionId: %d",
                                sessionId, m_sessionId);
        return false;
    }

    const auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                         [sourceId](const auto &source) { return source.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get frame counters - sourceId: %d is not attached", sourceId);
        return false;
    }

    const auto metrics = m_gstPlayer->getRialtoMetrics();
    if (!metrics)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get frame counters - RialtoMetrics is unavailable");
        return false;
    }

    CounterSnapshot counters;
    if (!metrics->getFrameCounters(sessionId, sourceId, sourceIter->first, counters))
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get frame counters - no cached metrics for sessionId: %d, sourceId: %d",
                                sessionId, sourceId);
        return false;
    }

    renderedFrames = counters.counters.renderedFrames;
    droppedFrames = counters.counters.droppedFrames;
    corruptedFrames = counters.counters.corruptedFrames;
    timestamp = counters.timestamp;
    return true;
}

bool MediaPipelineServerInternal::setImmediateOutput(int32_t sourceId, bool immediateOutput)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setImmediateOutputInternal(sourceId, immediateOutput); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setImmediateOutput: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setImmediateOutputInternal(int32_t sourceId, bool immediateOutput)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Source not found");
        return false;
    }

    if (sourceIter->first == MediaSourceType::VIDEO)
    {
        m_IsLowLatencyVideoPlayer = immediateOutput;
    }
    else if (sourceIter->first == MediaSourceType::AUDIO)
    {
        m_IsLowLatencyAudioPlayer = immediateOutput;
    }
    return m_gstPlayer->setImmediateOutput(sourceIter->first, immediateOutput);
}

bool MediaPipelineServerInternal::setReportDecodeErrors(int32_t sourceId, bool reportDecodeErrors)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setReportDecodeErrorsInternal(sourceId, reportDecodeErrors); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setReportDecodeErrors: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setReportDecodeErrorsInternal(int32_t sourceId, bool reportDecodeErrors)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Source not found");
        return false;
    }

    return m_gstPlayer->setReportDecodeErrors(sourceIter->first, reportDecodeErrors);
}

bool MediaPipelineServerInternal::setMetricSubscription(const std::vector<MetricType> &types)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result;
    auto task = [&]() { result = setMetricSubscriptionInternal(types); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return result;
}

bool MediaPipelineServerInternal::setMetricSubscriptionInternal(const std::vector<MetricType> &types)
{
    std::lock_guard<std::mutex> lock{m_metricSubscriptionMutex};
    m_metricSubscription = std::set<MetricType>(types.begin(), types.end());
    RIALTO_SERVER_LOG_DEBUG("Metric subscription replaced, number of metric types: %zu", types.size());
    return true;
}

bool MediaPipelineServerInternal::getQueuedFrames(int32_t sourceId, uint32_t &queuedFrames)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getQueuedFramesInternal(sourceId, queuedFrames); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getQueuedFrames: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getQueuedFramesInternal(int32_t sourceId, uint32_t &queuedFrames)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Source not found");
        return false;
    }
    return m_gstPlayer->getQueuedFrames(queuedFrames);
}

bool MediaPipelineServerInternal::getImmediateOutput(int32_t sourceId, bool &immediateOutput)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getImmediateOutputInternal(sourceId, immediateOutput); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getImmediateOutput: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getImmediateOutputInternal(int32_t sourceId, bool &immediateOutput)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed - Source not found");
        return false;
    }
    return m_gstPlayer->getImmediateOutput(sourceIter->first, immediateOutput);
}

bool MediaPipelineServerInternal::setVideoWindow(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setVideoWindowInternal(x, y, width, height); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setVideoWindow: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setVideoWindowInternal(uint32_t x, uint32_t y, uint32_t width, uint32_t height)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set video window - Gstreamer player has not been loaded");
        return false;
    }

    m_gstPlayer->setVideoGeometry(x, y, width, height);
    return true;
}

bool MediaPipelineServerInternal::haveData(MediaSourceStatus status, uint32_t needDataRequestId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = haveDataInternal(status, needDataRequestId); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("haveData: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::haveDataInternal(MediaSourceStatus status, uint32_t needDataRequestId)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("HaveData failed - Gstreamer player has not been loaded");
        return false;
    }

    MediaSourceType mediaSourceType = m_activeRequests->getType(needDataRequestId);
    if (MediaSourceType::UNKNOWN == mediaSourceType)
    {
        RIALTO_SERVER_LOG_WARN("NeedData RequestID is not valid: %u", needDataRequestId);
        return true;
    }

    unsigned int &counter = m_noAvailableSamplesCounter[mediaSourceType];
    if (status != MediaSourceStatus::OK && status != MediaSourceStatus::EOS)
    {
        // Incrementing the counter allows us to track the occurrences where the status is other than OK or EOS.

        ++counter;
        if (status == MediaSourceStatus::NO_AVAILABLE_SAMPLES)
        {
            RIALTO_SERVER_LOG_DEBUG("Data request for needDataRequestId: %u. NO_AVAILABLE_SAMPLES received: %u "
                                    "consecutively for mediaSourceType: %s",
                                    needDataRequestId, counter, common::convertMediaSourceType(mediaSourceType));
        }
        else
        {
            RIALTO_SERVER_LOG_WARN("%s Data request for needDataRequestId: %u received with wrong status: %s",
                                   common::convertMediaSourceType(mediaSourceType), needDataRequestId, toString(status));
            counter = 0;
        }

        m_activeRequests->erase(needDataRequestId);
        scheduleNotifyNeedMediaData(mediaSourceType);
        return true;
    }
    else
    {
        RIALTO_SERVER_LOG_DEBUG("%s Data request for needDataRequestId: %u received with correct status",
                                common::convertMediaSourceType(mediaSourceType), needDataRequestId);
        counter = 0;
    }

    try
    {
        const IMediaPipeline::MediaSegmentVector &kSegments = m_activeRequests->getSegments(needDataRequestId);
        m_gstPlayer->attachSamples(kSegments);
    }
    catch (const std::runtime_error &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get segments %s", e.what());
        m_activeRequests->erase(needDataRequestId);
        return false;
    }

    m_activeRequests->erase(needDataRequestId);
    if (status == MediaSourceStatus::EOS)
    {
        m_gstPlayer->setEos(mediaSourceType);
        m_isMediaTypeEosMap[mediaSourceType] = true;
    }

    return true;
}

bool MediaPipelineServerInternal::haveData(MediaSourceStatus status, uint32_t numFrames, uint32_t needDataRequestId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = haveDataInternal(status, numFrames, needDataRequestId); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("haveData: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::haveDataInternal(MediaSourceStatus status, uint32_t numFrames,
                                                   uint32_t needDataRequestId)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("HaveData failed - Gstreamer player has not been loaded");
        return false;
    }
    MediaSourceType mediaSourceType = m_activeRequests->getType(needDataRequestId);
    if (MediaSourceType::UNKNOWN == mediaSourceType)
    {
        RIALTO_SERVER_LOG_WARN("NeedData RequestID is not valid: %u", needDataRequestId);
        return true;
    }
    const std::uint32_t kMaxNumFrames = m_activeRequests->getMaxFrames(needDataRequestId);
    m_activeRequests->erase(needDataRequestId);

    unsigned int &counter = m_noAvailableSamplesCounter[mediaSourceType];
    if (status != MediaSourceStatus::OK && status != MediaSourceStatus::EOS &&
        status != MediaSourceStatus::NO_SPACE_FOR_SAMPLES)
    {
        // Incrementing the counter allows us to track the occurrences where the status is other than OK or EOS.

        ++counter;
        if (status == MediaSourceStatus::NO_AVAILABLE_SAMPLES)
        {
            RIALTO_SERVER_LOG_DEBUG("Data request for needDataRequestId: %u. NO_AVAILABLE_SAMPLES received: %u "
                                    "consecutively for mediaSourceType: %s",
                                    needDataRequestId, counter, common::convertMediaSourceType(mediaSourceType));
        }
        else
        {
            RIALTO_SERVER_LOG_WARN("%s Data request for needDataRequestId: %u received with wrong status",
                                   common::convertMediaSourceType(mediaSourceType), needDataRequestId);
            counter = 0;
        }
        scheduleNotifyNeedMediaData(mediaSourceType);
        return true;
    }
    else
    {
        RIALTO_SERVER_LOG_DEBUG("%s Data request for needDataRequestId: %u received with correct status",
                                common::convertMediaSourceType(mediaSourceType), needDataRequestId);
        counter = 0;
    }

    uint8_t *buffer = m_shmBuffer->getBuffer();
    if (!buffer)
    {
        RIALTO_SERVER_LOG_ERROR("No buffer available");
        notifyPlaybackState(PlaybackState::FAILURE);
        return false;
    }

    std::uint32_t regionOffset = 0;
    try
    {
        regionOffset =
            m_shmBuffer->getDataOffset(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_sessionId, mediaSourceType);
    }
    catch (const std::runtime_error &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get region's buffer offset, reason: %s", e.what());
        notifyPlaybackState(PlaybackState::FAILURE);
        return false;
    }

    if (0 != numFrames)
    {
        const bool kIsBufferFull = kMaxNumFrames == numFrames || status == MediaSourceStatus::NO_SPACE_FOR_SAMPLES ||
                                   status == MediaSourceStatus::EOS;
        std::shared_ptr<IDataReader> dataReader =
            m_dataReaderFactory->createDataReader(mediaSourceType, buffer, regionOffset, numFrames, kIsBufferFull);
        if (!dataReader)
        {
            RIALTO_SERVER_LOG_ERROR("Metadata version not supported for %s request id: %u",
                                    common::convertMediaSourceType(mediaSourceType), needDataRequestId);
            notifyPlaybackState(PlaybackState::FAILURE);
            return false;
        }
        m_gstPlayer->attachSamples(dataReader);
    }
    if (status == MediaSourceStatus::EOS)
    {
        m_gstPlayer->setEos(mediaSourceType);
        m_isMediaTypeEosMap[mediaSourceType] = true;
    }

    return true;
}

void MediaPipelineServerInternal::ping(std::unique_ptr<IHeartbeatHandler> &&heartbeatHandler)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&]() { pingInternal(std::move(heartbeatHandler)); };
    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("ping: main-thread task failed or timed out");
    }
}

void MediaPipelineServerInternal::pingInternal(std::unique_ptr<IHeartbeatHandler> &&heartbeatHandler)
{
    if (!m_gstPlayer)
    {
        // No need to check GstPlayer worker thread, we reached this function, so main thread is working fine.
        heartbeatHandler.reset();
        return;
    }
    // Check GstPlayer worker thread
    m_gstPlayer->ping(std::move(heartbeatHandler));
}

bool MediaPipelineServerInternal::renderFrame()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = renderFrameInternal(); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("renderFrame: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::renderFrameInternal()
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("renderFrame failed - Gstreamer player has not been loaded");
        return false;
    }

    m_gstPlayer->renderFrame();
    return true;
}

bool MediaPipelineServerInternal::setVolume(double targetVolume, uint32_t volumeDuration, EaseType easeType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setVolumeInternal(targetVolume, volumeDuration, easeType); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setVolume: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setVolumeInternal(double targetVolume, uint32_t volumeDuration, EaseType easeType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set volume - Gstreamer player has not been loaded");
        return false;
    }
    m_gstPlayer->setVolume(targetVolume, volumeDuration, easeType);
    return true;
}

bool MediaPipelineServerInternal::getVolume(double &currentVolume)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getVolumeInternal(currentVolume); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getVolume: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getVolumeInternal(double &currentVolume)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get volume - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->getVolume(currentVolume);
}

bool MediaPipelineServerInternal::setMute(std::int32_t sourceId, bool mute)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setMuteInternal(sourceId, mute); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setMute: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setMuteInternal(std::int32_t sourceId, bool mute)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set mute - Gstreamer player has not been loaded");
        return false;
    }

    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set mute - Source with id: %d not found", sourceId);
        return false;
    }

    m_gstPlayer->setMute(sourceIter->first, mute);

    return true;
}

bool MediaPipelineServerInternal::getMute(std::int32_t sourceId, bool &mute)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getMuteInternal(sourceId, mute); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getMute: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getMuteInternal(std::int32_t sourceId, bool &mute)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get mute - Gstreamer player has not been loaded");
        return false;
    }

    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get mute - Source with id: %d not found", sourceId);
        return false;
    }

    return m_gstPlayer->getMute(sourceIter->first, mute);
}

bool MediaPipelineServerInternal::setTextTrackIdentifier(const std::string &textTrackIdentifier)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setTextTrackIdentifierInternal(textTrackIdentifier); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setTextTrackIdentifier: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setTextTrackIdentifierInternal(const std::string &textTrackIdentifier)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set text track identifier - Gstreamer player has not been loaded");
        return false;
    }

    m_gstPlayer->setTextTrackIdentifier(textTrackIdentifier);

    return true;
}

bool MediaPipelineServerInternal::getTextTrackIdentifier(std::string &textTrackIdentifier)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getTextTrackIdentifierInternal(textTrackIdentifier); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getTextTrackIdentifier: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getTextTrackIdentifierInternal(std::string &textTrackIdentifier)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get mute - Gstreamer player has not been loaded");
        return false;
    }

    return m_gstPlayer->getTextTrackIdentifier(textTrackIdentifier);
}

bool MediaPipelineServerInternal::flush(int32_t sourceId, bool resetTime, bool &async)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = flushInternal(sourceId, resetTime, async); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("flush: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setLowLatency(bool lowLatency)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setLowLatencyInternal(lowLatency); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setLowLatency: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setLowLatencyInternal(bool lowLatency)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set low latency - Gstreamer player has not been loaded");
        return false;
    }
    m_IsLowLatencyAudioPlayer = lowLatency;

    return m_gstPlayer->setLowLatency(lowLatency);
}

bool MediaPipelineServerInternal::setSync(bool sync)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setSyncInternal(sync); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setSync: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setSyncInternal(bool sync)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set sync - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->setSync(sync);
}

bool MediaPipelineServerInternal::getSync(bool &sync)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getSyncInternal(sync); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getSync: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getSyncInternal(bool &sync)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get sync - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->getSync(sync);
}

bool MediaPipelineServerInternal::setSyncOff(bool syncOff)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setSyncOffInternal(syncOff); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setSyncOff: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setSyncOffInternal(bool syncOff)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set sync off - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->setSyncOff(syncOff);
}

bool MediaPipelineServerInternal::setStreamSyncMode(int32_t sourceId, int32_t streamSyncMode)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setStreamSyncModeInternal(sourceId, streamSyncMode); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setStreamSyncMode: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setStreamSyncModeInternal(int32_t sourceId, int32_t streamSyncMode)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set stream sync mode - Gstreamer player has not been loaded");
        return false;
    }

    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set stream sync mode - Source with id: %d not found", sourceId);
        return false;
    }

    return m_gstPlayer->setStreamSyncMode(sourceIter->first, streamSyncMode);
}

bool MediaPipelineServerInternal::getStreamSyncMode(int32_t &streamSyncMode)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = getStreamSyncModeInternal(streamSyncMode); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getStreamSyncMode: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getStreamSyncModeInternal(int32_t &streamSyncMode)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get stream sync mode - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->getStreamSyncMode(streamSyncMode);
}

bool MediaPipelineServerInternal::flushInternal(int32_t sourceId, bool resetTime, bool &async)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to flush - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to flush - Source with id: %d not found", sourceId);
        return false;
    }

    m_gstPlayer->flush(sourceIter->first, resetTime, async);

    m_needMediaDataTimers.erase(sourceIter->first);

    // Reset Eos on flush
    auto it = m_isMediaTypeEosMap.find(sourceIter->first);
    if (it != m_isMediaTypeEosMap.end() && it->second)
    {
        it->second = false;
    }

    return true;
}

bool MediaPipelineServerInternal::setSourcePosition(int32_t sourceId, int64_t position, bool resetTime,
                                                    double appliedRate, uint64_t stopPosition)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setSourcePositionInternal(sourceId, position, resetTime, appliedRate, stopPosition); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setSourcePosition: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setSourcePositionInternal(int32_t sourceId, int64_t position, bool resetTime,
                                                            double appliedRate, uint64_t stopPosition)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set source position - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set source position - Source with id: %d not found", sourceId);
        return false;
    }

    m_gstPlayer->setSourcePosition(sourceIter->first, position, resetTime, appliedRate, stopPosition);

    // Reset Eos on seek
    auto it = m_isMediaTypeEosMap.find(sourceIter->first);
    if (it != m_isMediaTypeEosMap.end() && it->second)
    {
        it->second = false;
    }

    return true;
}

bool MediaPipelineServerInternal::setSubtitleOffset(int32_t sourceId, int64_t position)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = setSubtitleOffsetInternal(sourceId, position); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setSubtitleOffset: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setSubtitleOffsetInternal(int32_t sourceId, int64_t position)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set subtitle offset - Gstreamer player has not been loaded");
        return false;
    }
    auto sourceIter = std::find_if(m_attachedSources.begin(), m_attachedSources.end(),
                                   [sourceId](const auto &src) { return src.second == sourceId; });
    if (sourceIter == m_attachedSources.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set subtitle offset - Source with id: %d not found", sourceId);
        return false;
    }

    m_gstPlayer->setSubtitleOffset(position);
    return true;
}

bool MediaPipelineServerInternal::processAudioGap(int64_t position, uint32_t duration, int64_t discontinuityGap,
                                                  bool audioAac)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result = false;
    auto task = [&]() { result = processAudioGapInternal(position, duration, discontinuityGap, audioAac); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("processAudioGap: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::processAudioGapInternal(int64_t position, uint32_t duration, int64_t discontinuityGap,
                                                          bool audioAac)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to process audio gap - Gstreamer player has not been loaded");
        return false;
    }
    m_gstPlayer->processAudioGap(position, duration, discontinuityGap, audioAac);
    return true;
}

bool MediaPipelineServerInternal::setBufferingLimit(uint32_t limitBufferingMs)
{
    bool result = false;
    auto task = [&]() { result = setBufferingLimitInternal(limitBufferingMs); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setBufferingLimit: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setBufferingLimitInternal(uint32_t limitBufferingMs)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set buffering limit - Gstreamer player has not been loaded");
        return false;
    }
    m_gstPlayer->setBufferingLimit(limitBufferingMs);
    return true;
}

bool MediaPipelineServerInternal::getBufferingLimit(uint32_t &limitBufferingMs)
{
    bool result = false;
    auto task = [&]() { result = getBufferingLimitInternal(limitBufferingMs); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getBufferingLimit: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getBufferingLimitInternal(uint32_t &limitBufferingMs)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get buffering limit - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->getBufferingLimit(limitBufferingMs);
}

bool MediaPipelineServerInternal::setUseBuffering(bool useBuffering)
{
    bool result = false;
    auto task = [&]() { result = setUseBufferingInternal(useBuffering); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("setUseBuffering: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::setUseBufferingInternal(bool useBuffering)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set use buffering - Gstreamer player has not been loaded");
        return false;
    }
    m_gstPlayer->setUseBuffering(useBuffering);
    return true;
}

bool MediaPipelineServerInternal::getUseBuffering(bool &useBuffering)
{
    bool result = false;
    auto task = [&]() { result = getUseBufferingInternal(useBuffering); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("getUseBuffering: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::getUseBufferingInternal(bool &useBuffering)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get use buffering - Gstreamer player has not been loaded");
        return false;
    }
    return m_gstPlayer->getUseBuffering(useBuffering);
}

bool MediaPipelineServerInternal::switchSource(const std::unique_ptr<MediaSource> &source)
{
    bool result = false;
    auto task = [&]() { result = switchSourceInternal(source); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("switchSource: main-thread task failed or timed out");
        return false;
    }
    return result;
}

bool MediaPipelineServerInternal::switchSourceInternal(const std::unique_ptr<MediaSource> &source)
{
    if (!m_gstPlayer)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to switch source - Gstreamer player has not been loaded");
        return false;
    }
    m_gstPlayer->switchSource(source);
    return true;
}

AddSegmentStatus MediaPipelineServerInternal::addSegment(uint32_t needDataRequestId,
                                                         const std::unique_ptr<MediaSegment> &mediaSegment)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    AddSegmentStatus status{AddSegmentStatus::ERROR};
    auto task = [&]() { status = addSegmentInternal(needDataRequestId, mediaSegment); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("addSegment: main-thread task failed or timed out");
        return AddSegmentStatus::ERROR;
    }
    return status;
}

AddSegmentStatus MediaPipelineServerInternal::addSegmentInternal(uint32_t needDataRequestId,
                                                                 const std::unique_ptr<MediaSegment> &mediaSegment)
{
    AddSegmentStatus status = m_activeRequests->addSegment(needDataRequestId, mediaSegment);
    if (status != AddSegmentStatus::OK)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to add segment for request id: %u", needDataRequestId);
    }

    return status;
}

std::weak_ptr<IMediaPipelineClient> MediaPipelineServerInternal::getClient()
{
    return m_mediaPipelineClient;
}

void MediaPipelineServerInternal::notifyPlaybackState(PlaybackState state)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, state]()
    {
        m_currentPlaybackState = state;
        if (m_mediaPipelineClient)
        {
            m_mediaPipelineClient->notifyPlaybackState(state);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

bool MediaPipelineServerInternal::notifyNeedMediaData(MediaSourceType mediaSourceType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    // the task won't execute for a disconnected client therefore
    // set a default value of true which will help to stop any further
    // action being taken
    bool result{true};

    auto task = [&]()
    {
        result = notifyNeedMediaDataInternal(mediaSourceType);
        if (result)
        {
            m_needDataDelayCalculator.decreaseNeedMediaDataDelay(mediaSourceType);
        }
    };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("notifyNeedMediaData: main-thread task failed or timed out");
        return false;
    }

    return result;
}

bool MediaPipelineServerInternal::notifyNeedMediaDataInternal(MediaSourceType mediaSourceType)
{
    m_needMediaDataTimers.erase(mediaSourceType);
    m_shmBuffer->clearData(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_sessionId, mediaSourceType);
    const auto kSourceIter = m_attachedSources.find(mediaSourceType);

    if (m_attachedSources.cend() == kSourceIter)
    {
        RIALTO_SERVER_LOG_WARN("NeedMediaData event sending failed for %s - sourceId not found",
                               common::convertMediaSourceType(mediaSourceType));
        return false;
    }
    auto it = m_isMediaTypeEosMap.find(mediaSourceType);
    if (it != m_isMediaTypeEosMap.end() && it->second)
    {
        RIALTO_SERVER_LOG_INFO("EOS, NeedMediaData not needed for %s", common::convertMediaSourceType(mediaSourceType));
        return false;
    }
    NeedMediaData event{m_mediaPipelineClient, *m_activeRequests,   *m_shmBuffer,          m_sessionId,
                        mediaSourceType,       kSourceIter->second, m_currentPlaybackState};
    if (!event.send())
    {
        RIALTO_SERVER_LOG_WARN("NeedMediaData event sending failed for %s",
                               common::convertMediaSourceType(mediaSourceType));
        return false;
    }

    RIALTO_SERVER_LOG_DEBUG("%s NeedMediaData sent.", common::convertMediaSourceType(mediaSourceType));

    return true;
}

bool MediaPipelineServerInternal::notifyNeedMediaDataWithDelay(MediaSourceType mediaSourceType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    // the task won't execute for a disconnected client therefore
    // set a default value of true which will help to stop any further
    // action being taken
    bool result{true};

    auto task = [&]() { result = notifyNeedMediaDataWithDelayInternal(mediaSourceType); };

    if (!m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task))
    {
        RIALTO_SERVER_LOG_ERROR("notifyNeedMediaDataWithDelay: main-thread task failed or timed out");
        return false;
    }

    return result;
}

bool MediaPipelineServerInternal::notifyNeedMediaDataWithDelayInternal(MediaSourceType mediaSourceType)
{
    m_needMediaDataTimers.erase(mediaSourceType);
    m_shmBuffer->clearData(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, m_sessionId, mediaSourceType);
    const auto kSourceIter = m_attachedSources.find(mediaSourceType);

    if (m_attachedSources.cend() == kSourceIter)
    {
        RIALTO_SERVER_LOG_WARN("NeedMediaData event sending failed for %s - sourceId not found",
                               common::convertMediaSourceType(mediaSourceType));
        return false;
    }
    auto it = m_isMediaTypeEosMap.find(mediaSourceType);
    if (it != m_isMediaTypeEosMap.end() && it->second)
    {
        RIALTO_SERVER_LOG_INFO("EOS, NeedMediaData not needed for %s", common::convertMediaSourceType(mediaSourceType));
        return false;
    }

    scheduleNotifyNeedMediaData(mediaSourceType);

    RIALTO_SERVER_LOG_DEBUG("%s NeedMediaData scheduled.", common::convertMediaSourceType(mediaSourceType));

    return true;
}

void MediaPipelineServerInternal::notifyPosition(std::int64_t position)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, position]()
    {
        if (m_mediaPipelineClient)
        {
            m_mediaPipelineClient->notifyPosition(position);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyNetworkState(NetworkState state)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, state]()
    {
        if (m_mediaPipelineClient)
        {
            m_mediaPipelineClient->notifyNetworkState(state);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::clearActiveRequestsCache()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&]() { m_activeRequests->clear(); };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::invalidateActiveRequests(const MediaSourceType &type)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, type]() { m_activeRequests->erase(type); };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyQos(MediaSourceType mediaSourceType, const QosInfo &qosInfo)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, mediaSourceType, qosInfo]()
    {
        if (m_mediaPipelineClient)
        {
            const auto kSourceIter = m_attachedSources.find(mediaSourceType);
            if (m_attachedSources.cend() == kSourceIter)
            {
                RIALTO_SERVER_LOG_WARN("Qos notification failed - sourceId not found for %s",
                                       common::convertMediaSourceType(mediaSourceType));
                return;
            }
            m_mediaPipelineClient->notifyQos(kSourceIter->second, qosInfo);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyMetric(const MetricEvent &metric)
{
    {
        std::lock_guard<std::mutex> lock{m_metricSubscriptionMutex};
        if (m_metricSubscription.find(metric.type) == m_metricSubscription.end())
        {
            return;
        }
    }

    auto task = [&, metric]()
    {
        {
            std::lock_guard<std::mutex> lock{m_metricSubscriptionMutex};
            if (m_metricSubscription.find(metric.type) == m_metricSubscription.end())
            {
                return;
            }
        }

        if (m_mediaPipelineClient)
        {
            m_mediaPipelineClient->notifyMetric(metric);
        }
        else
        {
            RIALTO_SERVER_LOG_WARN("Dropping playback metric event for sourceId: %d - pipeline client is unavailable",
                                   metric.sourceId);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyBufferUnderflow(MediaSourceType mediaSourceType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, mediaSourceType]()
    {
        m_needDataDelayCalculator.resetMediaDataDelay(mediaSourceType);
        if (m_mediaPipelineClient)
        {
            const auto kSourceIter = m_attachedSources.find(mediaSourceType);
            if (m_attachedSources.cend() == kSourceIter)
            {
                RIALTO_SERVER_LOG_WARN("Buffer underflow notification failed - sourceId not found for %s",
                                       common::convertMediaSourceType(mediaSourceType));
                return;
            }
            m_mediaPipelineClient->notifyBufferUnderflow(kSourceIter->second);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyFirstFrameReceived(MediaSourceType mediaSourceType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, mediaSourceType]()
    {
        if (m_mediaPipelineClient)
        {
            const auto kSourceIter = m_attachedSources.find(mediaSourceType);
            if (m_attachedSources.cend() == kSourceIter)
            {
                RIALTO_SERVER_LOG_WARN("First frame notification failed - sourceId not found for %s",
                                       common::convertMediaSourceType(mediaSourceType));
                return;
            }
            m_mediaPipelineClient->notifyFirstFrameReceived(kSourceIter->second);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyPlaybackError(MediaSourceType mediaSourceType, PlaybackError error)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, mediaSourceType, error]()
    {
        if (m_mediaPipelineClient)
        {
            const auto kSourceIter = m_attachedSources.find(mediaSourceType);
            if (m_attachedSources.cend() == kSourceIter)
            {
                RIALTO_SERVER_LOG_WARN("Playback error notification failed - sourceId not found for %s",
                                       common::convertMediaSourceType(mediaSourceType));
                return;
            }
            m_mediaPipelineClient->notifyPlaybackError(kSourceIter->second, error);
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyOutputRestrictionCleared(MediaSourceType mediaSourceType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, mediaSourceType]()
    {
        if (!m_mediaPipelineClient)
        {
            return;
        }
        // Temporary transport until a dedicated IMediaPipelineClient notification is agreed
        if (MediaSourceType::VIDEO == mediaSourceType)
        {
            m_mediaPipelineClient->notifyVideoData(true);
        }
        else if (MediaSourceType::AUDIO == mediaSourceType)
        {
            m_mediaPipelineClient->notifyAudioData(true);
        }
        else
        {
            RIALTO_SERVER_LOG_WARN("Output restriction cleared for unsupported source %s",
                                   common::convertMediaSourceType(mediaSourceType));
        }
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifySourceFlushed(MediaSourceType mediaSourceType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&, mediaSourceType]()
    {
        if (m_mediaPipelineClient)
        {
            const auto kSourceIter = m_attachedSources.find(mediaSourceType);
            if (m_attachedSources.cend() == kSourceIter)
            {
                RIALTO_SERVER_LOG_WARN("Source flushed notification failed - sourceId not found for: %s",
                                       common::convertMediaSourceType(mediaSourceType));
                return;
            }
            m_mediaPipelineClient->notifySourceFlushed(kSourceIter->second);
            RIALTO_SERVER_LOG_DEBUG("%s source flushed", common::convertMediaSourceType(mediaSourceType));
        }
        m_needDataDelayCalculator.resetMediaDataDelay(mediaSourceType);
    };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

void MediaPipelineServerInternal::notifyPlaybackInfo(const PlaybackInfo &playbackInfo)
{
    if (m_mediaPipelineClient)
    {
        m_mediaPipelineClient->notifyPlaybackInfo(playbackInfo);
    }
}

void MediaPipelineServerInternal::scheduleNotifyNeedMediaData(MediaSourceType mediaSourceType)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    auto timer = m_needMediaDataTimers.find(mediaSourceType);
    if (m_needMediaDataTimers.end() != timer && timer->second && timer->second->isActive())
    {
        RIALTO_SERVER_LOG_DEBUG("Skip scheduling need media data for %s - it is already scheduled",
                                common::convertMediaSourceType(mediaSourceType));
        return;
    }

    m_needMediaDataTimers[mediaSourceType] =
        m_timerFactory
            ->createTimer(getNeedMediaDataTimeout(mediaSourceType),
                          [this, mediaSourceType]()
                          {
                              m_mainThread
                                  ->enqueueTask(m_mainThreadClientId,
                                                [this, mediaSourceType]()
                                                {
                                                    m_needMediaDataTimers.erase(mediaSourceType);
                                                    if (!notifyNeedMediaDataInternal(mediaSourceType))
                                                    {
                                                        RIALTO_SERVER_LOG_WARN("Scheduled Need media data sending "
                                                                               "failed for: %s. Scheduling again...",
                                                                               common::convertMediaSourceType(
                                                                                   mediaSourceType));
                                                        scheduleNotifyNeedMediaData(mediaSourceType);
                                                    }
                                                    else
                                                    {
                                                        m_needDataDelayCalculator.increaseNeedMediaDataDelay(
                                                            mediaSourceType);
                                                    }
                                                });
                          });
}

std::chrono::milliseconds MediaPipelineServerInternal::getNeedMediaDataTimeout(MediaSourceType mediaSourceType)
{
    constexpr std::chrono::milliseconds kNeedMediaDataResendTimeMsForLowLatency{5};
    if ((mediaSourceType == MediaSourceType::VIDEO && m_IsLowLatencyVideoPlayer) ||
        (mediaSourceType == MediaSourceType::AUDIO && m_IsLowLatencyAudioPlayer))
    {
        return kNeedMediaDataResendTimeMsForLowLatency;
    }
    return m_needDataDelayCalculator.getNeedMediaDataDelay(mediaSourceType);
}
}; // namespace firebolt::rialto::server
