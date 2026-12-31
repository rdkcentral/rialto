/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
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

#include "VideoFrameCaptureModuleService.h"
#include <IIpcController.h>

namespace firebolt::rialto::server::ipc
{
namespace
{
VideoFrameCaptureWireStatus convertStatus(VideoFrameCaptureStatus status)
{
    switch (status)
    {
    case VideoFrameCaptureStatus::OK:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_OK;
    case VideoFrameCaptureStatus::NO_NEW_FRAME:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_NO_NEW_FRAME;
    case VideoFrameCaptureStatus::NO_FRAME:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_NO_FRAME;
    case VideoFrameCaptureStatus::UNSUPPORTED:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_UNSUPPORTED;
    case VideoFrameCaptureStatus::INVALID_ARGUMENT:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_INVALID_ARGUMENT;
    case VideoFrameCaptureStatus::NO_RESOURCES:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_NO_RESOURCES;
    case VideoFrameCaptureStatus::FATAL_ERROR:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_FATAL_ERROR;
    case VideoFrameCaptureStatus::SESSION_NOT_READY:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_SESSION_NOT_READY;
    default:
        return VIDEO_FRAME_CAPTURE_WIRE_STATUS_FATAL_ERROR;
    }
}
} // namespace

VideoFrameCaptureModuleService::VideoFrameCaptureModuleService(service::IMediaPipelineService &mediaPipelineService,
                                                               const IMediaPipelineModuleService &ownershipService)
    : m_mediaPipelineService{mediaPipelineService}, m_ownershipService{ownershipService}
{
}

void VideoFrameCaptureModuleService::clientConnected(const std::shared_ptr<::firebolt::rialto::ipc::IClient> &) {}

void VideoFrameCaptureModuleService::clientDisconnected(const std::shared_ptr<::firebolt::rialto::ipc::IClient> &) {}

bool VideoFrameCaptureModuleService::validateRequest(::google::protobuf::RpcController *controller, int sessionId,
                                                     bool hasSessionId, bool hasRequiredFields) const
{
    auto ipcController = dynamic_cast<::firebolt::rialto::ipc::IController *>(controller);
    if (!ipcController)
    {
        controller->SetFailed("ipc library provided incompatible controller object");
        return false;
    }
    if (!hasSessionId || !hasRequiredFields)
    {
        controller->SetFailed("Missing required capture field");
        return false;
    }
    if (!m_ownershipService.isClientSession(ipcController->getClient(), sessionId))
    {
        controller->SetFailed("Operation failed");
        return false;
    }
    return true;
}

void VideoFrameCaptureModuleService::getCapabilities(
    ::google::protobuf::RpcController *controller,
    const ::firebolt::rialto::GetVideoFrameCaptureCapabilitiesRequest *request,
    ::firebolt::rialto::GetVideoFrameCaptureCapabilitiesResponse *response, ::google::protobuf::Closure *done)
{
    if (!validateRequest(controller, request->session_id(), request->has_session_id(), request->has_source_id()))
    {
        done->Run();
        return;
    }
    VideoFrameCaptureCaps capabilities{};
    response->set_status(
        convertStatus(m_mediaPipelineService.getVideoFrameCaptureCapabilities(request->session_id(),
                                                                              request->source_id(), capabilities)));
    response->set_drm_format(capabilities.drmFormat);
    response->set_drm_modifier(capabilities.drmModifier);
    response->set_maximum_content_width(capabilities.maximumContentSize.width);
    response->set_maximum_content_height(capabilities.maximumContentSize.height);
    response->set_minimum_slots(capabilities.minimumSlots);
    response->set_maximum_slots(capabilities.maximumSlots);
    response->set_admitted_slots(capabilities.admittedSlots);
    done->Run();
}

void VideoFrameCaptureModuleService::acquireCurrentFrame(::google::protobuf::RpcController *controller,
                                                         const ::firebolt::rialto::AcquireCurrentVideoFrameRequest *request,
                                                         ::firebolt::rialto::AcquireCurrentVideoFrameResponse *response,
                                                         ::google::protobuf::Closure *done)
{
    if (!validateRequest(controller, request->session_id(), request->has_session_id(), request->has_source_id()))
    {
        done->Run();
        return;
    }
    std::shared_ptr<IVideoFrame> frame;
    const auto status = m_mediaPipelineService.acquireCurrentFrame(request->session_id(), request->source_id(), frame);
    response->set_status(convertStatus(status));
    if (status == VideoFrameCaptureStatus::OK && frame)
    {
        response->set_slot_index(frame->getSlotIndex());
        response->set_presentation_time_ns(frame->getPresentationTimeNs());
        auto *visible = response->mutable_visible_region();
        const auto region = frame->getVisibleRegion();
        visible->set_x(region.x);
        visible->set_y(region.y);
        visible->set_width(region.size.width);
        visible->set_height(region.size.height);
        response->set_dma_buf_objects_flushed(frame->areDmaBufObjectsFlushed());
        auto *metadata = response->mutable_frame_metadata();
        metadata->set_drm_format(frame->getDrmFormat());
        metadata->set_drm_modifier(frame->getDrmModifier());
        metadata->set_backing_width(frame->getBackingSize().width);
        metadata->set_backing_height(frame->getBackingSize().height);
    }
    done->Run();
}

void VideoFrameCaptureModuleService::releaseFrame(::google::protobuf::RpcController *controller,
                                                  const ::firebolt::rialto::ReleaseVideoFrameRequest *request,
                                                  ::firebolt::rialto::ReleaseVideoFrameResponse *response,
                                                  ::google::protobuf::Closure *done)
{
    if (!validateRequest(controller, request->session_id(), request->has_session_id(),
                         request->has_source_id() && request->has_pool_id() && request->has_slot_index() &&
                             request->has_acquisition_token()))
    {
        done->Run();
        return;
    }
    response->set_status(convertStatus(m_mediaPipelineService.releaseFrame(request->session_id(), request->source_id(),
                                                                           request->pool_id(), request->slot_index(),
                                                                           request->acquisition_token())));
    done->Run();
}

std::shared_ptr<IVideoFrameCaptureModuleService>
VideoFrameCaptureModuleServiceFactory::create(service::IMediaPipelineService &mediaPipelineService,
                                              const IMediaPipelineModuleService &ownershipService) const
{
    return std::make_shared<VideoFrameCaptureModuleService>(mediaPipelineService, ownershipService);
}

std::shared_ptr<IVideoFrameCaptureModuleServiceFactory> IVideoFrameCaptureModuleServiceFactory::createFactory()
{
    return std::make_shared<VideoFrameCaptureModuleServiceFactory>();
}
} // namespace firebolt::rialto::server::ipc
