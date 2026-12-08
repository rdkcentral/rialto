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

#include "MediaPipelineService.h"
#include "IGstCapabilities.h"
#include "IMediaCapabilitiesServerInternal.h"
#include "IMediaPipelineServerInternal.h"
#include "IVideoFrameCaptureService.h"
#include "MediaPipelineMetricsClient.h"
#include "RialtoServerLogging.h"
#include <exception>
#include <future>
#include <string>
#include <utility>
#include <vector>

namespace firebolt::rialto::server::service
{
MediaPipelineService::MediaPipelineService(
    IPlaybackService &playbackService, std::shared_ptr<IMediaPipelineServerInternalFactory> &&mediaPipelineFactory,
    std::shared_ptr<IMediaPipelineCapabilitiesFactory> &&mediaPipelineCapabilitiesFactory,
    IDecryptionService &decryptionService, IPrivateMetricsService &metricsService,
    std::shared_ptr<firebolt::rialto::server::IMediaCapabilitiesServerInternalFactory> &&mediaCapabilitiesFactory)
    : m_playbackService{playbackService}, m_mediaPipelineFactory{std::move(mediaPipelineFactory)},
      m_mediaPipelineCapabilities{mediaPipelineCapabilitiesFactory->createMediaPipelineCapabilities()},
      m_mediaCapabilities{mediaCapabilitiesFactory ? mediaCapabilitiesFactory->createMediaCapabilitiesServerInternal()
                                                   : nullptr},
      m_decryptionService{decryptionService}, m_metricsService{metricsService}
{
    if (!m_mediaPipelineCapabilities)
    {
        throw std::runtime_error("Could not create Media Pipeline Capabilities");
    }

    RIALTO_SERVER_LOG_DEBUG("MediaPipelineService is constructed");
}

MediaPipelineService::~MediaPipelineService()
{
    RIALTO_SERVER_LOG_DEBUG("MediaPipelineService is destructed");
}

void MediaPipelineService::clearMediaPipelines()
{
    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    while (!m_attachedCaptures.empty())
    {
        unbindSessionCaptureLocked(m_attachedCaptures.begin()->first);
    }
    m_mediaPipelines.clear();
}

bool MediaPipelineService::createSession(int sessionId, const std::shared_ptr<IMediaPipelineClient> &mediaPipelineClient,
                                         std::uint32_t maxWidth, std::uint32_t maxHeight)
{
    RIALTO_SERVER_LOG_DEBUG("MediaPipelineService requested to create new session with id: %d", sessionId);
    if (!m_playbackService.isActive())
    {
        RIALTO_SERVER_LOG_ERROR("Skip to create session with id: %d - Session Server in Inactive state", sessionId);
        return false;
    }

    {
        std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
        if (m_mediaPipelines.size() == static_cast<size_t>(m_playbackService.getMaxPlaybacks()))
        {
            RIALTO_SERVER_LOG_ERROR("Unable to create a session with id: %d. Max session number reached.", sessionId);
            return false;
        }
        if (m_mediaPipelines.find(sessionId) != m_mediaPipelines.end())
        {
            RIALTO_SERVER_LOG_ERROR("Session with id: %d already exists", sessionId);
            return false;
        }
        auto shmBuffer = m_playbackService.getShmBuffer();
        m_mediaPipelines.emplace(
            std::make_pair(sessionId,
                           m_mediaPipelineFactory
                               ->createMediaPipelineServerInternal(std::make_shared<
                                                                       MediaPipelineMetricsClient>(sessionId,
                                                                                                   mediaPipelineClient,
                                                                                                   m_metricsService),
                                                                   VideoRequirements{maxWidth, maxHeight}, sessionId,
                                                                   shmBuffer, m_decryptionService)));
        if (!m_mediaPipelines.at(sessionId))
        {
            RIALTO_SERVER_LOG_ERROR("Could not create MediaPipeline for session with id: %d", sessionId);
            m_mediaPipelines.erase(sessionId);
            return false;
        }
    }

    RIALTO_SERVER_LOG_INFO("New session with id: %d created", sessionId);
    return true;
}

bool MediaPipelineService::destroySession(int sessionId)
{
    RIALTO_SERVER_LOG_DEBUG("MediaPipelineService requested to destroy session with id: %d", sessionId);
    {
        std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
        auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
        if (mediaPipelineIter == m_mediaPipelines.end())
        {
            RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
            return false;
        }
        unbindSessionCaptureLocked(sessionId); // destroying a pipeline detaches its capture
        m_mediaPipelines.erase(mediaPipelineIter);
    }
    RIALTO_SERVER_LOG_INFO("Session with id: %d destroyed", sessionId);
    return true;
}

bool MediaPipelineService::load(int sessionId, MediaType type, const std::string &mimeType, const std::string &url,
                                bool isLive)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to load session with id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->load(type, mimeType, url, isLive);
}

bool MediaPipelineService::attachSource(int sessionId, const std::unique_ptr<IMediaPipeline::MediaSource> &source)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to attach source, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->attachSource(source);
}

bool MediaPipelineService::removeSource(int sessionId, std::int32_t sourceId)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to remove source, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->removeSource(sourceId);
}

bool MediaPipelineService::allSourcesAttached(int sessionId)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService notified that all sources were attached, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    if (!mediaPipelineIter->second->allSourcesAttached())
    {
        return false;
    }
    // a committed capture's acquire and release calls find its session runtime through the registry
    auto attachedIter = m_attachedCaptures.find(sessionId);
    if (attachedIter != m_attachedCaptures.end())
    {
        m_playbackService.getVideoFrameCaptureService().setCaptureRuntime(attachedIter->second.clientId,
                                                                          attachedIter->second.captureId,
                                                                          mediaPipelineIter->second->captureRuntime());
    }
    return true;
}

bool MediaPipelineService::play(int sessionId, bool &async)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to play, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->play(async);
}

bool MediaPipelineService::pause(int sessionId)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to pause, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->pause();
}

bool MediaPipelineService::stop(int sessionId)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to stop, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->stop();
}

bool MediaPipelineService::setPlaybackRate(int sessionId, double rate)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to set playback rate, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setPlaybackRate(rate);
}

bool MediaPipelineService::setPosition(int sessionId, std::int64_t position)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to set position, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setPosition(position);
}

bool MediaPipelineService::getPosition(int sessionId, std::int64_t &position)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to get position, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getPosition(position);
}

bool MediaPipelineService::getDuration(int sessionId, std::int64_t &duration)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to get duration, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getDuration(duration);
}

bool MediaPipelineService::setImmediateOutput(int sessionId, int32_t sourceId, bool immediateOutput)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to setImmediateOutput, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setImmediateOutput(sourceId, immediateOutput);
}

bool MediaPipelineService::setReportDecodeErrors(int sessionId, int32_t sourceId, bool reportDecodeErrors)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to setReportDecodeErrors, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setReportDecodeErrors(sourceId, reportDecodeErrors);
}

bool MediaPipelineService::setMetricSubscription(int sessionId, const std::vector<MetricType> &types)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to setMetricSubscription, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setMetricSubscription(types);
}

bool MediaPipelineService::getQueuedFrames(int sessionId, int32_t sourceId, uint32_t &queuedFrames)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to getQueuedFrames, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getQueuedFrames(sourceId, queuedFrames);
}

bool MediaPipelineService::getImmediateOutput(int sessionId, int32_t sourceId, bool &immediateOutput)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to getImmediateOutput, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getImmediateOutput(sourceId, immediateOutput);
}

bool MediaPipelineService::getStats(int sessionId, int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to get stats, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getStats(sourceId, renderedFrames, droppedFrames);
}

bool MediaPipelineService::getFrameCounters(int sessionId, int32_t sourceId, uint64_t &renderedFrames,
                                            uint64_t &droppedFrames, uint64_t &corruptedFrames, uint64_t &timestamp)
{
    RIALTO_SERVER_LOG_DEBUG("Looking up playback metrics sessionId: %d, sourceId: %d", sessionId, sourceId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("No session for playback metrics request, sessionId: %d, sourceId: %d", sessionId,
                                sourceId);
        return false;
    }
    const bool success = mediaPipelineIter->second->getFrameCounters(sessionId, sourceId, renderedFrames, droppedFrames,
                                                                     corruptedFrames, timestamp);
    RIALTO_SERVER_LOG_DEBUG("Playback metrics lookup %s for sessionId: %d, sourceId: %d",
                            success ? "succeeded" : "failed", sessionId, sourceId);
    return success;
}

bool MediaPipelineService::setVideoWindow(int sessionId, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                                          std::uint32_t height)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to set video window, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setVideoWindow(x, y, width, height);
}

bool MediaPipelineService::attachVideoFrameCapture(int sessionId, std::uint64_t captureClientId, std::uint32_t captureId)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to attach video frame capture %u, session id: %d", captureId,
                           sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    // the registry rejects another client's capture and one attached elsewhere; the session checks its state
    IVideoFrameCaptureService &captureService{m_playbackService.getVideoFrameCaptureService()};
    if (!captureService.bindCapture(captureClientId, captureId, sessionId))
    {
        return false;
    }
    if (!mediaPipelineIter->second->attachCapture(captureId))
    {
        captureService.unbindCapture(captureClientId, captureId);
        return false;
    }
    m_attachedCaptures[sessionId] = AttachedCapture{captureClientId, captureId};
    return true;
}

bool MediaPipelineService::detachVideoFrameCapture(int sessionId)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to detach video frame capture, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    std::uint32_t captureId{0};
    if (!mediaPipelineIter->second->detachCapture(captureId))
    {
        return false;
    }
    unbindSessionCaptureLocked(sessionId);
    return true;
}

void MediaPipelineService::dropVideoFrameCapture(int sessionId, std::uint32_t captureId)
{
    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto attachedIter = m_attachedCaptures.find(sessionId);
    if (attachedIter == m_attachedCaptures.end() || attachedIter->second.captureId != captureId)
    {
        return;
    }
    m_attachedCaptures.erase(attachedIter); // the registration, and so its binding, is already gone
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter != m_mediaPipelines.end())
    {
        mediaPipelineIter->second->dropCapture(captureId);
    }
}

void MediaPipelineService::unbindSessionCaptureLocked(int sessionId)
{
    auto attachedIter = m_attachedCaptures.find(sessionId);
    if (attachedIter == m_attachedCaptures.end())
    {
        return;
    }
    m_playbackService.getVideoFrameCaptureService().unbindCapture(attachedIter->second.clientId,
                                                                  attachedIter->second.captureId);
    m_attachedCaptures.erase(attachedIter);
}

bool MediaPipelineService::haveData(int sessionId, MediaSourceStatus status, std::uint32_t numFrames,
                                    std::uint32_t needDataRequestId)
{
    RIALTO_SERVER_LOG_DEBUG("New data available, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->haveData(status, numFrames, needDataRequestId);
}

bool MediaPipelineService::renderFrame(int sessionId)
{
    RIALTO_SERVER_LOG_DEBUG("Render frame requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->renderFrame();
}
bool MediaPipelineService::setVolume(int sessionId, double targetVolume, uint32_t volumeDuration, EaseType easeType)
{
    RIALTO_SERVER_LOG_DEBUG("Set volume requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setVolume(targetVolume, volumeDuration, easeType);
}

bool MediaPipelineService::getVolume(int sessionId, double &volume)
{
    RIALTO_SERVER_LOG_DEBUG("Get volume requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getVolume(volume);
}

bool MediaPipelineService::setMute(int sessionId, std::int32_t sourceId, bool mute)
{
    RIALTO_SERVER_LOG_DEBUG("Set mute requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setMute(sourceId, mute);
}

bool MediaPipelineService::getMute(int sessionId, std::int32_t sourceId, bool &mute)
{
    RIALTO_SERVER_LOG_DEBUG("Get mute requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getMute(sourceId, mute);
}

bool MediaPipelineService::setTextTrackIdentifier(int sessionId, const std::string &textTrackIdentifier)
{
    RIALTO_SERVER_LOG_DEBUG("Set text track identifier requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setTextTrackIdentifier(textTrackIdentifier);
}

bool MediaPipelineService::getTextTrackIdentifier(int sessionId, std::string &textTrackIdentifier)
{
    RIALTO_SERVER_LOG_DEBUG("Get text track identifier requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getTextTrackIdentifier(textTrackIdentifier);
}

bool MediaPipelineService::setLowLatency(int sessionId, bool lowLatency)
{
    RIALTO_SERVER_LOG_DEBUG("Set low latency requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setLowLatency(lowLatency);
}

bool MediaPipelineService::setSync(int sessionId, bool sync)
{
    RIALTO_SERVER_LOG_DEBUG("Set sync requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setSync(sync);
}

bool MediaPipelineService::getSync(int sessionId, bool &sync)
{
    RIALTO_SERVER_LOG_DEBUG("Get sync requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getSync(sync);
}

bool MediaPipelineService::setSyncOff(int sessionId, bool syncOff)
{
    RIALTO_SERVER_LOG_DEBUG("Set sync off requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setSyncOff(syncOff);
}

bool MediaPipelineService::setStreamSyncMode(int sessionId, int32_t sourceId, int32_t streamSyncMode)
{
    RIALTO_SERVER_LOG_DEBUG("Set stream sync mode requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setStreamSyncMode(sourceId, streamSyncMode);
}

bool MediaPipelineService::getStreamSyncMode(int sessionId, int32_t &streamSyncMode)
{
    RIALTO_SERVER_LOG_DEBUG("Get stream sync mode requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getStreamSyncMode(streamSyncMode);
}

bool MediaPipelineService::flush(int sessionId, std::int32_t sourceId, bool resetTime, bool &isAsync)
{
    RIALTO_SERVER_LOG_DEBUG("Flush requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->flush(sourceId, resetTime, isAsync);
}

bool MediaPipelineService::setSourcePosition(int sessionId, int32_t sourceId, int64_t position, bool resetTime,
                                             double appliedRate, uint64_t stopPosition)
{
    RIALTO_SERVER_LOG_DEBUG("Set Source Position requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setSourcePosition(sourceId, position, resetTime, appliedRate, stopPosition);
}

bool MediaPipelineService::setSubtitleOffset(int sessionId, int32_t sourceId, int64_t position)
{
    RIALTO_SERVER_LOG_DEBUG("Set Subtitle Offset requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setSubtitleOffset(sourceId, position);
}

bool MediaPipelineService::processAudioGap(int sessionId, int64_t position, uint32_t duration, int64_t discontinuityGap,
                                           bool audioAac)
{
    RIALTO_SERVER_LOG_DEBUG("Process Audio Gap requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->processAudioGap(position, duration, discontinuityGap, audioAac);
}

bool MediaPipelineService::setBufferingLimit(int sessionId, uint32_t limitBufferingMs)
{
    RIALTO_SERVER_LOG_DEBUG("Set buffering limit requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setBufferingLimit(limitBufferingMs);
}

bool MediaPipelineService::getBufferingLimit(int sessionId, uint32_t &limitBufferingMs)
{
    RIALTO_SERVER_LOG_DEBUG("Get buffering limit requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getBufferingLimit(limitBufferingMs);
}

bool MediaPipelineService::setUseBuffering(int sessionId, bool useBuffering)
{
    RIALTO_SERVER_LOG_DEBUG("Set use buffering requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->setUseBuffering(useBuffering);
}

bool MediaPipelineService::getUseBuffering(int sessionId, bool &useBuffering)
{
    RIALTO_SERVER_LOG_DEBUG("Get use buffering requested, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exist", sessionId);
        return false;
    }
    return mediaPipelineIter->second->getUseBuffering(useBuffering);
}

bool MediaPipelineService::switchSource(int sessionId, const std::unique_ptr<IMediaPipeline::MediaSource> &source)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested to switch source, session id: %d", sessionId);

    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    auto mediaPipelineIter = m_mediaPipelines.find(sessionId);
    if (mediaPipelineIter == m_mediaPipelines.end())
    {
        RIALTO_SERVER_LOG_ERROR("Session with id: %d does not exists", sessionId);
        return false;
    }
    return mediaPipelineIter->second->switchSource(source);
}

bool MediaPipelineService::isVideoMaster(bool &isVideoMaster)
{
    RIALTO_SERVER_LOG_INFO("MediaPipelineService requested check if video is master");

    return m_mediaPipelineCapabilities->isVideoMaster(isVideoMaster);
}

std::vector<std::string> MediaPipelineService::getSupportedMimeTypes(MediaSourceType type)
{
    return m_mediaPipelineCapabilities->getSupportedMimeTypes(type);
}

bool MediaPipelineService::isMimeTypeSupported(const std::string &mimeType)
{
    return m_mediaPipelineCapabilities->isMimeTypeSupported(mimeType);
}

std::vector<std::string> MediaPipelineService::getSupportedProperties(MediaSourceType mediaType,
                                                                      const std::vector<std::string> &propertyNames)
{
    return m_mediaPipelineCapabilities->getSupportedProperties(mediaType, propertyNames);
}

void MediaPipelineService::ping(const std::shared_ptr<IHeartbeatProcedure> &heartbeatProcedure)
{
    RIALTO_SERVER_LOG_DEBUG("Ping requested");
    std::lock_guard<std::mutex> lock{m_mediaPipelineMutex};
    for (const auto &mediaPipelinePair : m_mediaPipelines)
    {
        auto &mediaPipeline = mediaPipelinePair.second;
        mediaPipeline->ping(heartbeatProcedure->createHandler());
    }
}

common::AudioDecoderCapabilities MediaPipelineService::getSupportedAudioCapabilities()
{
    RIALTO_SERVER_LOG_DEBUG("GetSupportedAudioCapabilities requested");

    if (m_mediaCapabilities)
    {
        return m_mediaCapabilities->getSupportedAudioCapabilities();
    }

    return common::AudioDecoderCapabilities();
}

common::VideoDecoderCapabilities MediaPipelineService::getSupportedVideoCapabilities()
{
    RIALTO_SERVER_LOG_DEBUG("GetSupportedVideoCapabilities requested");

    if (m_mediaCapabilities)
    {
        return m_mediaCapabilities->getSupportedVideoCapabilities();
    }

    return common::VideoDecoderCapabilities();
}

void MediaPipelineService::setPreloadedCapabilities(const std::optional<common::AudioDecoderCapabilities> &audioCaps,
                                                    const std::optional<common::VideoDecoderCapabilities> &videoCaps)
{
    RIALTO_SERVER_LOG_DEBUG("setPreloadedCapabilities called with audio: %s, video: %s",
                            audioCaps.has_value() ? "yes" : "no", videoCaps.has_value() ? "yes" : "no");

    // Delegate to MediaCapabilitiesServerInternal to store preloaded state
    if (m_mediaCapabilities)
    {
        m_mediaCapabilities->setPreloadedCapabilities(audioCaps, videoCaps);
    }
}

} // namespace firebolt::rialto::server::service
