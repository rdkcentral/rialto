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

#include "tasks/generic/HandleBusMessage.h"
#include "FlushWatcherMock.h"
#include "GenericPlayerContext.h"
#include "GlibWrapperMock.h"
#include "GstGenericPlayerClientMock.h"
#include "GstGenericPlayerPrivateMock.h"
#include "GstProfilerMock.h"
#include "GstWrapperMock.h"
#include "Matchers.h"
#include <gst/gst.h>
#include <gtest/gtest.h>

using testing::_;
using testing::DoAll;
using testing::Return;
using testing::SetArgPointee;
using ::testing::StrEq;
using testing::StrictMock;

namespace
{
constexpr bool kNoFlushOngoing{false};
} // namespace

MATCHER_P2(QosInfoMatcher, expectedProcessed, expectedSropped, "")
{
    return ((expectedProcessed == arg.processed) && (expectedSropped == arg.dropped));
}

class HandleBusMessageTest : public testing::Test
{
protected:
    firebolt::rialto::server::GenericPlayerContext m_context;
    StrictMock<firebolt::rialto::server::GstGenericPlayerPrivateMock> m_gstPlayer;
    StrictMock<firebolt::rialto::server::GstGenericPlayerClientMock> m_gstPlayerClient;
    std::shared_ptr<firebolt::rialto::wrappers::GstWrapperMock> m_gstWrapper{
        std::make_shared<StrictMock<firebolt::rialto::wrappers::GstWrapperMock>>()};
    std::shared_ptr<firebolt::rialto::wrappers::GlibWrapperMock> m_glibWrapper{
        std::make_shared<StrictMock<firebolt::rialto::wrappers::GlibWrapperMock>>()};
    StrictMock<firebolt::rialto::server::FlushWatcherMock> m_flushWatcherMock;
    std::unique_ptr<::testing::NiceMock<firebolt::rialto::server::GstProfilerMock>> m_gstProfilerMock{
        std::make_unique<::testing::NiceMock<firebolt::rialto::server::GstProfilerMock>>()};
    GstElement m_pipeline{};
    GstAppSrc m_audioSrc{};
    GstAppSrc m_videoSrc{};
    GstMessage m_message{};
    GError m_err{};
    gchar *m_debug{"Error message"};
    GstPad m_srcpad{};
    GstCaps m_caps{};
    GstStructure m_structure{};
    GstElement m_decryptorBase{};

    HandleBusMessageTest()
    {
        m_context.pipeline = &m_pipeline;
        m_context.streamInfo.emplace(firebolt::rialto::MediaSourceType::AUDIO, GST_ELEMENT(&m_audioSrc));
        m_context.streamInfo.emplace(firebolt::rialto::MediaSourceType::VIDEO, GST_ELEMENT(&m_videoSrc));
        m_context.gstProfiler = std::move(m_gstProfilerMock);
    }

    void expectFreeErrorMessage()
    {
        EXPECT_CALL(*m_glibWrapper, gFree(m_debug));
        EXPECT_CALL(*m_glibWrapper, gErrorFree(&m_err));
        EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    }
};

TEST_F(HandleBusMessageTest, shouldNotHandleMessageWithUnknownType)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleEosMessageForAnotherPipeline)
{
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_EOS;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleMessageEosWhenPipelineIsNull)
{
    m_context.pipeline = nullptr;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_EOS;
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleMessageEosWhenEosAlreadyNotified)
{
    m_context.eosNotified = true;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_EOS;
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayer, stopSubtitleClockResyncTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleEosMessageWhenFlushRequestedBeforeTaskCreation)
{
    constexpr bool kFlushOngoing{true};
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_EOS;
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillOnce(Return(kFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillOnce(Return(kFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    EXPECT_FALSE(m_context.eosNotified);
}

TEST_F(HandleBusMessageTest, shouldNotHandleEosMessageWhenFlushRequestedAfterTaskCreation)
{
    constexpr bool kFlushOngoing{true};
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_EOS;
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillOnce(Return(kNoFlushOngoing)).WillOnce(Return(kFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillOnce(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    EXPECT_FALSE(m_context.eosNotified);
}

TEST_F(HandleBusMessageTest, shouldHandleEosMessage)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_EOS;
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayer, stopSubtitleClockResyncTimer());
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::END_OF_STREAM));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    EXPECT_TRUE(m_context.eosNotified);
}

TEST_F(HandleBusMessageTest, shouldNotHandleStateChangedMessageForAnotherPipeline)
{
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleMessageStateChangedWhenPipelineIsNull)
{
    m_context.pipeline = nullptr;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleStateChangedMessageWhenGstPlayerClientIsNull)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_NULL;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Null"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,         m_gstPlayer,   nullptr,
                                                                    m_gstWrapper,      m_glibWrapper, &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleStateChangedToNullMessage)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_NULL;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Null"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::STOPPED));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleStateChangedToPausedMessage)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PAUSED;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Paused"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::PAUSED));
    EXPECT_CALL(m_gstPlayer, stopPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayer, startNotifyPlaybackInfoTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleStateChangedToPausedMessageWhenSyncFlushIsOngoing)
{
    constexpr bool kFlushOngoing{true};

    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PAUSED;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Paused"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::PAUSED));
    EXPECT_CALL(m_gstPlayer, stopPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayer, startNotifyPlaybackInfoTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldSkipHandlingStateChangedToPausedMessageWhenAsyncFlushWasQueuedBeforeHandleBusMessage)
{
    constexpr bool kFlushOngoing{true};

    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PAUSED;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Paused"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, stopPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayer, startNotifyPlaybackInfoTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillOnce(Return(kFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillOnce(Return(kFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldSkipHandlingStateChangedToPausedMessageWhenAsyncFlushWasQueuedAfterHandleBusMessage)
{
    constexpr bool kFlushOngoing{true};

    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PAUSED;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Paused"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, stopPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayer, startNotifyPlaybackInfoTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillOnce(Return(kFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillOnce(Return(kNoFlushOngoing)).WillOnce(Return(kFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleStateChangedToPausedAndPendingPausedMessage)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_PAUSED;
    GstState newState = GST_STATE_PAUSED;
    GstState pending = GST_STATE_PAUSED;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(GST_STATE_PAUSED)).WillRepeatedly(Return("Paused"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, stopPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayer, startNotifyPlaybackInfoTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleStateChangedToPlayingMessage)
{
    m_context.isPlaying = false;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PLAYING;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, startPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::PLAYING));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    EXPECT_TRUE(m_context.isPlaying);
}

TEST_F(HandleBusMessageTest, shouldHandleStateChangedToPlayingMessageWhenSyncFlushIsOngoing)
{
    constexpr bool kIsFlushOngoing{true};

    m_context.isPlaying = false;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PLAYING;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, startPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::PLAYING));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kIsFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    EXPECT_TRUE(m_context.isPlaying);
}

TEST_F(HandleBusMessageTest, shouldSkipHandlingStateChangedToPlayingMessageWhenAsyncFlushIsQueuedBeforeHandleBusMessage)
{
    constexpr bool kIsFlushOngoing{true};

    m_context.isPlaying = false;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PLAYING;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillOnce(Return(kIsFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillOnce(Return(kIsFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldSkipHandlingStateChangedToPlayingMessageWhenAsyncFlushIsQueuedAfterHandleBusMessage)
{
    constexpr bool kIsFlushOngoing{true};

    m_context.isPlaying = false;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PLAYING;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillOnce(Return(kIsFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillOnce(Return(kNoFlushOngoing)).WillOnce(Return(kIsFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleStateChangedToPlayingMessageAndSetPendingPlaybackRate)
{
    m_context.pendingPlaybackRate = 1.25;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PLAYING;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, startPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::PLAYING));
    EXPECT_CALL(m_gstPlayer, setPendingPlaybackRate());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleQosMessageForUnsupportedFormat)
{
    GstObject src{};
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_QOS;
    GST_MESSAGE_SRC(&m_message) = &src;

    guint64 dropped = 2u;
    guint64 processed = 5u;
    GstFormat format = GST_FORMAT_UNDEFINED;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseQos(&m_message, _, _, _, _, _));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseQosStats(&m_message, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(format), SetArgPointee<2>(processed), SetArgPointee<3>(dropped)));
    EXPECT_CALL(*m_gstWrapper, gstFormatGetName(format)).WillOnce(Return("Undefined"));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldNotHandleQosMessageForUnknownSourceType)
{
    GstObject src{};
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_QOS;
    GST_MESSAGE_SRC(&m_message) = &src;

    guint64 dropped = 2u;
    guint64 processed = 5u;
    GstFormat format = GST_FORMAT_BUFFERS;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseQos(&m_message, _, _, _, _, _));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseQosStats(&m_message, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(format), SetArgPointee<2>(processed), SetArgPointee<3>(dropped)));
    EXPECT_CALL(*m_gstWrapper, gstElementClassGetMetadata(GST_ELEMENT_GET_CLASS(GST_MESSAGE_SRC(&m_message)),
                                                          StrEq(GST_ELEMENT_METADATA_KLASS)))
        .WillOnce(Return("Unknown"));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleQosMessageForVideo)
{
    GstObject src{};
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_QOS;
    GST_MESSAGE_SRC(&m_message) = &src;

    guint64 dropped = 2u;
    guint64 processed = 5u;
    GstFormat format = GST_FORMAT_BUFFERS;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseQos(&m_message, _, _, _, _, _));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseQosStats(&m_message, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(format), SetArgPointee<2>(processed), SetArgPointee<3>(dropped)));
    EXPECT_CALL(*m_gstWrapper, gstElementClassGetMetadata(GST_ELEMENT_GET_CLASS(GST_MESSAGE_SRC(&m_message)),
                                                          StrEq(GST_ELEMENT_METADATA_KLASS)))
        .WillOnce(Return("Video"));
    EXPECT_CALL(m_gstPlayerClient,
                notifyQos(firebolt::rialto::MediaSourceType::VIDEO, QosInfoMatcher(processed, dropped)));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

TEST_F(HandleBusMessageTest, shouldHandleQosMessageForAudio)
{
    GstObject src{};
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_QOS;
    GST_MESSAGE_SRC(&m_message) = &src;

    guint64 dropped = 2u;
    guint64 processed = 5u;
    GstFormat format = GST_FORMAT_DEFAULT;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseQos(&m_message, _, _, _, _, _));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseQosStats(&m_message, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(format), SetArgPointee<2>(processed), SetArgPointee<3>(dropped)));
    EXPECT_CALL(*m_gstWrapper, gstElementClassGetMetadata(GST_ELEMENT_GET_CLASS(GST_MESSAGE_SRC(&m_message)),
                                                          StrEq(GST_ELEMENT_METADATA_KLASS)))
        .WillOnce(Return("Audio"));
    EXPECT_CALL(m_gstPlayerClient,
                notifyQos(firebolt::rialto::MediaSourceType::AUDIO, QosInfoMatcher(processed, dropped)));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage notifies FAILURE for none stream errors.
 */
TEST_F(HandleBusMessageTest, shouldHandleErrorMessageNoEos)
{
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_ERROR;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT_CAST(&m_videoSrc);
    m_err.domain = GST_CORE_ERROR;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseError(&m_message, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::FAILURE));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage notifies FAILURE for none stream errors even when sources are EOS.
 */
TEST_F(HandleBusMessageTest, shouldHandleErrorMessageWhenEosAllSources)
{
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_ERROR;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT_CAST(&m_videoSrc);
    m_err.domain = GST_CORE_ERROR;

    m_context.endOfStreamInfo.emplace(firebolt::rialto::MediaSourceType::AUDIO, firebolt::rialto::server::EosState::SET);
    m_context.endOfStreamInfo.emplace(firebolt::rialto::MediaSourceType::VIDEO, firebolt::rialto::server::EosState::SET);
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseError(&m_message, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::FAILURE));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage notifies FAILURE for a stream error when no sources are EOS.
 */
TEST_F(HandleBusMessageTest, shouldHandleStreamErrorMessageNoEos)
{
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_ERROR;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT_CAST(&m_videoSrc);
    m_err.domain = GST_STREAM_ERROR;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseError(&m_message, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::FAILURE));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage notifies FAILURE for a stream error when not all sources are EOS.
 */
TEST_F(HandleBusMessageTest, shouldHandleStreamErrorMessageWhenEosSingleSource)
{
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_ERROR;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT_CAST(&m_videoSrc);
    m_err.domain = GST_STREAM_ERROR;

    m_context.endOfStreamInfo.emplace(firebolt::rialto::MediaSourceType::AUDIO, firebolt::rialto::server::EosState::SET);
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseError(&m_message, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::FAILURE));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage notifies END_OF_STREAM for a stream error when all sources are EOS.
 */
TEST_F(HandleBusMessageTest, shouldHandleStreamErrorMessageWhenEosAllSources)
{
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_ERROR;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT_CAST(&m_videoSrc);
    m_err.domain = GST_STREAM_ERROR;

    m_context.endOfStreamInfo.emplace(firebolt::rialto::MediaSourceType::AUDIO, firebolt::rialto::server::EosState::SET);
    m_context.endOfStreamInfo.emplace(firebolt::rialto::MediaSourceType::VIDEO, firebolt::rialto::server::EosState::SET);
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseError(&m_message, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayer, stopSubtitleClockResyncTimer());
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::END_OF_STREAM));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    EXPECT_TRUE(m_context.eosNotified);
}

/**
 * Test HandleBusMessage does not notifies END_OF_STREAM for a stream error when all sources are EOS but EOS has already
 * been notified.
 */
TEST_F(HandleBusMessageTest, shouldHandleStreamErrorMessageWhenEosAllSourcesAndEosAlreadyNotfied)
{
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_ERROR;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT_CAST(&m_videoSrc);
    m_err.domain = GST_STREAM_ERROR;

    m_context.endOfStreamInfo.emplace(firebolt::rialto::MediaSourceType::AUDIO, firebolt::rialto::server::EosState::SET);
    m_context.endOfStreamInfo.emplace(firebolt::rialto::MediaSourceType::VIDEO, firebolt::rialto::server::EosState::SET);
    m_context.eosNotified = true;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseError(&m_message, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayer, stopSubtitleClockResyncTimer());
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage notifies WARNING for decrypt errors while decrypting audio frames.
 */
TEST_F(HandleBusMessageTest, shouldHandleWarningMessageForAudioDecryption)
{
    // Set decryptor audio
    GstObject *decryptor = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(decryptor, "rialtodecryptoraudio_0");

    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_WARNING;
    GST_MESSAGE_SRC(&m_message) = decryptor;
    m_err.domain = GST_STREAM_ERROR;
    m_err.code = GST_STREAM_ERROR_DECRYPT;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseWarning(&m_message, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackError(firebolt::rialto::MediaSourceType::AUDIO,
                                                       firebolt::rialto::PlaybackError::DECRYPTION));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    g_object_unref(decryptor);
}

/**
 * Test HandleBusMessage notifies WARNING for decrypt errors while decrypting video frames.
 */
TEST_F(HandleBusMessageTest, shouldHandleWarningMessageForVideoDecryption)
{
    // Set decryptor video
    GstObject *decryptor = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(decryptor, "rialtodecryptorvideo_0");

    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_WARNING;
    GST_MESSAGE_SRC(&m_message) = decryptor;
    m_err.domain = GST_STREAM_ERROR;
    m_err.code = GST_STREAM_ERROR_DECRYPT;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseWarning(&m_message, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackError(firebolt::rialto::MediaSourceType::VIDEO,
                                                       firebolt::rialto::PlaybackError::DECRYPTION));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    g_object_unref(decryptor);
}

/**
 * Test HandleBusMessage ignores generic warnings.
 */
TEST_F(HandleBusMessageTest, shouldHandleWarningMessageGeneric)
{
    // Set decryptor generic
    GstObject *element = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(element, "rialtodecryptorvideo_0");

    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_WARNING;
    GST_MESSAGE_SRC(&m_message) = element;
    m_err.domain = GST_CORE_ERROR;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseWarning(&m_message, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    g_object_unref(element);
}

/**
 * Test HandleBusMessage ignores decrypt warnings from unknown sources.
 */
TEST_F(HandleBusMessageTest, shouldHandleWarningMessageForUnknownSrcTypeDecryption)
{
    // Set decryptor generic
    GstObject *element = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(element, "element_0");

    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_WARNING;
    GST_MESSAGE_SRC(&m_message) = element;
    m_err.domain = GST_STREAM_ERROR;
    m_err.code = GST_STREAM_ERROR_DECRYPT;
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstMessageParseWarning(&m_message, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(&m_err), SetArgPointee<2>(m_debug)));
    expectFreeErrorMessage();

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    g_object_unref(element);
}

/**
 * Test HandleBusMessage notifies output restriction cleared for HDCP recovery messages from video decryptors.
 */
TEST_F(HandleBusMessageTest, shouldHandleApplicationMessageForVideoOutputProtection)
{
    GstObject *decryptor = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(decryptor, "rialtodecryptorvideo_0");
    GstStructure *hdcpFailureStructure =
        gst_structure_new("HDCPProtectionFailure", "message", G_TYPE_STRING, "HDCP Output Protection Error", NULL);
    GstMessage *message = gst_message_new_application(decryptor, hdcpFailureStructure);

    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstStructureHasName(hdcpFailureStructure, StrEq("HDCPOutputRestricted")))
        .WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstStructureHasName(hdcpFailureStructure, StrEq("HDCPProtectionFailure")))
        .WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayerClient, notifyOutputRestrictionCleared(firebolt::rialto::MediaSourceType::VIDEO));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackError(_, _)).Times(0);
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(message));

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      message,
                                                                    m_flushWatcherMock};
    task.execute();

    gst_message_unref(message);
    g_object_unref(decryptor);
}

/**
 * Test HandleBusMessage notifies output restriction cleared for HDCP recovery messages from audio decryptors.
 */
TEST_F(HandleBusMessageTest, shouldHandleApplicationMessageForAudioOutputProtection)
{
    GstObject *decryptor = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(decryptor, "rialtodecryptoraudio_0");
    GstStructure *hdcpFailureStructure =
        gst_structure_new("HDCPProtectionFailure", "message", G_TYPE_STRING, "HDCP Output Protection Error", NULL);
    GstMessage *message = gst_message_new_application(decryptor, hdcpFailureStructure);

    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstStructureHasName(hdcpFailureStructure, StrEq("HDCPOutputRestricted")))
        .WillOnce(Return(false));
    EXPECT_CALL(*m_gstWrapper, gstStructureHasName(hdcpFailureStructure, StrEq("HDCPProtectionFailure")))
        .WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayerClient, notifyOutputRestrictionCleared(firebolt::rialto::MediaSourceType::AUDIO));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackError(_, _)).Times(0);
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(message));

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      message,
                                                                    m_flushWatcherMock};
    task.execute();

    gst_message_unref(message);
    g_object_unref(decryptor);
}

/**
 * Test HandleBusMessage notifies OUTPUT_PROTECTION for video HDCP restricted messages.
 */
TEST_F(HandleBusMessageTest, shouldNotifyOutputRestricted)
{
    GstObject *decryptor = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(decryptor, "rialtodecryptorvideo_0");
    GstStructure *restrictedStructure =
        gst_structure_new("HDCPOutputRestricted", "message", G_TYPE_STRING, "HDCP Output Restricted", NULL);
    GstMessage *message = gst_message_new_application(decryptor, restrictedStructure);

    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstStructureHasName(restrictedStructure, StrEq("HDCPOutputRestricted")))
        .WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackError(firebolt::rialto::MediaSourceType::VIDEO,
                                                       firebolt::rialto::PlaybackError::OUTPUT_PROTECTION));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(message));

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      message,
                                                                    m_flushWatcherMock};
    task.execute();

    gst_message_unref(message);
    g_object_unref(decryptor);
}

/**
 * Test HandleBusMessage notifies OUTPUT_PROTECTION for audio HDCP restricted messages.
 */
TEST_F(HandleBusMessageTest, shouldNotifyAudioOutputRestricted)
{
    GstObject *decryptor = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(decryptor, "rialtodecryptoraudio_0");
    GstStructure *restrictedStructure =
        gst_structure_new("HDCPOutputRestricted", "message", G_TYPE_STRING, "HDCP Output Restricted", NULL);
    GstMessage *message = gst_message_new_application(decryptor, restrictedStructure);

    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstStructureHasName(restrictedStructure, StrEq("HDCPOutputRestricted")))
        .WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackError(firebolt::rialto::MediaSourceType::AUDIO,
                                                       firebolt::rialto::PlaybackError::OUTPUT_PROTECTION));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(message));

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      message,
                                                                    m_flushWatcherMock};
    task.execute();

    gst_message_unref(message);
    g_object_unref(decryptor);
}

/**
 * Test HandleBusMessage ignores HDCP restricted messages from unknown sources.
 */
TEST_F(HandleBusMessageTest, shouldIgnoreOutputRestrictedFromUnknownSource)
{
    GstObject *element = GST_OBJECT_CAST(g_object_new(GST_TYPE_BIN, nullptr));
    gst_object_set_name(element, "rialtodecryptor_0");
    GstStructure *restrictedStructure =
        gst_structure_new("HDCPOutputRestricted", "message", G_TYPE_STRING, "HDCP Output Restricted", NULL);
    GstMessage *message = gst_message_new_application(element, restrictedStructure);

    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(*m_gstWrapper, gstStructureHasName(restrictedStructure, StrEq("HDCPOutputRestricted")))
        .WillOnce(Return(true));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackError(_, _)).Times(0);
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(message));

    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      message,
                                                                    m_flushWatcherMock};
    task.execute();

    gst_message_unref(message);
    g_object_unref(element);
}

/**
 * Test HandleBusMessage stops the subtitle clock resync timer when pipeline reaches READY
 * and a subtitle source is attached.
 */
TEST_F(HandleBusMessageTest, shouldStopSubtitleClockResyncTimerOnStateChangedToReady)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_PLAYING;
    GstState newState = GST_STATE_READY;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(true));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, stopNotifyPlaybackInfoTimer());
    EXPECT_CALL(m_gstPlayer, stopSubtitleClockResyncTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage stops the subtitle clock resync timer on PAUSED when a subtitle
 * source is attached.
 */
TEST_F(HandleBusMessageTest, shouldStopSubtitleClockResyncTimerOnStateChangedToPausedWithSubtitle)
{
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_PLAYING;
    GstState newState = GST_STATE_PAUSED;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(true));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Paused"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::PAUSED));
    EXPECT_CALL(m_gstPlayer, stopPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayer, startNotifyPlaybackInfoTimer());
    EXPECT_CALL(m_gstPlayer, stopSubtitleClockResyncTimer());
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();
}

/**
 * Test HandleBusMessage starts the subtitle clock resync timer on PLAYING when a subtitle
 * source is attached.
 */
TEST_F(HandleBusMessageTest, shouldStartSubtitleClockResyncTimerOnStateChangedToPlayingWithSubtitle)
{
    m_context.isPlaying = false;
    GST_MESSAGE_SRC(&m_message) = GST_OBJECT(&m_pipeline);
    GST_MESSAGE_TYPE(&m_message) = GST_MESSAGE_STATE_CHANGED;
    GstState oldState = GST_STATE_READY;
    GstState newState = GST_STATE_PLAYING;
    GstState pending = GST_STATE_VOID_PENDING;

    EXPECT_CALL(*m_gstWrapper, gstMessageParseStateChanged(&m_message, _, _, _))
        .WillRepeatedly(DoAll(SetArgPointee<1>(oldState), SetArgPointee<2>(newState), SetArgPointee<3>(pending)));
    EXPECT_CALL(m_gstPlayer, hasSourceType(firebolt::rialto::MediaSourceType::SUBTITLE)).WillOnce(Return(true));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(oldState)).Times(1).WillRepeatedly(Return("Ready"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(newState)).Times(1).WillRepeatedly(Return("Playing"));
    EXPECT_CALL(*m_gstWrapper, gstElementStateGetName(pending)).WillOnce(Return("Void"));
    EXPECT_CALL(*m_gstWrapper, gstDebugBinToDotFileWithTs(GST_BIN(&m_pipeline), _, _));
    EXPECT_CALL(m_gstPlayer, startPositionReportingAndCheckAudioUnderflowTimer());
    EXPECT_CALL(m_gstPlayer, startSubtitleClockResyncTimer());
    EXPECT_CALL(m_gstPlayerClient, notifyPlaybackState(firebolt::rialto::PlaybackState::PLAYING));
    EXPECT_CALL(*m_gstWrapper, gstMessageUnref(&m_message));
    EXPECT_CALL(m_flushWatcherMock, isFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    EXPECT_CALL(m_flushWatcherMock, isAsyncFlushOngoing()).WillRepeatedly(Return(kNoFlushOngoing));
    firebolt::rialto::server::tasks::generic::HandleBusMessage task{m_context,          m_gstPlayer,
                                                                    &m_gstPlayerClient, m_gstWrapper,
                                                                    m_glibWrapper,      &m_message,
                                                                    m_flushWatcherMock};
    task.execute();

    EXPECT_TRUE(m_context.isPlaying);
}
