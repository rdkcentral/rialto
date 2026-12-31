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

#include "ClientMock.h"
#include "IpcControllerMock.h"
#include "MediaPipelineModuleServiceMock.h"
#include "MediaPipelineServiceMock.h"
#include "VideoFrameCaptureModuleService.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

using firebolt::rialto::VideoFrameCaptureStatus;
using firebolt::rialto::ipc::ClientMock;
using firebolt::rialto::ipc::ControllerMock;
using firebolt::rialto::server::ipc::MediaPipelineModuleServiceMock;
using firebolt::rialto::server::ipc::VideoFrameCaptureModuleService;
using firebolt::rialto::server::service::MediaPipelineServiceMock;
using ::testing::_;
using ::testing::DoAll;
using ::testing::Ref;
using ::testing::Return;
using ::testing::SetArgReferee;
using ::testing::StrictMock;

namespace
{
constexpr int kSessionId{42};
constexpr int32_t kSourceId{9};

class Done : public google::protobuf::Closure
{
public:
    void Run() override { ++calls; }
    int calls{0};
};
} // namespace

TEST(VideoFrameCaptureModuleServiceTest, DelegatesCapabilitiesWithRequestIds)
{
    StrictMock<MediaPipelineServiceMock> service;
    StrictMock<MediaPipelineModuleServiceMock> ownership;
    auto client = std::make_shared<StrictMock<ClientMock>>();
    StrictMock<ControllerMock> controller;
    VideoFrameCaptureModuleService module{service, ownership};
    firebolt::rialto::GetVideoFrameCaptureCapabilitiesRequest request;
    request.set_session_id(kSessionId);
    request.set_source_id(kSourceId);
    firebolt::rialto::GetVideoFrameCaptureCapabilitiesResponse response;
    Done done;
    const firebolt::rialto::VideoFrameCaptureCaps expected{7, 11, {3840, 2160}, 2, 4, 3};
    EXPECT_CALL(service, getVideoFrameCaptureCapabilities(kSessionId, kSourceId, _))
        .WillOnce(DoAll(SetArgReferee<2>(expected), Return(VideoFrameCaptureStatus::OK)));
    EXPECT_CALL(controller, getClient()).WillOnce(Return(client));
    EXPECT_CALL(ownership, isClientSession(_, kSessionId)).WillOnce(Return(true));

    module.getCapabilities(&controller, &request, &response, &done);

    EXPECT_EQ(response.status(), firebolt::rialto::VIDEO_FRAME_CAPTURE_WIRE_STATUS_OK);
    EXPECT_EQ(response.drm_format(), expected.drmFormat);
    EXPECT_EQ(response.admitted_slots(), expected.admittedSlots);
    EXPECT_EQ(done.calls, 1);
}

TEST(VideoFrameCaptureModuleServiceTest, DelegatesAcquireWithRequestIds)
{
    StrictMock<MediaPipelineServiceMock> service;
    StrictMock<MediaPipelineModuleServiceMock> ownership;
    VideoFrameCaptureModuleService module{service, ownership};
    auto client = std::make_shared<StrictMock<ClientMock>>();
    StrictMock<ControllerMock> controller;
    firebolt::rialto::AcquireCurrentVideoFrameRequest request;
    request.set_session_id(kSessionId);
    request.set_source_id(kSourceId);
    firebolt::rialto::AcquireCurrentVideoFrameResponse response;
    Done done;
    EXPECT_CALL(service, acquireCurrentFrame(kSessionId, kSourceId, _))
        .WillOnce(Return(VideoFrameCaptureStatus::NO_NEW_FRAME));
    EXPECT_CALL(controller, getClient()).WillOnce(Return(client));
    EXPECT_CALL(ownership, isClientSession(_, kSessionId)).WillOnce(Return(true));

    module.acquireCurrentFrame(&controller, &request, &response, &done);

    EXPECT_EQ(response.status(), firebolt::rialto::VIDEO_FRAME_CAPTURE_WIRE_STATUS_NO_NEW_FRAME);
    EXPECT_EQ(done.calls, 1);
}

TEST(VideoFrameCaptureModuleServiceTest, DelegatesReleaseWithRequestIds)
{
    StrictMock<MediaPipelineServiceMock> service;
    StrictMock<MediaPipelineModuleServiceMock> ownership;
    VideoFrameCaptureModuleService module{service, ownership};
    auto client = std::make_shared<StrictMock<ClientMock>>();
    StrictMock<ControllerMock> controller;
    firebolt::rialto::ReleaseVideoFrameRequest request;
    request.set_session_id(kSessionId);
    request.set_source_id(kSourceId);
    request.set_pool_id(1);
    request.set_slot_index(2);
    request.set_acquisition_token(3);
    firebolt::rialto::ReleaseVideoFrameResponse response;
    Done done;
    EXPECT_CALL(service, releaseFrame(kSessionId, kSourceId, 1, 2, 3)).WillOnce(Return(VideoFrameCaptureStatus::OK));
    EXPECT_CALL(controller, getClient()).WillOnce(Return(client));
    EXPECT_CALL(ownership, isClientSession(_, kSessionId)).WillOnce(Return(true));

    module.releaseFrame(&controller, &request, &response, &done);

    EXPECT_EQ(response.status(), firebolt::rialto::VIDEO_FRAME_CAPTURE_WIRE_STATUS_OK);
    EXPECT_EQ(done.calls, 1);
}

TEST(VideoFrameCaptureModuleServiceTest, RejectsWrongClientAsControllerFailure)
{
    StrictMock<MediaPipelineServiceMock> service;
    StrictMock<MediaPipelineModuleServiceMock> ownership;
    VideoFrameCaptureModuleService module{service, ownership};
    auto client = std::make_shared<StrictMock<ClientMock>>();
    StrictMock<ControllerMock> controller;
    firebolt::rialto::GetVideoFrameCaptureCapabilitiesRequest request;
    request.set_session_id(kSessionId);
    request.set_source_id(kSourceId);
    firebolt::rialto::GetVideoFrameCaptureCapabilitiesResponse response;
    Done done;
    EXPECT_CALL(controller, getClient()).WillOnce(Return(client));
    EXPECT_CALL(ownership, isClientSession(_, kSessionId)).WillOnce(Return(false));
    EXPECT_CALL(controller, SetFailed("Operation failed"));

    module.getCapabilities(&controller, &request, &response, &done);

    EXPECT_EQ(done.calls, 1);
}

TEST(VideoFrameCaptureModuleServiceTest, RejectsMissingRequiredFieldAsControllerFailure)
{
    StrictMock<MediaPipelineServiceMock> service;
    StrictMock<MediaPipelineModuleServiceMock> ownership;
    VideoFrameCaptureModuleService module{service, ownership};
    StrictMock<ControllerMock> controller;
    firebolt::rialto::ReleaseVideoFrameRequest request;
    request.set_session_id(kSessionId);
    request.set_source_id(kSourceId);
    firebolt::rialto::ReleaseVideoFrameResponse response;
    Done done;
    EXPECT_CALL(controller, SetFailed("Missing required capture field"));

    module.releaseFrame(&controller, &request, &response, &done);

    EXPECT_EQ(done.calls, 1);
}
