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

#include <gtest/gtest.h>

#include "FlushWatcherMock.h"
#include "GenericPlayerContext.h"
#include "GlibWrapperMock.h"
#include "GstGenericPlayerClientMock.h"
#include "GstGenericPlayerPrivateMock.h"
#include "GstTextTrackSinkFactoryMock.h"
#include "GstWrapperMock.h"
#include "HeartbeatHandlerMock.h"
#include "RdkGstreamerUtilsWrapperMock.h"
#include "tasks/IPlayerTask.h"
#include "tasks/generic/AttachSamples.h"
#include "tasks/generic/AttachSource.h"
#include "tasks/generic/CheckAudioUnderflow.h"
#include "tasks/generic/DeepElementAdded.h"
#include "tasks/generic/EnoughData.h"
#include "tasks/generic/Eos.h"
#include "tasks/generic/FinishSetupSource.h"
#include "tasks/generic/FirstFrameReceived.h"
#include "tasks/generic/Flush.h"
#include "tasks/generic/GenericPlayerTaskFactory.h"
#include "tasks/generic/HandleBusMessage.h"
#include "tasks/generic/NeedData.h"
#include "tasks/generic/Pause.h"
#include "tasks/generic/Ping.h"
#include "tasks/generic/Play.h"
#include "tasks/generic/ProcessAudioGap.h"
#include "tasks/generic/ReadShmDataAndAttachSamples.h"
#include "tasks/generic/RemoveSource.h"
#include "tasks/generic/RenderFrame.h"
#include "tasks/generic/ReportPosition.h"
#include "tasks/generic/SetBatchDecryption.h"
#include "tasks/generic/SetBufferingLimit.h"
#include "tasks/generic/SetImmediateOutput.h"
#include "tasks/generic/SetLowLatency.h"
#include "tasks/generic/SetMute.h"
#include "tasks/generic/SetPlaybackRate.h"
#include "tasks/generic/SetPosition.h"
#include "tasks/generic/SetReportDecodeErrors.h"
#include "tasks/generic/SetSourcePosition.h"
#include "tasks/generic/SetStreamSyncMode.h"
#include "tasks/generic/SetSync.h"
#include "tasks/generic/SetSyncOff.h"
#include "tasks/generic/SetTextTrackIdentifier.h"
#include "tasks/generic/SetUseBuffering.h"
#include "tasks/generic/SetVideoGeometry.h"
#include "tasks/generic/SetVolume.h"
#include "tasks/generic/SetZorder.h"
#include "tasks/generic/SetupElement.h"
#include "tasks/generic/SetupSource.h"
#include "tasks/generic/Shutdown.h"
#include "tasks/generic/Stop.h"
#include "tasks/generic/SwitchSource.h"
#include "tasks/generic/SynchroniseSubtitleClock.h"
#include "tasks/generic/Underflow.h"
#include "tasks/generic/UpdatePlaybackGroup.h"

using testing::_;
using testing::Return;
using testing::StrictMock;

class GenericPlayerTaskFactoryTest : public testing::Test
{
protected:
    firebolt::rialto::server::GenericPlayerContext m_context;
    StrictMock<firebolt::rialto::server::GstGenericPlayerPrivateMock> m_gstPlayer;
    StrictMock<firebolt::rialto::server::GstGenericPlayerClientMock> m_gstPlayerClient;
    std::shared_ptr<firebolt::rialto::wrappers::GlibWrapperMock> m_glibWrapper{
        std::make_shared<StrictMock<firebolt::rialto::wrappers::GlibWrapperMock>>()};
    std::shared_ptr<firebolt::rialto::wrappers::GstWrapperMock> m_gstWrapper{
        std::make_shared<StrictMock<firebolt::rialto::wrappers::GstWrapperMock>>()};
    std::shared_ptr<firebolt::rialto::wrappers::RdkGstreamerUtilsWrapperMock> m_rdkGstreamerUtilsWrapper{
        std::make_shared<StrictMock<firebolt::rialto::wrappers::RdkGstreamerUtilsWrapperMock>>()};
    std::shared_ptr<firebolt::rialto::server::GstTextTrackSinkFactoryMock> m_gstTextTrackSinkFactoryMock{
        std::make_shared<StrictMock<firebolt::rialto::server::GstTextTrackSinkFactoryMock>>()};
    StrictMock<firebolt::rialto::server::FlushWatcherMock> m_flushWatcherMock;
    firebolt::rialto::server::GenericPlayerTaskFactory m_sut{&m_gstPlayerClient, m_gstWrapper, m_glibWrapper,
                                                             m_rdkGstreamerUtilsWrapper, m_gstTextTrackSinkFactoryMock};
};

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateAttachSamples)
{
    auto task = m_sut.createAttachSamples(m_context, m_gstPlayer, {});
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::AttachSamples &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateAttachSource)
{
    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSource> source =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSourceVideo>("video/mpeg");
    auto task = m_sut.createAttachSource(m_context, m_gstPlayer, source);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::AttachSource &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateDeepElementAdded)
{
    GstElement element{};
    EXPECT_CALL(*m_gstWrapper, gstObjectParent(_)).WillOnce(Return(nullptr));
    EXPECT_CALL(*m_gstWrapper, gstObjectCast(_)).WillOnce(Return(nullptr));
    EXPECT_CALL(*m_gstWrapper, gstElementGetName(_)).WillOnce(Return(nullptr));
    EXPECT_CALL(*m_glibWrapper, gFree(nullptr));
    // The task destructor releases the element reference taken when the task is scheduled.
    EXPECT_CALL(*m_gstWrapper, gstObjectUnref(&element));
    auto task = m_sut.createDeepElementAdded(m_context, m_gstPlayer, nullptr, nullptr, &element);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::DeepElementAdded &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateEnoughData)
{
    auto task = m_sut.createEnoughData(m_context, nullptr);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::EnoughData &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateEos)
{
    auto task = m_sut.createEos(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::AUDIO);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Eos &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateFinishSetupSource)
{
    auto task = m_sut.createFinishSetupSource(m_context, m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::FinishSetupSource &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateHandleBusMessage)
{
    constexpr bool kNoFlushOngoing{false};
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));

    auto task = m_sut.createHandleBusMessage(m_context, m_gstPlayer, nullptr, m_flushWatcherMock);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::HandleBusMessage &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateNeedData)
{
    auto task = m_sut.createNeedData(m_context, m_gstPlayer, nullptr);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::NeedData &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreatePause)
{
    auto task = m_sut.createPause(m_context, m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Pause &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreatePlay)
{
    auto task = m_sut.createPlay(m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Play &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateReadShmDataAndAttachSamples)
{
    auto task = m_sut.createReadShmDataAndAttachSamples(m_context, m_gstPlayer, nullptr);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::ReadShmDataAndAttachSamples &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateRemoveSource)
{
    auto task = m_sut.createRemoveSource(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::AUDIO);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::RemoveSource &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateReportPosition)
{
    auto task = m_sut.createReportPosition(m_context, m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::ReportPosition &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateCheckAudioUnderflow)
{
    auto task = m_sut.createCheckAudioUnderflow(m_context, m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::CheckAudioUnderflow &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetPosition)
{
    auto task = m_sut.createSetPosition(m_context, m_gstPlayer, 0);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetPosition &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetupElement)
{
    auto task = m_sut.createSetupElement(m_context, m_gstPlayer, nullptr);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetupElement &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetupSource)
{
    auto task = m_sut.createSetupSource(m_context, m_gstPlayer, nullptr);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetupSource &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetVideoGeometry)
{
    auto task = m_sut.createSetVideoGeometry(m_context, m_gstPlayer, firebolt::rialto::server::Rectangle{});
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetVideoGeometry &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetVolume)
{
    constexpr double kVolume{0.7};
    constexpr uint32_t kVolumeDuration{1000};
    constexpr firebolt::rialto::EaseType kEaseType{firebolt::rialto::EaseType::EASE_LINEAR};
    auto task = m_sut.createSetVolume(m_context, m_gstPlayer, kVolume, kVolumeDuration, kEaseType);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetVolume &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetMute)
{
    constexpr bool kMute{false};
    auto task = m_sut.createSetMute(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::AUDIO, kMute);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetMute &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetLowLatency)
{
    constexpr bool kLowLatency{true};
    auto task = m_sut.createSetLowLatency(m_context, m_gstPlayer, kLowLatency);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetLowLatency &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetSync)
{
    constexpr bool kSync{true};
    auto task = m_sut.createSetSync(m_context, m_gstPlayer, kSync);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetSync &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetSyncOff)
{
    constexpr bool kSyncOff{true};
    auto task = m_sut.createSetSyncOff(m_context, m_gstPlayer, kSyncOff);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetSyncOff &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetStreamSyncMode)
{
    constexpr int32_t kStreamSyncMode{1};
    auto task = m_sut.createSetStreamSyncMode(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::AUDIO,
                                              kStreamSyncMode);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetStreamSyncMode &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateShutdown)
{
    auto task = m_sut.createShutdown(m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Shutdown &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateStop)
{
    auto task = m_sut.createStop(m_context, m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Stop &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateUnderflow)
{
    bool enabled{false};
    auto task = m_sut.createUnderflow(m_context, m_gstPlayer, enabled, firebolt::rialto::MediaSourceType::VIDEO);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Underflow &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateFirstFrameReceived)
{
    auto task = m_sut.createFirstFrameReceived(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::VIDEO);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::FirstFrameReceived &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetPlaybackRate)
{
    auto task = m_sut.createSetPlaybackRate(m_context, 1.25);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetPlaybackRate &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateUpdatePlaybackGroup)
{
    GstElement typefind{};
    // The task destructor releases the typefind reference taken when the task is scheduled.
    EXPECT_CALL(*m_gstWrapper, gstObjectUnref(&typefind));
    auto task = m_sut.createUpdatePlaybackGroup(m_context, m_gstPlayer, &typefind, nullptr);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::UpdatePlaybackGroup &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreatePing)
{
    auto task = m_sut.createPing(std::make_unique<StrictMock<firebolt::rialto::server::HeartbeatHandlerMock>>());
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Ping &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateFlush)
{
    auto task = m_sut.createFlush(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::AUDIO, true, true);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::Flush &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetSourcePosition)
{
    auto task = m_sut.createSetSourcePosition(m_context, firebolt::rialto::MediaSourceType::AUDIO, 0, false, 2.0, 324);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetSourcePosition &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateProcessAudioGap)
{
    auto task = m_sut.createProcessAudioGap(m_context, 0, 0, 0, false);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::ProcessAudioGap &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetImmediateOutput)
{
    auto task = m_sut.createSetImmediateOutput(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::AUDIO, true);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetImmediateOutput &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetReportDecodeErrors)
{
    auto task = m_sut.createSetReportDecodeErrors(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::VIDEO, true);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetReportDecodeErrors &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetBatchDecryption)
{
    auto task = m_sut.createSetBatchDecryption(m_context, true);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetBatchDecryption &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetZorder)
{
    auto task = m_sut.createSetZorder(m_context, m_gstPlayer, firebolt::rialto::MediaSourceType::VIDEO, 0.5f);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetZorder &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetTextTrackIdentifier)
{
    auto task = m_sut.createSetTextTrackIdentifier(m_context, "");
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetTextTrackIdentifier &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateRenderFrame)
{
    auto task = m_sut.createRenderFrame(m_context, m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::RenderFrame &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetBufferingLimit)
{
    auto task = m_sut.createSetBufferingLimit(m_context, m_gstPlayer, 0);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetBufferingLimit &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSetUseBuffering)
{
    auto task = m_sut.createSetUseBuffering(m_context, m_gstPlayer, true);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SetUseBuffering &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSwitchSource)
{
    std::unique_ptr<firebolt::rialto::IMediaPipeline::MediaSource> source =
        std::make_unique<firebolt::rialto::IMediaPipeline::MediaSourceVideo>("video/mpeg");
    auto task = m_sut.createSwitchSource(m_gstPlayer, source);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SwitchSource &>(*task));
}

TEST_F(GenericPlayerTaskFactoryTest, ShouldCreateSynchroniseSubtitleClock)
{
    auto task = m_sut.createSynchroniseSubtitleClock(m_context, m_gstPlayer);
    EXPECT_NE(task, nullptr);
    EXPECT_NO_THROW(dynamic_cast<firebolt::rialto::server::tasks::generic::SynchroniseSubtitleClock &>(*task));
}
