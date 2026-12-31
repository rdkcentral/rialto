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

#ifndef FIREBOLT_RIALTO_SERVER_SERVICE_I_MEDIA_PIPELINE_SERVICE_H_
#define FIREBOLT_RIALTO_SERVER_SERVICE_I_MEDIA_PIPELINE_SERVICE_H_

#include "IHeartbeatProcedure.h"
#include "IMediaPipeline.h"
#include "IVideoFrameCapture.h"
#include "IVideoFrameCaptureServerInternal.h"
#include "MediaCommon.h"
#include <AudioDecoderCapabilities.h>
#include <VideoDecoderCapabilities.h>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace firebolt::rialto::server::service
{
class IMediaPipelineService
{
public:
    IMediaPipelineService() = default;
    virtual ~IMediaPipelineService() = default;

    IMediaPipelineService(const IMediaPipelineService &) = delete;
    IMediaPipelineService(IMediaPipelineService &&) = delete;
    IMediaPipelineService &operator=(const IMediaPipelineService &) = delete;
    IMediaPipelineService &operator=(IMediaPipelineService &&) = delete;

    virtual bool createSession(int sessionId, const std::shared_ptr<IMediaPipelineClient> &mediaPipelineClient,
                               std::uint32_t maxWidth, std::uint32_t maxHeight) = 0;
    virtual bool destroySession(int sessionId) = 0;
    virtual bool load(int sessionId, MediaType type, const std::string &mimeType, const std::string &url, bool isLive) = 0;
    virtual bool attachSource(int sessionId, const std::unique_ptr<IMediaPipeline::MediaSource> &source) = 0;
    /**
     * Carries the same owning capture sidecar created for a video attach; null preserves ordinary attachment.
     * False means synchronous attachment failed without publishing a capture association.
     * Success does not imply sink binding or pool admission; later setup failures use playback notifications.
     */
    virtual bool attachSource(int sessionId, const std::unique_ptr<IMediaPipeline::MediaSource> &source,
                              const std::shared_ptr<IVideoFrameCaptureServerInternal> &capture) = 0;
    virtual bool removeSource(int sessionId, std::int32_t sourceId) = 0;
    virtual bool allSourcesAttached(int sessionId) = 0;
    virtual VideoFrameCaptureStatus getVideoFrameCaptureCapabilities(int sessionId, int32_t sourceId,
                                                                     VideoFrameCaptureCaps &out) = 0;
    virtual VideoFrameCaptureStatus acquireCurrentFrame(int sessionId, int32_t sourceId,
                                                        std::shared_ptr<IVideoFrame> &out) = 0;
    virtual VideoFrameCaptureStatus releaseFrame(int sessionId, int32_t sourceId, uint32_t poolId, uint32_t slotIndex,
                                                 uint64_t acquisitionToken) = 0;
    virtual bool play(int sessionId, bool &async) = 0;
    virtual bool pause(int sessionId) = 0;
    virtual bool stop(int sessionId) = 0;
    virtual bool setPlaybackRate(int sessionId, double rate) = 0;
    virtual bool setPosition(int sessionId, std::int64_t position) = 0;
    virtual bool getPosition(int sessionId, std::int64_t &position) = 0;
    virtual bool setImmediateOutput(int sessionId, int32_t sourceId, bool immediateOutput) = 0;
    virtual bool setReportDecodeErrors(int sessionId, int32_t sourceId, bool reportDecodeErrors) = 0;
    virtual bool setMetricSubscription(int sessionId, const std::vector<MetricType> &types) = 0;
    virtual bool getQueuedFrames(int sessionId, int32_t sourceId, uint32_t &queuedFrames) = 0;
    virtual bool getImmediateOutput(int sessionId, int32_t sourceId, bool &immediateOutput) = 0;
    virtual bool getStats(int sessionId, int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames) = 0;
    virtual bool getFrameCounters(int sessionId, int32_t sourceId, uint64_t &renderedFrames, uint64_t &droppedFrames,
                                  uint64_t &corruptedFrames, uint64_t &timestamp) = 0;
    virtual bool setVideoWindow(int sessionId, std::uint32_t x, std::uint32_t y, std::uint32_t width,
                                std::uint32_t height) = 0;
    virtual bool haveData(int sessionId, MediaSourceStatus status, std::uint32_t numFrames,
                          std::uint32_t needDataRequestId) = 0;
    virtual bool renderFrame(int sessionId) = 0;
    virtual bool setVolume(int sessionId, double targetVolume, uint32_t volumeDuration, EaseType easeType) = 0;
    virtual bool getVolume(int sessionId, double &volume) = 0;
    virtual bool setMute(int sessionId, std::int32_t sourceId, bool mute) = 0;
    virtual bool getMute(int sessionId, std::int32_t sourceId, bool &mute) = 0;
    virtual bool setTextTrackIdentifier(int sessionId, const std::string &textTrackIdentifier) = 0;
    virtual bool getTextTrackIdentifier(int sessionId, std::string &textTrackIdentifier) = 0;
    virtual bool setLowLatency(int sessionId, bool lowLatency) = 0;
    virtual bool setSync(int sessionId, bool sync) = 0;
    virtual bool getSync(int sessionId, bool &sync) = 0;
    virtual bool setSyncOff(int sessionId, bool syncOff) = 0;
    virtual bool setStreamSyncMode(int sessionId, int32_t sourceId, int32_t streamSyncMode) = 0;
    virtual bool getStreamSyncMode(int sessionId, int32_t &streamSyncMode) = 0;
    virtual bool flush(int sessionId, std::int32_t sourceId, bool resetTime, bool &isAsync) = 0;
    virtual bool setSourcePosition(int sessionId, int32_t sourceId, int64_t position, bool resetTime,
                                   double appliedRate, uint64_t stopPosition) = 0;
    virtual bool setSubtitleOffset(int sessionId, int32_t sourceId, int64_t position) = 0;
    virtual bool processAudioGap(int sessionId, int64_t position, uint32_t duration, int64_t discontinuityGap,
                                 bool audioAac) = 0;
    virtual bool setBufferingLimit(int sessionId, uint32_t limitBufferingMs) = 0;
    virtual bool getBufferingLimit(int sessionId, uint32_t &limitBufferingMs) = 0;
    virtual bool setUseBuffering(int sessionId, bool useBuffering) = 0;
    virtual bool getUseBuffering(int sessionId, bool &useBuffering) = 0;
    virtual bool setBatchDecryption(int sessionId, bool batchDecryption) = 0;
    virtual std::vector<std::string> getSupportedMimeTypes(MediaSourceType type) = 0;
    virtual bool isMimeTypeSupported(const std::string &mimeType) = 0;
    virtual std::vector<std::string> getSupportedProperties(MediaSourceType mediaType,
                                                            const std::vector<std::string> &propertyNames) = 0;
    virtual void ping(const std::shared_ptr<IHeartbeatProcedure> &heartbeatProcedure) = 0;
    virtual bool switchSource(int sessionId, const std::unique_ptr<IMediaPipeline::MediaSource> &source) = 0;
    virtual bool isVideoMaster(bool &isVideoMaster) = 0;
    virtual bool getDuration(int sessionId, std::int64_t &duration) = 0;
    virtual common::AudioDecoderCapabilities getSupportedAudioCapabilities() = 0;
    virtual common::VideoDecoderCapabilities getSupportedVideoCapabilities() = 0;
    virtual void setPreloadedCapabilities(const std::optional<common::AudioDecoderCapabilities> &audioCaps,
                                          const std::optional<common::VideoDecoderCapabilities> &videoCaps) = 0;
};
} // namespace firebolt::rialto::server::service

#endif // FIREBOLT_RIALTO_SERVER_SERVICE_I_MEDIA_PIPELINE_SERVICE_H_
