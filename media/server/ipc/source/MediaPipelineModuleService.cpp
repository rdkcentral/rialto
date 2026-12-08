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

#include "MediaPipelineModuleService.h"
#include "IMediaPipelineService.h"
#include "IPrivateMetricsModuleService.h"
#include "MediaPipelineClient.h"
#include "RialtoCommonModule.h"
#include "RialtoServerLogging.h"
#include <IIpcController.h>
#include <algorithm>
#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
int generateSessionId()
{
    static int sessionId{0};
    return sessionId++;
}

firebolt::rialto::MediaType convertMediaType(const firebolt::rialto::LoadRequest_MediaType &mediaType)
{
    switch (mediaType)
    {
    case firebolt::rialto::LoadRequest_MediaType::LoadRequest_MediaType_UNKNOWN:
    {
        return firebolt::rialto::MediaType::UNKNOWN;
    }
    case firebolt::rialto::LoadRequest_MediaType::LoadRequest_MediaType_MSE:
    {
        return firebolt::rialto::MediaType::MSE;
    }
    }
    return firebolt::rialto::MediaType::UNKNOWN;
}

firebolt::rialto::EaseType convertEaseType(const firebolt::rialto::SetVolumeRequest_EaseType &easeType)
{
    switch (easeType)
    {
    case firebolt::rialto::SetVolumeRequest_EaseType::SetVolumeRequest_EaseType_EASE_LINEAR:
    {
        return firebolt::rialto::EaseType::EASE_LINEAR;
    }
    case firebolt::rialto::SetVolumeRequest_EaseType::SetVolumeRequest_EaseType_EASE_IN_CUBIC:
    {
        return firebolt::rialto::EaseType::EASE_IN_CUBIC;
    }
    case firebolt::rialto::SetVolumeRequest_EaseType::SetVolumeRequest_EaseType_EASE_OUT_CUBIC:
    {
        return firebolt::rialto::EaseType::EASE_OUT_CUBIC;
    }
    }
    return firebolt::rialto::EaseType::EASE_LINEAR;
}

firebolt::rialto::MediaSourceStatus
convertMediaSourceStatus(const firebolt::rialto::HaveDataRequest_MediaSourceStatus &status)
{
    switch (status)
    {
    case firebolt::rialto::HaveDataRequest_MediaSourceStatus_UNKNOWN:
    {
        return firebolt::rialto::MediaSourceStatus::ERROR;
    }
    case firebolt::rialto::HaveDataRequest_MediaSourceStatus_OK:
    {
        return firebolt::rialto::MediaSourceStatus::OK;
    }
    case firebolt::rialto::HaveDataRequest_MediaSourceStatus_EOS:
    {
        return firebolt::rialto::MediaSourceStatus::EOS;
    }
    case firebolt::rialto::HaveDataRequest_MediaSourceStatus_ERROR:
    {
        return firebolt::rialto::MediaSourceStatus::ERROR;
    }
    case firebolt::rialto::HaveDataRequest_MediaSourceStatus_CODEC_CHANGED:
    {
        return firebolt::rialto::MediaSourceStatus::CODEC_CHANGED;
    }
    case firebolt::rialto::HaveDataRequest_MediaSourceStatus_NO_AVAILABLE_SAMPLES:
    {
        return firebolt::rialto::MediaSourceStatus::NO_AVAILABLE_SAMPLES;
    }
    case firebolt::rialto::HaveDataRequest_MediaSourceStatus_NO_SPACE_FOR_SAMPLES:
    {
        return firebolt::rialto::MediaSourceStatus::NO_SPACE_FOR_SAMPLES;
    }
    }
    return firebolt::rialto::MediaSourceStatus::ERROR;
}

firebolt::rialto::SourceConfigType convertConfigType(const firebolt::rialto::AttachSourceRequest_ConfigType &configType)
{
    switch (configType)
    {
    case firebolt::rialto::AttachSourceRequest_ConfigType_CONFIG_TYPE_UNKNOWN:
    {
        return firebolt::rialto::SourceConfigType::UNKNOWN;
    }
    case firebolt::rialto::AttachSourceRequest_ConfigType_CONFIG_TYPE_AUDIO:
    {
        return firebolt::rialto::SourceConfigType::AUDIO;
    }
    case firebolt::rialto::AttachSourceRequest_ConfigType_CONFIG_TYPE_VIDEO:
    {
        return firebolt::rialto::SourceConfigType::VIDEO;
    }
    case firebolt::rialto::AttachSourceRequest_ConfigType_CONFIG_TYPE_VIDEO_DOLBY_VISION:
    {
        return firebolt::rialto::SourceConfigType::VIDEO_DOLBY_VISION;
    }
    case firebolt::rialto::AttachSourceRequest_ConfigType_CONFIG_TYPE_SUBTITLE:
    {
        return firebolt::rialto::SourceConfigType::SUBTITLE;
    }
    }
    return firebolt::rialto::SourceConfigType::UNKNOWN;
}

firebolt::rialto::SegmentAlignment
convertSegmentAlignment(const firebolt::rialto::AttachSourceRequest_SegmentAlignment &alignment)
{
    switch (alignment)
    {
    case firebolt::rialto::AttachSourceRequest_SegmentAlignment_ALIGNMENT_UNDEFINED:
    {
        return firebolt::rialto::SegmentAlignment::UNDEFINED;
    }
    case firebolt::rialto::AttachSourceRequest_SegmentAlignment_ALIGNMENT_NAL:
    {
        return firebolt::rialto::SegmentAlignment::NAL;
    }
    case firebolt::rialto::AttachSourceRequest_SegmentAlignment_ALIGNMENT_AU:
    {
        return firebolt::rialto::SegmentAlignment::AU;
    }
    }

    return firebolt::rialto::SegmentAlignment::UNDEFINED;
}

firebolt::rialto::StreamFormat convertStreamFormat(const firebolt::rialto::AttachSourceRequest_StreamFormat &streamFormat)
{
    switch (streamFormat)
    {
    case firebolt::rialto::AttachSourceRequest_StreamFormat_STREAM_FORMAT_RAW:
    {
        return firebolt::rialto::StreamFormat::RAW;
    }
    case firebolt::rialto::AttachSourceRequest_StreamFormat_STREAM_FORMAT_AVC:
    {
        return firebolt::rialto::StreamFormat::AVC;
    }
    case firebolt::rialto::AttachSourceRequest_StreamFormat_STREAM_FORMAT_BYTE_STREAM:
    {
        return firebolt::rialto::StreamFormat::BYTE_STREAM;
    }
    case firebolt::rialto::AttachSourceRequest_StreamFormat_STREAM_FORMAT_HVC1:
    {
        return firebolt::rialto::StreamFormat::HVC1;
    }
    case firebolt::rialto::AttachSourceRequest_StreamFormat_STREAM_FORMAT_HEV1:
    {
        return firebolt::rialto::StreamFormat::HEV1;
    }
    default:
        return firebolt::rialto::StreamFormat::UNDEFINED;
    }
}

firebolt::rialto::CodecDataType convertCodecDataType(const firebolt::rialto::AttachSourceRequest_CodecData_Type &type)
{
    if (firebolt::rialto::AttachSourceRequest_CodecData_Type_STRING == type)
    {
        return firebolt::rialto::CodecDataType::STRING;
    }
    return firebolt::rialto::CodecDataType::BUFFER;
}

firebolt::rialto::Format convertFormat(const firebolt::rialto::AttachSourceRequest_AudioConfig_Format &format)
{
    static const std::unordered_map<firebolt::rialto::AttachSourceRequest_AudioConfig_Format, firebolt::rialto::Format>
        kFormatConversionMap{
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S8, firebolt::rialto::Format::S8},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U8, firebolt::rialto::Format::U8},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S16LE, firebolt::rialto::Format::S16LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S16BE, firebolt::rialto::Format::S16BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U16LE, firebolt::rialto::Format::U16LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U16BE, firebolt::rialto::Format::U16BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S24_32LE, firebolt::rialto::Format::S24_32LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S24_32BE, firebolt::rialto::Format::S24_32BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U24_32LE, firebolt::rialto::Format::U24_32LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U24_32BE, firebolt::rialto::Format::U24_32BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S32LE, firebolt::rialto::Format::S32LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S32BE, firebolt::rialto::Format::S32BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U32LE, firebolt::rialto::Format::U32LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U32BE, firebolt::rialto::Format::U32BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S24LE, firebolt::rialto::Format::S24LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S24BE, firebolt::rialto::Format::S24BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U24LE, firebolt::rialto::Format::U24LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U24BE, firebolt::rialto::Format::U24BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S20LE, firebolt::rialto::Format::S20LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S20BE, firebolt::rialto::Format::S20BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U20LE, firebolt::rialto::Format::U20LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U20BE, firebolt::rialto::Format::U20BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S18LE, firebolt::rialto::Format::S18LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_S18BE, firebolt::rialto::Format::S18BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U18LE, firebolt::rialto::Format::U18LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_U18BE, firebolt::rialto::Format::U18BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_F32LE, firebolt::rialto::Format::F32LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_F32BE, firebolt::rialto::Format::F32BE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_F64LE, firebolt::rialto::Format::F64LE},
            {firebolt::rialto::AttachSourceRequest_AudioConfig_Format_F64BE, firebolt::rialto::Format::F64BE}};
    const auto kIt = kFormatConversionMap.find(format);
    if (kFormatConversionMap.end() != kIt)
    {
        return kIt->second;
    }
    return firebolt::rialto::Format::S8;
}

firebolt::rialto::Layout convertLayout(const firebolt::rialto::AttachSourceRequest_AudioConfig_Layout &layout)
{
    static const std::unordered_map<firebolt::rialto::AttachSourceRequest_AudioConfig_Layout, firebolt::rialto::Layout>
        kLayoutConversionMap{{firebolt::rialto::AttachSourceRequest_AudioConfig_Layout_INTERLEAVED,
                              firebolt::rialto::Layout::INTERLEAVED},
                             {firebolt::rialto::AttachSourceRequest_AudioConfig_Layout_NON_INTERLEAVED,
                              firebolt::rialto::Layout::NON_INTERLEAVED}};
    const auto kIt = kLayoutConversionMap.find(layout);
    if (kLayoutConversionMap.end() != kIt)
    {
        return kIt->second;
    }
    return firebolt::rialto::Layout::INTERLEAVED;
}
} // namespace

namespace firebolt::rialto::server::ipc
{
std::shared_ptr<IMediaPipelineModuleServiceFactory> IMediaPipelineModuleServiceFactory::createFactory()
{
    std::shared_ptr<IMediaPipelineModuleServiceFactory> factory;

    try
    {
        factory = std::make_shared<MediaPipelineModuleServiceFactory>();
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the media player module service factory, reason: %s", e.what());
    }

    return factory;
}

std::shared_ptr<IMediaPipelineModuleService>
MediaPipelineModuleServiceFactory::create(service::IMediaPipelineService &mediaPipelineService) const
{
    std::shared_ptr<IMediaPipelineModuleService> mediaPipelineModule;

    try
    {
        mediaPipelineModule = std::make_shared<MediaPipelineModuleService>(mediaPipelineService);
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the media player module service, reason: %s", e.what());
    }

    return mediaPipelineModule;
}

MediaPipelineModuleService::MediaPipelineModuleService(service::IMediaPipelineService &mediaPipelineService)
    : m_mediaPipelineService{mediaPipelineService}
{
}

MediaPipelineModuleService::~MediaPipelineModuleService() {}

void MediaPipelineModuleService::clientConnected(const std::shared_ptr<::firebolt::rialto::ipc::IClient> &ipcClient)
{
    RIALTO_SERVER_LOG_INFO("Client Connected!");
    {
        m_clientSessions.emplace(ipcClient, std::set<int>());
    }
    ipcClient->exportService(shared_from_this());
}

void MediaPipelineModuleService::clientDisconnected(const std::shared_ptr<::firebolt::rialto::ipc::IClient> &ipcClient)
{
    RIALTO_SERVER_LOG_INFO("Client disconnected!");
    std::set<int> sessionIds;
    {
        auto sessionIter = m_clientSessions.find(ipcClient);
        if (sessionIter == m_clientSessions.end())
        {
            RIALTO_SERVER_LOG_ERROR("unknown client disconnected");
            return;
        }
        sessionIds = sessionIter->second; // copy to avoid deadlock
        m_clientSessions.erase(sessionIter);
    }
    for (const auto &sessionId : sessionIds)
    {
        m_mediaPipelineService.destroySession(sessionId);
        m_sessionSources.erase(sessionId);
        m_sessionImmediateOutput.erase(sessionId);
    }
}

void MediaPipelineModuleService::createSession(::google::protobuf::RpcController *controller,
                                               const ::firebolt::rialto::CreateSessionRequest *request,
                                               ::firebolt::rialto::CreateSessionResponse *response,
                                               ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    auto ipcController = dynamic_cast<firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        RIALTO_SERVER_LOG_ERROR("ipc library provided incompatible controller object");
        controller->SetFailed("ipc library provided incompatible controller object");
        done->Run();
        return;
    }

    int sessionId = generateSessionId();
    bool sessionCreated =
        m_mediaPipelineService.createSession(sessionId,
                                             std::make_shared<MediaPipelineClient>(sessionId, ipcController->getClient()),
                                             request->max_width(), request->max_height());
    if (sessionCreated)
    {
        // Assume that IPC library works well and client is present
        m_clientSessions[ipcController->getClient()].insert(sessionId);
        m_sessionSources.emplace(sessionId, std::map<int32_t, MediaSourceType>{});
        response->set_session_id(sessionId);
    }
    else
    {
        RIALTO_SERVER_LOG_ERROR("Create session failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::destroySession(::google::protobuf::RpcController *controller,
                                                const ::firebolt::rialto::DestroySessionRequest *request,
                                                ::firebolt::rialto::DestroySessionResponse *response,
                                                ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    auto ipcController = dynamic_cast<firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        RIALTO_SERVER_LOG_ERROR("ipc library provided incompatible controller object");
        controller->SetFailed("ipc library provided incompatible controller object");
        done->Run();
        return;
    }

    if (!m_mediaPipelineService.destroySession(request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Destroy session failed");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }
    auto sessionIter = m_clientSessions.find(ipcController->getClient());
    if (sessionIter != m_clientSessions.end())
    {
        sessionIter->second.erase(request->session_id());
    }
    m_sessionSources.erase(request->session_id());
    m_sessionImmediateOutput.erase(request->session_id());
    done->Run();
}

void MediaPipelineModuleService::load(::google::protobuf::RpcController *controller,
                                      const ::firebolt::rialto::LoadRequest *request,
                                      ::firebolt::rialto::LoadResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.load(request->session_id(), convertMediaType(request->type()), request->mime_type(),
                                     request->url(), request->is_live()))
    {
        RIALTO_SERVER_LOG_ERROR("Load failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setVideoWindow(::google::protobuf::RpcController *controller,
                                                const ::firebolt::rialto::SetVideoWindowRequest *request,
                                                ::firebolt::rialto::SetVideoWindowResponse *response,
                                                ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setVideoWindow(request->session_id(), request->x(), request->y(), request->width(),
                                               request->height()))
    {
        RIALTO_SERVER_LOG_ERROR("Set Video Window failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::attachSource(::google::protobuf::RpcController *controller,
                                              const ::firebolt::rialto::AttachSourceRequest *request,
                                              ::firebolt::rialto::AttachSourceResponse *response,
                                              ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("mime_type: %s", request->mime_type().c_str());

    std::shared_ptr<CodecData> codecData{};
    if (request->has_codec_data())
    {
        const auto &kCodecDataProto = request->codec_data();
        codecData = std::make_shared<CodecData>();
        codecData->data = std::vector<std::uint8_t>(kCodecDataProto.data().begin(), kCodecDataProto.data().end());
        codecData->type = convertCodecDataType(kCodecDataProto.type());
    }
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource;
    firebolt::rialto::SourceConfigType configType = convertConfigType(request->config_type());
    bool hasDrm = request->has_drm();

    if (configType == firebolt::rialto::SourceConfigType::AUDIO)
    {
        const auto &kConfig = request->audio_config();
        uint32_t numberofchannels = kConfig.number_of_channels();
        uint32_t sampleRate = kConfig.sample_rate();

        std::vector<uint8_t> codecSpecificConfig;
        if (kConfig.has_codec_specific_config())
        {
            auto codecSpecificConfigStr = kConfig.codec_specific_config();
            codecSpecificConfig.assign(codecSpecificConfigStr.begin(), codecSpecificConfigStr.end());
        }
        std::optional<firebolt::rialto::Format> format{std::nullopt};
        if (kConfig.has_format())
        {
            format = convertFormat(kConfig.format());
        }
        std::optional<firebolt::rialto::Layout> layout{std::nullopt};
        if (kConfig.has_layout())
        {
            layout = convertLayout(kConfig.layout());
        }
        std::optional<uint64_t> channelMask{std::nullopt};
        if (kConfig.has_channel_mask())
        {
            channelMask = kConfig.channel_mask();
        }
        std::vector<std::vector<uint8_t>> streamHeaders;
        for (int i = 0; i < kConfig.stream_header_size(); ++i)
        {
            auto streamHeaderStr = kConfig.stream_header(i);
            streamHeaders.push_back(std::vector<uint8_t>{streamHeaderStr.begin(), streamHeaderStr.end()});
        }
        std::optional<bool> framed;
        if (kConfig.has_framed())
        {
            framed = kConfig.framed();
        }
        AudioConfig audioConfig{numberofchannels, sampleRate,  std::move(codecSpecificConfig), format,
                                layout,           channelMask, std::move(streamHeaders),       framed};

        mediaSource =
            std::make_unique<IMediaPipeline::MediaSourceAudio>(request->mime_type(), hasDrm, audioConfig,
                                                               convertSegmentAlignment(request->segment_alignment()),
                                                               convertStreamFormat(request->stream_format()), codecData);
    }
    else if (configType == firebolt::rialto::SourceConfigType::VIDEO)
    {
        mediaSource =
            std::make_unique<IMediaPipeline::MediaSourceVideo>(request->mime_type().c_str(), hasDrm, request->width(),
                                                               request->height(),
                                                               convertSegmentAlignment(request->segment_alignment()),
                                                               convertStreamFormat(request->stream_format()), codecData);
    }
    else if (configType == firebolt::rialto::SourceConfigType::VIDEO_DOLBY_VISION)
    {
        mediaSource =
            std::make_unique<IMediaPipeline::MediaSourceVideoDolbyVision>(request->mime_type().c_str(),
                                                                          request->dolby_vision_profile(), hasDrm,
                                                                          request->width(), request->height(),
                                                                          convertSegmentAlignment(
                                                                              request->segment_alignment()),
                                                                          convertStreamFormat(request->stream_format()),
                                                                          codecData);
    }
    else if (configType == firebolt::rialto::SourceConfigType::SUBTITLE)
    {
        mediaSource = std::make_unique<IMediaPipeline::MediaSourceSubtitle>(request->mime_type().c_str(),
                                                                            request->text_track_identifier());
    }
    else
    {
        RIALTO_SERVER_LOG_ERROR("Unknown source type");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    bool sourceAttached{false};
    if (!request->has_switch_source() || !request->switch_source())
    {
        RIALTO_SERVER_LOG_DEBUG("Attaching source");
        sourceAttached = m_mediaPipelineService.attachSource(request->session_id(), mediaSource);
        if (!sourceAttached)
        {
            RIALTO_SERVER_LOG_ERROR("Attach source failed");
            controller->SetFailed("Operation failed");
        }
    }
    else
    {
        RIALTO_SERVER_LOG_DEBUG("Switching source");
        const auto sessionSourcesIter = m_sessionSources.find(request->session_id());
        if (sessionSourcesIter != m_sessionSources.end())
        {
            const auto existingSourceIter =
                std::find_if(sessionSourcesIter->second.begin(), sessionSourcesIter->second.end(),
                             [&mediaSource](const auto &source) { return source.second == mediaSource->getType(); });
            if (existingSourceIter != sessionSourcesIter->second.end())
            {
                mediaSource->setId(existingSourceIter->first);
            }
            else
            {
                RIALTO_SERVER_LOG_WARN("Switching source with no tracked source id");
            }
        }
        sourceAttached = m_mediaPipelineService.switchSource(request->session_id(), mediaSource);
        if (!sourceAttached)
        {
            RIALTO_SERVER_LOG_ERROR("Switch source failed");
            controller->SetFailed("Operation failed");
        }
    }
    if (sourceAttached)
    {
        if (!request->has_switch_source() || !request->switch_source())
        {
            auto &sessionSources = m_sessionSources[request->session_id()];
            sessionSources[mediaSource->getId()] = mediaSource->getType();
        }

        if (mediaSource->getType() == MediaSourceType::AUDIO)
        {
            const auto immediateOutputIter = m_sessionImmediateOutput.find(request->session_id());
            if (immediateOutputIter != m_sessionImmediateOutput.end())
            {
                RIALTO_SERVER_LOG_INFO("Applying saved immediate-output to AUDIO source in session %d",
                                       request->session_id());
                if (!m_mediaPipelineService.setImmediateOutput(request->session_id(), mediaSource->getId(),
                                                               immediateOutputIter->second))
                {
                    RIALTO_SERVER_LOG_ERROR("Failed to apply saved immediate-output to AUDIO source");
                    controller->SetFailed("Operation failed");
                }
            }
        }
    }
    response->set_source_id(mediaSource->getId());
    done->Run();
}

void MediaPipelineModuleService::removeSource(::google::protobuf::RpcController *controller,
                                              const ::firebolt::rialto::RemoveSourceRequest *request,
                                              ::firebolt::rialto::RemoveSourceResponse *response,
                                              ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.removeSource(request->session_id(), request->source_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Remove source failed");
        controller->SetFailed("Operation failed");
    }
    else
    {
        const auto sessionSourcesIter = m_sessionSources.find(request->session_id());
        if (sessionSourcesIter != m_sessionSources.end())
        {
            sessionSourcesIter->second.erase(request->source_id());
        }
    }
    done->Run();
}

void MediaPipelineModuleService::allSourcesAttached(::google::protobuf::RpcController *controller,
                                                    const ::firebolt::rialto::AllSourcesAttachedRequest *request,
                                                    ::firebolt::rialto::AllSourcesAttachedResponse *response,
                                                    ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.allSourcesAttached(request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("All sources attached failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::play(::google::protobuf::RpcController *controller,
                                      const ::firebolt::rialto::PlayRequest *request,
                                      ::firebolt::rialto::PlayResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    bool async{false};
    if (!m_mediaPipelineService.play(request->session_id(), async))
    {
        RIALTO_SERVER_LOG_ERROR("Play failed");
        controller->SetFailed("Operation failed");
    }
    response->set_async(async);
    done->Run();
}

void MediaPipelineModuleService::pause(::google::protobuf::RpcController *controller,
                                       const ::firebolt::rialto::PauseRequest *request,
                                       ::firebolt::rialto::PauseResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.pause(request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("pause failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::stop(::google::protobuf::RpcController *controller,
                                      const ::firebolt::rialto::StopRequest *request,
                                      ::firebolt::rialto::StopResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.stop(request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Stop failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setPosition(::google::protobuf::RpcController *controller,
                                             const ::firebolt::rialto::SetPositionRequest *request,
                                             ::firebolt::rialto::SetPositionResponse *response,
                                             ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setPosition(request->session_id(), request->position()))
    {
        RIALTO_SERVER_LOG_ERROR("Set Position failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::haveData(::google::protobuf::RpcController *controller,
                                          const ::firebolt::rialto::HaveDataRequest *request,
                                          ::firebolt::rialto::HaveDataResponse *response,
                                          ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    firebolt::rialto::MediaSourceStatus status{convertMediaSourceStatus(request->status())};
    if (!m_mediaPipelineService.haveData(request->session_id(), status, request->num_frames(), request->request_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Have data failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setPlaybackRate(::google::protobuf::RpcController *controller,
                                                 const ::firebolt::rialto::SetPlaybackRateRequest *request,
                                                 ::firebolt::rialto::SetPlaybackRateResponse *response,
                                                 ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setPlaybackRate(request->session_id(), request->rate()))
    {
        RIALTO_SERVER_LOG_ERROR("Set playback rate failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::getPosition(::google::protobuf::RpcController *controller,
                                             const ::firebolt::rialto::GetPositionRequest *request,
                                             ::firebolt::rialto::GetPositionResponse *response,
                                             ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    int64_t position{};
    if (!m_mediaPipelineService.getPosition(request->session_id(), position))
    {
        RIALTO_SERVER_LOG_ERROR("Get position failed");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_position(position);
    }
    done->Run();
}

void MediaPipelineModuleService::getDuration(::google::protobuf::RpcController *controller,
                                             const ::firebolt::rialto::GetDurationRequest *request,
                                             ::firebolt::rialto::GetDurationResponse *response,
                                             ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    int64_t duration{};
    if (!m_mediaPipelineService.getDuration(request->session_id(), duration))
    {
        RIALTO_SERVER_LOG_ERROR("Get duration failed");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_duration(duration);
    }
    done->Run();
}

bool MediaPipelineModuleService::isSessionOwnedByClient(const std::shared_ptr<::firebolt::rialto::ipc::IClient> &client,
                                                        int sessionId) const
{
    const auto kClientSessionsIter = m_clientSessions.find(client);
    return kClientSessionsIter != m_clientSessions.end() &&
           kClientSessionsIter->second.find(sessionId) != kClientSessionsIter->second.end();
}

void MediaPipelineModuleService::setCaptureClientLookup(const CaptureClientLookup &lookup)
{
    m_captureClientLookup = lookup;
}

void MediaPipelineModuleService::attachVideoFrameCapture(::google::protobuf::RpcController *controller,
                                                         const ::firebolt::rialto::AttachVideoFrameCaptureRequest *request,
                                                         ::firebolt::rialto::AttachVideoFrameCaptureResponse *response,
                                                         ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    (void)response;
    auto ipcController = dynamic_cast<firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        RIALTO_SERVER_LOG_ERROR("ipc library provided incompatible controller object");
        controller->SetFailed("ipc library provided incompatible controller object");
        done->Run();
        return;
    }

    const auto kClient = ipcController->getClient();
    if (!isSessionOwnedByClient(kClient, request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Attach video frame capture requested for session %d not owned by client",
                                request->session_id());
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    // the capture must have been created on this connection
    const std::optional<std::uint64_t> kCaptureClientId = m_captureClientLookup ? m_captureClientLookup(kClient)
                                                                                : std::nullopt;
    if (!kCaptureClientId ||
        !m_mediaPipelineService.attachVideoFrameCapture(request->session_id(), *kCaptureClientId, request->capture_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Attach video frame capture %u to session %d failed", request->capture_id(),
                                request->session_id());
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::detachVideoFrameCapture(::google::protobuf::RpcController *controller,
                                                         const ::firebolt::rialto::DetachVideoFrameCaptureRequest *request,
                                                         ::firebolt::rialto::DetachVideoFrameCaptureResponse *response,
                                                         ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    (void)response;
    auto ipcController = dynamic_cast<firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        RIALTO_SERVER_LOG_ERROR("ipc library provided incompatible controller object");
        controller->SetFailed("ipc library provided incompatible controller object");
        done->Run();
        return;
    }

    if (!isSessionOwnedByClient(ipcController->getClient(), request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Detach video frame capture requested for session %d not owned by client",
                                request->session_id());
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    if (!m_mediaPipelineService.detachVideoFrameCapture(request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Detach video frame capture from session %d failed", request->session_id());
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setImmediateOutput(::google::protobuf::RpcController *controller,
                                                    const ::firebolt::rialto::SetImmediateOutputRequest *request,
                                                    ::firebolt::rialto::SetImmediateOutputResponse *response,
                                                    ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    auto ipcController = dynamic_cast<firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        RIALTO_SERVER_LOG_ERROR("ipc library provided incompatible controller object");
        controller->SetFailed("ipc library provided incompatible controller object");
        done->Run();
        return;
    }

    const auto clientSessionsIter = m_clientSessions.find(ipcController->getClient());
    if (clientSessionsIter == m_clientSessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Set immediate output requested by unknown client");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    const auto sourceSessionIter = m_sessionSources.find(request->session_id());
    const auto ownedSessionIter = clientSessionsIter->second.find(request->session_id());
    if (ownedSessionIter == clientSessionsIter->second.end())
    {
        RIALTO_SERVER_LOG_ERROR("Set immediate output requested for session not owned by client");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    bool success = m_mediaPipelineService.setImmediateOutput(request->session_id(), request->source_id(),
                                                             request->immediate_output());
    if (success && sourceSessionIter != m_sessionSources.end())
    {
        const auto sourceIter = sourceSessionIter->second.find(request->source_id());
        if (sourceIter != sourceSessionIter->second.end() && sourceIter->second == MediaSourceType::VIDEO)
        {
            std::vector<int32_t> sameSessionAudioSourceIds;
            std::map<int, std::vector<int32_t>> peerSessionAudioSourceIds;
            std::vector<int> emptyPeerSessions;
            for (const int sessionId : clientSessionsIter->second)
            {
                const auto sessionSourcesIter = m_sessionSources.find(sessionId);
                if (sessionSourcesIter == m_sessionSources.end())
                {
                    continue;
                }
                bool hasAudioOrVideoSource{false};
                for (const auto &[sourceId, sourceType] : sessionSourcesIter->second)
                {
                    if (sourceType == MediaSourceType::AUDIO)
                    {
                        hasAudioOrVideoSource = true;
                        auto &audioSourceIds = sessionId == request->session_id() ? sameSessionAudioSourceIds
                                                                                  : peerSessionAudioSourceIds[sessionId];
                        audioSourceIds.push_back(sourceId);
                    }
                    else if (sourceType == MediaSourceType::VIDEO)
                    {
                        hasAudioOrVideoSource = true;
                    }
                }
                if (sessionId != request->session_id() && !hasAudioOrVideoSource)
                {
                    emptyPeerSessions.push_back(sessionId);
                }
            }

            m_sessionImmediateOutput[request->session_id()] = request->immediate_output();
            int audioSessionId{request->session_id()};
            std::vector<int32_t> *audioSourceIds{&sameSessionAudioSourceIds};
            bool pendingAudioSource{false};
            if (sameSessionAudioSourceIds.empty())
            {
                if (peerSessionAudioSourceIds.size() == 1)
                {
                    audioSessionId = peerSessionAudioSourceIds.begin()->first;
                    audioSourceIds = &peerSessionAudioSourceIds.begin()->second;
                }
                else if (peerSessionAudioSourceIds.size() > 1)
                {
                    RIALTO_SERVER_LOG_WARN(
                        "Cannot pair immediate-output with AUDIO: multiple AUDIO sessions belong to client");
                }
                else if (emptyPeerSessions.size() == 1)
                {
                    audioSessionId = emptyPeerSessions.front();
                    pendingAudioSource = true;
                    m_sessionImmediateOutput[audioSessionId] = request->immediate_output();
                    RIALTO_SERVER_LOG_INFO("Saved immediate-output for pending AUDIO source in session %d",
                                           audioSessionId);
                }
                else if (emptyPeerSessions.size() > 1)
                {
                    RIALTO_SERVER_LOG_WARN(
                        "Cannot pair immediate-output with pending AUDIO: multiple empty sessions belong to client");
                }
            }

            if (!pendingAudioSource && !audioSourceIds->empty())
            {
                m_sessionImmediateOutput[audioSessionId] = request->immediate_output();
                for (const int32_t audioSourceId : *audioSourceIds)
                {
                    RIALTO_SERVER_LOG_INFO("Applying immediate-output to AUDIO source %d in session %d", audioSourceId,
                                           audioSessionId);
                    if (!m_mediaPipelineService.setImmediateOutput(audioSessionId, audioSourceId,
                                                                   request->immediate_output()))
                    {
                        success = false;
                    }
                }
            }
        }
    }
    if (!success)
    {
        RIALTO_SERVER_LOG_ERROR("Set Immediate Output failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setReportDecodeErrors(::google::protobuf::RpcController *controller,
                                                       const ::firebolt::rialto::SetReportDecodeErrorsRequest *request,
                                                       ::firebolt::rialto::SetReportDecodeErrorsResponse *response,
                                                       ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setReportDecodeErrors(request->session_id(), request->source_id(),
                                                      request->report_decode_errors()))
    {
        RIALTO_SERVER_LOG_ERROR("Set Report Decode Error failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setMetricSubscription(::google::protobuf::RpcController *controller,
                                                       const ::firebolt::rialto::SetMediaMetricsRequest *request,
                                                       ::firebolt::rialto::SetMediaMetricsResponse *response,
                                                       ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto ipcController = dynamic_cast<firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        RIALTO_SERVER_LOG_ERROR("ipc library provided incompatible controller object");
        controller->SetFailed("ipc library provided incompatible controller object");
        done->Run();
        return;
    }

    const auto clientSessionsIter = m_clientSessions.find(ipcController->getClient());
    if (clientSessionsIter == m_clientSessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Set metric subscription requested by unknown client");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    const auto ownedSessionIter = clientSessionsIter->second.find(request->session_id());
    if (ownedSessionIter == clientSessionsIter->second.end())
    {
        RIALTO_SERVER_LOG_ERROR("Set metric subscription requested for session not owned by client");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    std::vector<MetricType> types;
    types.reserve(request->types_size());
    for (const auto &type : request->types())
    {
        types.push_back(static_cast<MetricType>(static_cast<uint32_t>(type)));
    }

    const bool result = m_mediaPipelineService.setMetricSubscription(request->session_id(), types);
    response->set_result(result);
    if (!result)
    {
        RIALTO_SERVER_LOG_ERROR("Set Metric Subscription failed");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::getQueuedFrames(::google::protobuf::RpcController *controller,
                                                 const ::firebolt::rialto::GetQueuedFramesRequest *request,
                                                 ::firebolt::rialto::GetQueuedFramesResponse *response,
                                                 ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    uint32_t queuedFramesNumber;
    if (!m_mediaPipelineService.getQueuedFrames(request->session_id(), request->source_id(), queuedFramesNumber))
    {
        RIALTO_SERVER_LOG_ERROR("Get queued frames failed");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_queued_frames(queuedFramesNumber);
    }
    done->Run();
}

void MediaPipelineModuleService::getImmediateOutput(::google::protobuf::RpcController *controller,
                                                    const ::firebolt::rialto::GetImmediateOutputRequest *request,
                                                    ::firebolt::rialto::GetImmediateOutputResponse *response,
                                                    ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    bool immediateOutputState;
    if (!m_mediaPipelineService.getImmediateOutput(request->session_id(), request->source_id(), immediateOutputState))
    {
        RIALTO_SERVER_LOG_ERROR("Get Immediate Output failed");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_immediate_output(immediateOutputState);
    }
    done->Run();
}

void MediaPipelineModuleService::getStats(::google::protobuf::RpcController *controller,
                                          const ::firebolt::rialto::GetStatsRequest *request,
                                          ::firebolt::rialto::GetStatsResponse *response,
                                          ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    uint64_t renderedFrames;
    uint64_t droppedFrames;
    if (!m_mediaPipelineService.getStats(request->session_id(), request->source_id(), renderedFrames, droppedFrames))
    {
        RIALTO_SERVER_LOG_ERROR("Get stats failed");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_rendered_frames(renderedFrames);
        response->set_dropped_frames(droppedFrames);
    }
    done->Run();
}

void MediaPipelineModuleService::getFrameCounters(::google::protobuf::RpcController *controller,
                                                  const ::firebolt::rialto::GetFrameCountersRequest *request,
                                                  ::firebolt::rialto::GetFrameCountersResponse *response,
                                                  ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("GetFrameCounters request sessionId: %d, sourceId: %d", request->session_id(),
                            request->source_id());

    auto ipcController = dynamic_cast<firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        RIALTO_SERVER_LOG_ERROR("ipc library provided incompatible controller object");
        controller->SetFailed("ipc library provided incompatible controller object");
        done->Run();
        return;
    }

    const auto clientSessionsIter = m_clientSessions.find(ipcController->getClient());
    if (clientSessionsIter == m_clientSessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("GetFrameCounters requested by unknown client");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    const auto ownedSessionIter = clientSessionsIter->second.find(request->session_id());
    if (ownedSessionIter == clientSessionsIter->second.end())
    {
        RIALTO_SERVER_LOG_ERROR("GetFrameCounters requested for session not owned by client");
        controller->SetFailed("Operation failed");
        done->Run();
        return;
    }

    uint64_t renderedFrames;
    uint64_t droppedFrames;
    uint64_t corruptedFrames;
    uint64_t timestamp;
    if (!m_mediaPipelineService.getFrameCounters(request->session_id(), request->source_id(), renderedFrames,
                                                 droppedFrames, corruptedFrames, timestamp))
    {
        RIALTO_SERVER_LOG_ERROR("GetFrameCounters failed for sessionId: %d, sourceId: %d", request->session_id(),
                                request->source_id());
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_rendered_frames(renderedFrames);
        response->set_dropped_frames(droppedFrames);
        response->set_corrupted_frames(corruptedFrames);
        response->set_timestamp(timestamp);
        RIALTO_SERVER_LOG_DEBUG("GetFrameCounters response sessionId: %d, sourceId: %d, rendered: %llu, dropped: %llu, "
                                "corrupted: %llu, timestamp: %llu",
                                request->session_id(), request->source_id(),
                                static_cast<unsigned long long>(renderedFrames),  // NOLINT(runtime/int)
                                static_cast<unsigned long long>(droppedFrames),   // NOLINT(runtime/int)
                                static_cast<unsigned long long>(corruptedFrames), // NOLINT(runtime/int)
                                static_cast<unsigned long long>(timestamp));      // NOLINT(runtime/int)
    }
    done->Run();
}

void MediaPipelineModuleService::renderFrame(::google::protobuf::RpcController *controller,
                                             const ::firebolt::rialto::RenderFrameRequest *request,
                                             ::firebolt::rialto::RenderFrameResponse *response,
                                             ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.renderFrame(request->session_id()))
    {
        RIALTO_SERVER_LOG_ERROR("Render frame");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::setVolume(::google::protobuf::RpcController *controller,
                                           const ::firebolt::rialto::SetVolumeRequest *request,
                                           ::firebolt::rialto::SetVolumeResponse *response,
                                           ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.setVolume(request->session_id(), request->volume(), request->volume_duration(),
                                          convertEaseType(request->ease_type())))
    {
        RIALTO_SERVER_LOG_ERROR("Set volume failed.");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::getVolume(::google::protobuf::RpcController *controller,
                                           const ::firebolt::rialto::GetVolumeRequest *request,
                                           ::firebolt::rialto::GetVolumeResponse *response,
                                           ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    double volume{};

    if (!m_mediaPipelineService.getVolume(request->session_id(), volume))
    {
        RIALTO_SERVER_LOG_ERROR("Get volume failed.");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_volume(volume);
    }

    done->Run();
}

void MediaPipelineModuleService::setMute(::google::protobuf::RpcController *controller,
                                         const ::firebolt::rialto::SetMuteRequest *request,
                                         ::firebolt::rialto::SetMuteResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.setMute(request->session_id(), request->source_id(), request->mute()))
    {
        RIALTO_SERVER_LOG_ERROR("Set mute failed.");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::getMute(::google::protobuf::RpcController *controller,
                                         const ::firebolt::rialto::GetMuteRequest *request,
                                         ::firebolt::rialto::GetMuteResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    bool mute{};

    if (!m_mediaPipelineService.getMute(request->session_id(), request->source_id(), mute))
    {
        RIALTO_SERVER_LOG_ERROR("Get mute failed.");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_mute(mute);
    }

    done->Run();
}

void MediaPipelineModuleService::setTextTrackIdentifier(::google::protobuf::RpcController *controller,
                                                        const ::firebolt::rialto::SetTextTrackIdentifierRequest *request,
                                                        ::firebolt::rialto::SetTextTrackIdentifierResponse *response,
                                                        ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.setTextTrackIdentifier(request->session_id(), request->text_track_identifier()))
    {
        RIALTO_SERVER_LOG_ERROR("Set text track identifier failed.");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::getTextTrackIdentifier(::google::protobuf::RpcController *controller,
                                                        const ::firebolt::rialto::GetTextTrackIdentifierRequest *request,
                                                        ::firebolt::rialto::GetTextTrackIdentifierResponse *response,
                                                        ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    std::string textTrackIdentifier{};

    if (!m_mediaPipelineService.getTextTrackIdentifier(request->session_id(), textTrackIdentifier))
    {
        RIALTO_SERVER_LOG_ERROR("Get TextTrackIdentifier failed.");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_text_track_identifier(textTrackIdentifier);
    }

    done->Run();
}

void MediaPipelineModuleService::setLowLatency(::google::protobuf::RpcController *controller,
                                               const ::firebolt::rialto::SetLowLatencyRequest *request,
                                               ::firebolt::rialto::SetLowLatencyResponse *response,
                                               ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.setLowLatency(request->session_id(), request->low_latency()))
    {
        RIALTO_SERVER_LOG_ERROR("Set low latency failed.");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::setSync(::google::protobuf::RpcController *controller,
                                         const ::firebolt::rialto::SetSyncRequest *request,
                                         ::firebolt::rialto::SetSyncResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.setSync(request->session_id(), request->sync()))
    {
        RIALTO_SERVER_LOG_ERROR("Set sync failed.");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::getSync(::google::protobuf::RpcController *controller,
                                         const ::firebolt::rialto::GetSyncRequest *request,
                                         ::firebolt::rialto::GetSyncResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    bool sync{};

    if (!m_mediaPipelineService.getSync(request->session_id(), sync))
    {
        RIALTO_SERVER_LOG_ERROR("Get sync failed.");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_sync(sync);
    }

    done->Run();
}

void MediaPipelineModuleService::setSyncOff(::google::protobuf::RpcController *controller,
                                            const ::firebolt::rialto::SetSyncOffRequest *request,
                                            ::firebolt::rialto::SetSyncOffResponse *response,
                                            ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.setSyncOff(request->session_id(), request->sync_off()))
    {
        RIALTO_SERVER_LOG_ERROR("Set sync off failed.");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::setStreamSyncMode(::google::protobuf::RpcController *controller,
                                                   const ::firebolt::rialto::SetStreamSyncModeRequest *request,
                                                   ::firebolt::rialto::SetStreamSyncModeResponse *response,
                                                   ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    if (!m_mediaPipelineService.setStreamSyncMode(request->session_id(), request->source_id(),
                                                  request->stream_sync_mode()))
    {
        RIALTO_SERVER_LOG_ERROR("Set stream sync mode failed.");
        controller->SetFailed("Operation failed");
    }

    done->Run();
}

void MediaPipelineModuleService::getStreamSyncMode(::google::protobuf::RpcController *controller,
                                                   const ::firebolt::rialto::GetStreamSyncModeRequest *request,
                                                   ::firebolt::rialto::GetStreamSyncModeResponse *response,
                                                   ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    int32_t streamSyncMode{};

    if (!m_mediaPipelineService.getStreamSyncMode(request->session_id(), streamSyncMode))
    {
        RIALTO_SERVER_LOG_ERROR("Get stream sync mode failed.");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_stream_sync_mode(streamSyncMode);
    }

    done->Run();
}

void MediaPipelineModuleService::flush(::google::protobuf::RpcController *controller,
                                       const ::firebolt::rialto::FlushRequest *request,
                                       ::firebolt::rialto::FlushResponse *response, ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool isAsync{false};
    if (!m_mediaPipelineService.flush(request->session_id(), request->source_id(), request->reset_time(), isAsync))
    {
        RIALTO_SERVER_LOG_ERROR("Flush failed.");
        controller->SetFailed("Operation failed");
    }
    response->set_async(isAsync);

    done->Run();
}

void MediaPipelineModuleService::setSourcePosition(::google::protobuf::RpcController *controller,
                                                   const ::firebolt::rialto::SetSourcePositionRequest *request,
                                                   ::firebolt::rialto::SetSourcePositionResponse *response,
                                                   ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setSourcePosition(request->session_id(), request->source_id(), request->position(),
                                                  request->reset_time(), request->applied_rate(),
                                                  request->stop_position()))
    {
        RIALTO_SERVER_LOG_ERROR("Set Source Position failed.");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setSubtitleOffset(::google::protobuf::RpcController *controller,
                                                   const ::firebolt::rialto::SetSubtitleOffsetRequest *request,
                                                   ::firebolt::rialto::SetSubtitleOffsetResponse *response,
                                                   ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setSubtitleOffset(request->session_id(), request->source_id(), request->position()))
    {
        RIALTO_SERVER_LOG_ERROR("Set Subtitle Offset failed.");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::processAudioGap(::google::protobuf::RpcController *controller,
                                                 const ::firebolt::rialto::ProcessAudioGapRequest *request,
                                                 ::firebolt::rialto::ProcessAudioGapResponse *response,
                                                 ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.processAudioGap(request->session_id(), request->position(), request->duration(),
                                                request->discontinuity_gap(), request->audio_aac()))
    {
        RIALTO_SERVER_LOG_ERROR("Process audio gap failed.");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::setBufferingLimit(::google::protobuf::RpcController *controller,
                                                   const ::firebolt::rialto::SetBufferingLimitRequest *request,
                                                   ::firebolt::rialto::SetBufferingLimitResponse *response,
                                                   ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setBufferingLimit(request->session_id(), request->limit_buffering_ms()))
    {
        RIALTO_SERVER_LOG_ERROR("Set buffering limit failed.");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::getBufferingLimit(::google::protobuf::RpcController *controller,
                                                   const ::firebolt::rialto::GetBufferingLimitRequest *request,
                                                   ::firebolt::rialto::GetBufferingLimitResponse *response,
                                                   ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    uint32_t bufferingLimit{};

    if (!m_mediaPipelineService.getBufferingLimit(request->session_id(), bufferingLimit))
    {
        RIALTO_SERVER_LOG_ERROR("Get buffering limit failed.");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_limit_buffering_ms(bufferingLimit);
    }

    done->Run();
}

void MediaPipelineModuleService::setUseBuffering(::google::protobuf::RpcController *controller,
                                                 const ::firebolt::rialto::SetUseBufferingRequest *request,
                                                 ::firebolt::rialto::SetUseBufferingResponse *response,
                                                 ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mediaPipelineService.setUseBuffering(request->session_id(), request->use_buffering()))
    {
        RIALTO_SERVER_LOG_ERROR("Set use buffering failed.");
        controller->SetFailed("Operation failed");
    }
    done->Run();
}

void MediaPipelineModuleService::getUseBuffering(::google::protobuf::RpcController *controller,
                                                 const ::firebolt::rialto::GetUseBufferingRequest *request,
                                                 ::firebolt::rialto::GetUseBufferingResponse *response,
                                                 ::google::protobuf::Closure *done)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    bool useBuffering{};

    if (!m_mediaPipelineService.getUseBuffering(request->session_id(), useBuffering))
    {
        RIALTO_SERVER_LOG_ERROR("Get use buffering failed.");
        controller->SetFailed("Operation failed");
    }
    else
    {
        response->set_use_buffering(useBuffering);
    }

    done->Run();
}
} // namespace firebolt::rialto::server::ipc
