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

#include "MediaPipelineModuleServiceTestsFixture.h"
#include "MediaPipelineModuleService.h"
#include <linux/memfd.h>
#include <string>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace
{
constexpr int32_t kImmediateOutputSourceId{12};
} // namespace

TEST(AttachSourceRequestTests, PreservesAbsentDisabledAndEnabledCaptureOnWire)
{
    const std::string legacyVideoRequest{"\x08\x07\x10\x02", 4};
    const struct
    {
        const char *name;
        std::string wire;
        bool present;
        bool enabled;
    } cases[] = {{"absent", legacyVideoRequest, false, false},
                 {"disabled", legacyVideoRequest + std::string{"\x70\x00", 2}, true, false},
                 {"enabled", legacyVideoRequest + std::string{"\x70\x01", 2}, true, true}};

    for (const auto &testCase : cases)
    {
        SCOPED_TRACE(testCase.name);
        firebolt::rialto::AttachSourceRequest request;
        ASSERT_TRUE(request.ParseFromString(testCase.wire));
        EXPECT_EQ(request.session_id(), 7);
        EXPECT_EQ(request.config_type(), firebolt::rialto::AttachSourceRequest::CONFIG_TYPE_VIDEO);
        EXPECT_EQ(request.has_video_frame_capture(), testCase.present);
        EXPECT_EQ(request.video_frame_capture(), testCase.enabled);

        std::string serialized;
        ASSERT_TRUE(request.SerializeToString(&serialized));
        EXPECT_EQ(serialized, testCase.wire);

        firebolt::rialto::AttachSourceRequest outgoing;
        outgoing.set_session_id(7);
        outgoing.set_config_type(firebolt::rialto::AttachSourceRequest::CONFIG_TYPE_VIDEO);
        if (testCase.present)
        {
            outgoing.set_video_frame_capture(testCase.enabled);
        }
        ASSERT_TRUE(outgoing.SerializeToString(&serialized));
        EXPECT_EQ(serialized, testCase.wire);
    }
}

TEST_F(MediaPipelineModuleServiceTests, shouldConnectClient)
{
    clientWillConnect();
    sendClientConnected();
}

/**
 * Test the factory
 */
TEST_F(MediaPipelineModuleServiceTests, FactoryCreatesObject)
{
    testFactoryCreatesObject();
}

TEST_F(MediaPipelineModuleServiceTests, shouldCreateSession)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToCreateSession)
{
    mediaPipelineServiceWillFailToCreateSession();
    sendCreateSessionRequestAndExpectFailure();
}

TEST_F(MediaPipelineModuleServiceTests, shouldDestroySessionWhenDisconnectClient)
{
    clientWillConnect();
    sendClientConnected();
    mediaPipelineServiceWillCreateSession();
    int sessionId = sendCreateSessionRequestAndReceiveResponse();
    clientWillDisconnect(sessionId);
    sendClientDisconnected();
}

TEST_F(MediaPipelineModuleServiceTests, shouldDestroySession)
{
    mediaPipelineServiceWillDestroySession();
    sendDestroySessionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToDestroySession)
{
    mediaPipelineServiceWillFailToDestroySession();
    sendDestroySessionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldLoadSession)
{
    mediaPipelineServiceWillLoadSession();
    sendLoadRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToLoadSession)
{
    mediaPipelineServiceWillFailToLoadSession();
    sendLoadRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldAttachSource)
{
    mediaPipelineServiceWillAttachSource();
    sendAttachSourceRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldAttachVideoSource)
{
    mediaPipelineServiceWillAttachVideoSource();
    sendAttachVideoSourceRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldAttachDolbySource)
{
    mediaPipelineServiceWillAttachDolbySource();
    sendAttachDolbySourceRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldAcceptCaptureOptInForVideoAndDolbyVision)
{
    using firebolt::rialto::AttachSourceRequest;
    for (const auto configType : {AttachSourceRequest::CONFIG_TYPE_VIDEO,
                                  AttachSourceRequest::CONFIG_TYPE_VIDEO_DOLBY_VISION})
    {
        SCOPED_TRACE(configType);
        AttachSourceRequest request;
        firebolt::rialto::AttachSourceResponse response;
        StrictMock<firebolt::rialto::ipc::ControllerMock> controller;
        StrictMock<firebolt::rialto::ipc::ClosureMock> done;
        request.set_session_id(2);
        request.set_config_type(configType);
        request.set_mime_type("video/h265");
        request.set_video_frame_capture(true);
        request.set_switch_source(false);
        request.set_dolby_vision_profile(5);

        auto capture = std::make_shared<StrictMock<firebolt::rialto::server::VideoFrameCaptureServerInternalMock>>();
        EXPECT_CALL(*m_captureFactoryMock, createVideoFrameCapture()).Times(1).WillOnce(testing::Return(capture));
        EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_)).Times(0);
        EXPECT_CALL(m_mediaPipelineServiceMock, switchSource(testing::_, testing::_)).Times(0);
        EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(2, testing::_, testing::Eq(capture)))
            .WillOnce(testing::Invoke(
                [configType](int, const std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSource> &source,
                             const std::shared_ptr<firebolt::rialto::server::IVideoFrameCaptureServerInternal> &)
                {
                    EXPECT_EQ(source->getType(), firebolt::rialto::MediaSourceType::VIDEO);
                    EXPECT_EQ(source->getConfigType(),
                              configType == AttachSourceRequest::CONFIG_TYPE_VIDEO
                                  ? firebolt::rialto::SourceConfigType::VIDEO
                                  : firebolt::rialto::SourceConfigType::VIDEO_DOLBY_VISION);
                    source->setId(12);
                    return true;
                }));
        EXPECT_CALL(done, Run()).Times(1);

        m_service->attachSource(&controller, &request, &response, &done);
        EXPECT_EQ(response.source_id(), 12);
    }
}

TEST_F(MediaPipelineModuleServiceTests, shouldRejectCaptureOptInForNonVideoBeforeAttachment)
{
    using firebolt::rialto::AttachSourceRequest;
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_)).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_, testing::_)).Times(0);
    EXPECT_CALL(*m_captureFactoryMock, createVideoFrameCapture()).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, switchSource(testing::_, testing::_)).Times(0);
    for (const auto configType : {AttachSourceRequest::CONFIG_TYPE_AUDIO, AttachSourceRequest::CONFIG_TYPE_SUBTITLE,
                                  AttachSourceRequest::CONFIG_TYPE_UNKNOWN})
    {
        SCOPED_TRACE(configType);
        AttachSourceRequest request;
        firebolt::rialto::AttachSourceResponse response;
        StrictMock<firebolt::rialto::ipc::ControllerMock> controller;
        StrictMock<firebolt::rialto::ipc::ClosureMock> done;
        request.set_session_id(2);
        request.set_config_type(configType);
        request.set_video_frame_capture(true);

        testing::InSequence sequence;
        EXPECT_CALL(controller, SetFailed("Operation failed")).Times(1);
        EXPECT_CALL(done, Run()).Times(1);

        m_service->attachSource(&controller, &request, &response, &done);
        EXPECT_FALSE(response.has_source_id());
        EXPECT_EQ(response.source_id(), -1);
    }
}

TEST_F(MediaPipelineModuleServiceTests, shouldRejectCaptureOptInWithSwitchBeforeAttachment)
{
    using firebolt::rialto::AttachSourceRequest;
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_)).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_, testing::_)).Times(0);
    EXPECT_CALL(*m_captureFactoryMock, createVideoFrameCapture()).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, switchSource(testing::_, testing::_)).Times(0);
    for (const auto configType : {AttachSourceRequest::CONFIG_TYPE_VIDEO,
                                  AttachSourceRequest::CONFIG_TYPE_VIDEO_DOLBY_VISION,
                                  AttachSourceRequest::CONFIG_TYPE_AUDIO})
    {
        SCOPED_TRACE(configType);
        AttachSourceRequest request;
        firebolt::rialto::AttachSourceResponse response;
        StrictMock<firebolt::rialto::ipc::ControllerMock> controller;
        StrictMock<firebolt::rialto::ipc::ClosureMock> done;
        request.set_session_id(2);
        request.set_config_type(configType);
        request.set_video_frame_capture(true);
        request.set_switch_source(true);

        testing::InSequence sequence;
        EXPECT_CALL(controller, SetFailed("Operation failed")).Times(1);
        EXPECT_CALL(done, Run()).Times(1);

        m_service->attachSource(&controller, &request, &response, &done);
        EXPECT_FALSE(response.has_source_id());
        EXPECT_EQ(response.source_id(), -1);
    }
}

TEST_F(MediaPipelineModuleServiceTests, shouldPreserveAudioSwitchWithCaptureAbsentOrDisabled)
{
    using firebolt::rialto::AttachSourceRequest;
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_)).Times(0);
    EXPECT_CALL(*m_captureFactoryMock, createVideoFrameCapture()).Times(0);
    for (const bool explicitFalse : {false, true})
    {
        SCOPED_TRACE(explicitFalse);
        AttachSourceRequest request;
        firebolt::rialto::AttachSourceResponse response;
        StrictMock<firebolt::rialto::ipc::ControllerMock> controller;
        StrictMock<firebolt::rialto::ipc::ClosureMock> done;
        request.set_session_id(2);
        request.set_config_type(AttachSourceRequest::CONFIG_TYPE_AUDIO);
        request.set_mime_type("audio/mp4");
        request.set_switch_source(true);
        if (explicitFalse)
        {
            request.set_video_frame_capture(false);
        }

        EXPECT_CALL(m_mediaPipelineServiceMock, switchSource(2, testing::_))
            .WillOnce(testing::Invoke(
                [](int, const std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSource> &source)
                {
                    EXPECT_EQ(source->getType(), firebolt::rialto::MediaSourceType::AUDIO);
                    source->setId(12);
                    return true;
                }));
        EXPECT_CALL(done, Run()).Times(1);

        m_service->attachSource(&controller, &request, &response, &done);
        EXPECT_EQ(response.source_id(), 12);
    }
}

TEST_F(MediaPipelineModuleServiceTests, shouldAttachSubtitleSource)
{
    mediaPipelineServiceWillAttachSubtitleSource();
    sendAttachSubtitleSourceRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldNotCreateCaptureForDisabledVideoAttach)
{
    firebolt::rialto::AttachSourceRequest request;
    firebolt::rialto::AttachSourceResponse response;
    request.set_session_id(2);
    request.set_config_type(firebolt::rialto::AttachSourceRequest::CONFIG_TYPE_VIDEO);
    request.set_video_frame_capture(false);
    EXPECT_CALL(*m_captureFactoryMock, createVideoFrameCapture()).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_, testing::_)).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(2, testing::_)).WillOnce(testing::Return(true));
    EXPECT_CALL(*m_closureMock, Run()).Times(1);
    m_service->attachSource(m_controllerMock.get(), &request, &response, m_closureMock.get());
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailRequestedCaptureWhenFactoryReturnsNull)
{
    firebolt::rialto::AttachSourceRequest request;
    firebolt::rialto::AttachSourceResponse response;
    request.set_session_id(2);
    request.set_config_type(firebolt::rialto::AttachSourceRequest::CONFIG_TYPE_VIDEO);
    request.set_video_frame_capture(true);
    response.set_source_id(42);
    EXPECT_CALL(*m_captureFactoryMock, createVideoFrameCapture()).Times(1).WillOnce(testing::Return(nullptr));
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_)).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_, testing::_)).Times(0);
    expectRequestFailure();
    m_service->attachSource(m_controllerMock.get(), &request, &response, m_closureMock.get());
    EXPECT_FALSE(response.has_source_id());
    EXPECT_EQ(response.source_id(), -1);
}

TEST_F(MediaPipelineModuleServiceTests, shouldReleaseCaptureAndReturnNoSourceIdOnSynchronousAttachFailure)
{
    using firebolt::rialto::AttachSourceRequest;
    for (const auto configType : {AttachSourceRequest::CONFIG_TYPE_VIDEO,
                                  AttachSourceRequest::CONFIG_TYPE_VIDEO_DOLBY_VISION})
    {
        SCOPED_TRACE(configType);
        AttachSourceRequest request;
        firebolt::rialto::AttachSourceResponse response;
        StrictMock<firebolt::rialto::ipc::ControllerMock> controller;
        StrictMock<firebolt::rialto::ipc::ClosureMock> done;
        request.set_session_id(2);
        request.set_config_type(configType);
        request.set_video_frame_capture(true);
        response.set_source_id(99);
        std::weak_ptr<firebolt::rialto::server::IVideoFrameCaptureServerInternal> lifetime;

        EXPECT_CALL(*m_captureFactoryMock, createVideoFrameCapture())
            .Times(1)
            .WillOnce(testing::Invoke(
                [&]()
                {
                    auto capture =
                        std::make_shared<StrictMock<firebolt::rialto::server::VideoFrameCaptureServerInternalMock>>();
                    lifetime = capture;
                    return capture;
                }));
        EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(2, testing::_, testing::_))
            .WillOnce(testing::Invoke(
                [&](int, const std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSource> &source,
                    const std::shared_ptr<firebolt::rialto::server::IVideoFrameCaptureServerInternal> &capture)
                {
                    EXPECT_EQ(capture, lifetime.lock());
                    source->setId(42);
                    return false;
                }));
        testing::InSequence sequence;
        EXPECT_CALL(controller, SetFailed("Operation failed")).Times(1);
        EXPECT_CALL(done, Run()).Times(1);

        m_service->attachSource(&controller, &request, &response, &done);
        EXPECT_FALSE(response.has_source_id());
        EXPECT_EQ(response.source_id(), -1);
        EXPECT_TRUE(lifetime.expired());
    }
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailRequestedCaptureWhenFactoryIsMissing)
{
    m_service = std::make_shared<firebolt::rialto::server::ipc::MediaPipelineModuleService>(
        m_mediaPipelineServiceMock, nullptr);
    firebolt::rialto::AttachSourceRequest request;
    firebolt::rialto::AttachSourceResponse response;
    request.set_session_id(2);
    request.set_config_type(firebolt::rialto::AttachSourceRequest::CONFIG_TYPE_VIDEO);
    request.set_video_frame_capture(true);
    response.set_source_id(42);
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_)).Times(0);
    EXPECT_CALL(m_mediaPipelineServiceMock, attachSource(testing::_, testing::_, testing::_)).Times(0);
    expectRequestFailure();

    m_service->attachSource(m_controllerMock.get(), &request, &response, m_closureMock.get());
    EXPECT_FALSE(response.has_source_id());
    EXPECT_EQ(response.source_id(), -1);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailAttachUnknownSource)
{
    mediaPipelineServiceWillFailToAttachUnknownSource();
    sendAttachUnknownSourceRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldAttachAudioSourceWithAdditionalData)
{
    mediaPipelineServiceWillAttachAudioSourceWithAdditionaldata();
    sendAttachAudioSourceWithAdditionalDataRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSwitchSource)
{
    mediaPipelineServiceWillSwitchSource();
    sendAttachSourceRequestWithSwitchSourceAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSwitchSource)
{
    mediaPipelineServiceWillFailToSwitchSource();
    sendAttachSourceRequestWithSwitchSourceAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToAttachSource)
{
    mediaPipelineServiceWillFailToAttachSource();
    sendAttachSourceRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSucceedAllSourcesAttached)
{
    mediaPipelineServiceWillSucceedAllSourcesAttached();
    sendAllSourcesAttachedRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailAllSourcesAttached)
{
    mediaPipelineServiceWillFailAllSourcesAttached();
    sendAllSourcesAttachedRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldPlay)
{
    mediaPipelineServiceWillPlay();
    sendPlayRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToPlay)
{
    mediaPipelineServiceWillFailToPlay();
    sendPlayRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldPause)
{
    mediaPipelineServiceWillPause();
    sendPauseRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToPause)
{
    mediaPipelineServiceWillFailToPause();
    sendPauseRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldStop)
{
    mediaPipelineServiceWillStop();
    sendStopRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToStop)
{
    mediaPipelineServiceWillFailToStop();
    sendStopRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetPosition)
{
    mediaPipelineServiceWillSetPosition();
    sendSetPositionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetPosition)
{
    mediaPipelineServiceWillFailToSetPosition();
    sendSetPositionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldHaveData)
{
    mediaPipelineServiceWillHaveData();
    sendHaveDataRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailWhenHaveDataIsReceived)
{
    mediaPipelineServiceWillFailToHaveData();
    sendHaveDataRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetPlaybackRate)
{
    mediaPipelineServiceWillSetPlaybackRate();
    sendSetPlaybackRateRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailWhenSetPlaybackRateIsReceived)
{
    mediaPipelineServiceWillFailToSetPlaybackRate();
    sendSetPlaybackRateRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetVideoWindow)
{
    mediaPipelineServiceWillSetVideoWindow();
    sendSetVideoWindowRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetVideoWindow)
{
    mediaPipelineServiceWillFailToSetVideoWindow();
    sendSetVideoWindowRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetPosition)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillGetPosition();
    sendGetPositionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetPosition)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToGetPosition();
    sendGetPositionRequestAndReceiveResponseWithoutPositionMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetDuration)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillGetDuration();
    sendGetDurationRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetDuration)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToGetDuration();
    sendGetDurationRequestAndReceiveResponseWithoutDurationMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetImmediateOutput)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillSetImmediateOutput(sessionId);
    sendSetImmediateOutputRequestAndReceiveResponse(sessionId, kImmediateOutputSourceId);
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetImmediateOutputForAudioSourceInSeparateSession)
{
    testSetImmediateOutputForAudioSourceInSeparateSession();
}

TEST_F(MediaPipelineModuleServiceTests, shouldApplyPendingImmediateOutputWhenPeerAudioSourceAttachesLater)
{
    testApplyPendingImmediateOutputWhenPeerAudioSourceAttachesLater();
}

TEST_F(MediaPipelineModuleServiceTests, shouldNotGuessAudioSessionWhenMultiplePeerAudioSessionsExist)
{
    testDoNotGuessAudioSessionWhenMultiplePeerAudioSessionsExist();
}

TEST_F(MediaPipelineModuleServiceTests, shouldApplyPendingImmediateOutputWhenAudioSourceAttachesLater)
{
    testApplyPendingImmediateOutputWhenAudioSourceAttachesLater();
}

TEST_F(MediaPipelineModuleServiceTests, shouldPreserveTrackedSourceIdWhenSwitchingAudioSource)
{
    testPreserveTrackedSourceIdWhenSwitchingAudioSource();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetVideoImmediateOutputWhenMultipleAudioSourcesExist)
{
    testSetVideoImmediateOutputWhenMultipleAudioSourcesExist();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetImmediateOutput)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToSetImmediateOutput(sessionId);
    sendSetImmediateOutputRequestAndReceiveFail(sessionId);
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetImmediateOutput)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillGetImmediateOutput();
    sendGetImmediateOutputRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetImmediateOutput)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToGetImmediateOutput();
    sendGetImmediateOutputRequestAndReceiveFail();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetReportDecodeErrors)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillSetReportDecodeErrors();
    sendSetReportDecodeErrorsRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetReportDecodeErrors)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToSetReportDecodeErrors();
    sendSetReportDecodeErrorsRequestAndReceiveFail();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetBatchDecryption)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillSetBatchDecryption();
    sendSetBatchDecryptionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetBatchDecryption)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToSetBatchDecryption();
    sendSetBatchDecryptionRequestAndReceiveFail();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetQueuedFrames)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillGetQueuedFrames();
    sendGetQueuedFramesRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetQueuedFrames)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToGetQueuedFrames();
    sendGetQueuedFramesRequestAndReceiveFail();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetStats)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillGetStats();
    sendGetStatsRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetStats)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToGetStats();
    sendGetStatsRequestAndReceiveResponseWithoutStatsMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetFrameCounters)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillGetFrameCounters(sessionId);
    sendGetFrameCountersRequestAndReceiveResponse(sessionId);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetFrameCounters)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToGetFrameCounters(sessionId);
    sendGetFrameCountersRequestAndReceiveFail(sessionId);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetFrameCountersWhenSessionNotOwnedByClient)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    EXPECT_CALL(*m_controllerMock, getClient()).WillOnce(Return(m_clientMock));
    expectRequestFailure();
    sendGetFrameCountersRequestAndReceiveFail(sessionId + 1);
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetMetricSubscription)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillSetMetricSubscription(sessionId);
    sendSetMetricSubscriptionRequestAndReceiveResponse(sessionId);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetMetricSubscription)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToSetMetricSubscription(sessionId);
    sendSetMetricSubscriptionRequestAndReceiveFail(sessionId);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetMetricSubscriptionWhenSessionNotOwnedByClient)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    EXPECT_CALL(*m_controllerMock, getClient()).WillOnce(Return(m_clientMock));
    expectRequestFailure();
    sendSetMetricSubscriptionRequestAndReceiveFail(sessionId + 1);
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendPlaybackStateChangedEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendPlaybackStateChangedEvent();
    sendPlaybackStateChangedEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendNetworkStateChangedEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendNetworkStateChangedEvent();
    sendNetworkStateChangedEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendNeedMediaDataEvent)
{
    mediaPipelineServiceWillCreateSession();
    int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendNeedMediaDataEvent(sessionId);
    sendNeedMediaDataEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendPositionChangeEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendPostionChangeEvent();
    sendPostionChangeEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendQosEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendQosEvent();
    sendQosEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendPlaybackErrorEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendPlaybackErrorEvent();
    sendPlaybackErrorEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendMediaDataEvents)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendMediaDataEvents();
    sendMediaDataEvents();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendFirstFrameReceivedEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendFirstFrameReceivedEvent();
    sendFirstFrameReceivedEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendSourceFlushedEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendSourceFlushedEvent();
    sendSourceFlushedEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSendPlaybackInfoEvent)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaClientWillSendPlaybackInfoEvent();
    sendPlaybackInfoEvent();
}

TEST_F(MediaPipelineModuleServiceTests, shouldRenderFrame)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillRenderFrame();
    sendRenderFrameRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, renderFrameFails)
{
    mediaPipelineServiceWillCreateSession();
    sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillFailToRenderFrame();
    sendRenderFrameRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetVolume)
{
    mediaPipelineServiceWillSetVolume();
    sendSetVolumeRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetVolume)
{
    mediaPipelineServiceWillFailToSetVolume();
    sendSetVolumeRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetVolume)
{
    mediaPipelineServiceWillGetVolume();
    sendGetVolumeRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetVolume)
{
    mediaPipelineServiceWillFailToGetVolume();
    sendGetVolumeRequestAndReceiveResponseWithoutVolumeMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetMute)
{
    mediaPipelineServiceWillSetMute();
    sendSetMuteRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetMute)
{
    mediaPipelineServiceWillFailToSetMute();
    sendSetMuteRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetMute)
{
    mediaPipelineServiceWillGetMute();
    sendGetMuteRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetMute)
{
    mediaPipelineServiceWillFailToGetMute();
    sendGetMuteRequestAndReceiveResponseWithoutMuteMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetLowLatency)
{
    mediaPipelineServiceWillSetLowLatency();
    sendSetLowLatencyRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetLowLatency)
{
    mediaPipelineServiceWillFailToSetLowLatency();
    sendSetLowLatencyRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetSync)
{
    mediaPipelineServiceWillSetSync();
    sendSetSyncRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetSync)
{
    mediaPipelineServiceWillFailToSetSync();
    sendSetSyncRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetSync)
{
    mediaPipelineServiceWillGetSync();
    sendGetSyncRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetSync)
{
    mediaPipelineServiceWillFailToGetSync();
    sendGetSyncRequestAndReceiveResponseWithoutSyncMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetSyncOff)
{
    mediaPipelineServiceWillSetSyncOff();
    sendSetSyncOffRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetSyncOff)
{
    mediaPipelineServiceWillFailToSetSyncOff();
    sendSetSyncOffRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetStreamSyncMode)
{
    mediaPipelineServiceWillSetStreamSyncMode();
    sendSetStreamSyncModeRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetStreamSyncMode)
{
    mediaPipelineServiceWillFailToSetStreamSyncMode();
    sendSetStreamSyncModeRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetStreamSyncMode)
{
    mediaPipelineServiceWillGetStreamSyncMode();
    sendGetStreamSyncModeRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetStreamSyncMode)
{
    mediaPipelineServiceWillFailToGetStreamSyncMode();
    sendGetStreamSyncModeRequestAndReceiveResponseWithoutStreamSyncModeMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFlush)
{
    mediaPipelineServiceWillFlush();
    sendFlushRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToFlush)
{
    mediaPipelineServiceWillFailToFlush();
    sendFlushRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetSourcePosition)
{
    mediaPipelineServiceWillSetSourcePosition();
    sendSetSourcePositionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetSourcePosition)
{
    mediaPipelineServiceWillFailToSetSourcePosition();
    sendSetSourcePositionRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldProcessAudioGap)
{
    mediaPipelineServiceWillProcessAudioGap();
    sendProcessAudioGapRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToProcessAudioGap)
{
    mediaPipelineServiceWillFailToProcessAudioGap();
    sendProcessAudioGapRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetTextTrackIdentifier)
{
    mediaPipelineServiceWillSetTextTrackIdentifier();
    sendSetTextTrackIdentifierRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetTextTrackIdentifier)
{
    mediaPipelineServiceWillFailToSetTextTrackIdentifier();
    sendSetTextTrackIdentifierRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetTextTrackIdentifier)
{
    mediaPipelineServiceWillGetTextTrackIdentifier();
    sendGetTextTrackIdentifierRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetTextTrackIdentifier)
{
    mediaPipelineServiceWillFailToGetTextTrackIdentifier();
    sendGetTextTrackIdentifierRequestAndReceiveResponseWithoutMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetBufferingLimit)
{
    mediaPipelineServiceWillSetBufferingLimit();
    sendSetBufferingLimitRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetBufferingLimit)
{
    mediaPipelineServiceWillFailToSetBufferingLimit();
    sendSetBufferingLimitRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetBufferingLimit)
{
    mediaPipelineServiceWillGetBufferingLimit();
    sendGetBufferingLimitRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetBufferingLimit)
{
    mediaPipelineServiceWillFailToGetBufferingLimit();
    sendGetBufferingLimitRequestAndReceiveResponseWithoutMatch();
}

TEST_F(MediaPipelineModuleServiceTests, shouldSetUseBuffering)
{
    mediaPipelineServiceWillSetUseBuffering();
    sendSetUseBufferingRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToSetUseBuffering)
{
    mediaPipelineServiceWillFailToSetUseBuffering();
    sendSetUseBufferingRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldGetUseBuffering)
{
    mediaPipelineServiceWillGetUseBuffering();
    sendGetUseBufferingRequestAndReceiveResponse();
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToGetUseBuffering)
{
    mediaPipelineServiceWillFailToGetUseBuffering();
    sendGetUseBufferingRequestAndReceiveResponseWithoutMatch();
}
