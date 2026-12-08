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

#include "MediaPipelineModuleServiceTestsFixture.h"
#include <linux/memfd.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace
{
constexpr int32_t kImmediateOutputSourceId{12};
constexpr int kVideoFrameCaptureSessionId{3};
} // namespace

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

TEST_F(MediaPipelineModuleServiceTests, shouldAttachSubtitleSource)
{
    mediaPipelineServiceWillAttachSubtitleSource();
    sendAttachSubtitleSourceRequestAndReceiveResponse();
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

TEST_F(MediaPipelineModuleServiceTests, shouldAttachVideoFrameCaptureOfTheCallingConnection)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    captureClientLookupWillFindClient(true);
    mediaPipelineServiceWillAttachVideoFrameCapture(sessionId, true);
    sendAttachVideoFrameCaptureRequestAndExpect(sessionId, true);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToAttachVideoFrameCaptureRejectedByService)
{
    // the service rejects a wrong state and another connection's capture ID
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    captureClientLookupWillFindClient(true);
    mediaPipelineServiceWillAttachVideoFrameCapture(sessionId, false);
    sendAttachVideoFrameCaptureRequestAndExpect(sessionId, false);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToAttachVideoFrameCaptureForConnectionWithoutCaptures)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    captureClientLookupWillFindClient(false);
    sendAttachVideoFrameCaptureRequestAndExpect(sessionId, false); // the service is not called
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToAttachVideoFrameCaptureWithoutLookup)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    sendAttachVideoFrameCaptureRequestAndExpect(sessionId, false);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToAttachVideoFrameCaptureForUnknownClient)
{
    captureClientLookupWillFindClient(true);
    sendAttachVideoFrameCaptureRequestAndExpect(kVideoFrameCaptureSessionId, false); // the service is not called
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToAttachVideoFrameCaptureWhenSessionNotOwnedByClient)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    captureClientLookupWillFindClient(true);
    sendAttachVideoFrameCaptureRequestAndExpect(sessionId + 1, false); // the service is not called
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToAttachVideoFrameCaptureToSessionOfAnotherClient)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    const auto kOtherClient{std::make_shared<StrictMock<firebolt::rialto::ipc::ClientMock>>()};
    createSessionOnConnection(kOtherClient); // the other connection owns a session too
    captureClientLookupWillFindClient(true);
    sendAttachVideoFrameCaptureRequestAndExpect(sessionId, false, kOtherClient); // the service is not called
}

TEST_F(MediaPipelineModuleServiceTests, shouldDetachVideoFrameCapture)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillDetachVideoFrameCapture(sessionId, true);
    sendDetachVideoFrameCaptureRequestAndExpect(sessionId, true);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToDetachVideoFrameCapture)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    mediaPipelineServiceWillDetachVideoFrameCapture(sessionId, false);
    sendDetachVideoFrameCaptureRequestAndExpect(sessionId, false);
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToDetachVideoFrameCaptureForUnknownClient)
{
    sendDetachVideoFrameCaptureRequestAndExpect(kVideoFrameCaptureSessionId, false); // the service is not called
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToDetachVideoFrameCaptureWhenSessionNotOwnedByClient)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    sendDetachVideoFrameCaptureRequestAndExpect(sessionId + 1, false); // the service is not called
}

TEST_F(MediaPipelineModuleServiceTests, shouldFailToDetachVideoFrameCaptureOfAnotherClient)
{
    mediaPipelineServiceWillCreateSession();
    const int sessionId = sendCreateSessionRequestAndReceiveResponse();
    const auto kOtherClient{std::make_shared<StrictMock<firebolt::rialto::ipc::ClientMock>>()};
    createSessionOnConnection(kOtherClient); // the other connection owns a session too
    sendDetachVideoFrameCaptureRequestAndExpect(sessionId, false, kOtherClient); // the service is not called
}
