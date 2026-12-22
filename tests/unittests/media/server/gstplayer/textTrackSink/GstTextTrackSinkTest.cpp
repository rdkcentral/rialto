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

#include "GstTextTrackSinkFactory.h"
#include "IFactoryAccessor.h"
#include "TextTrackPluginWrapperFactoryMock.h"
#include "TextTrackPluginWrapperMock.h"
#include "TextTrackWrapperMock.h"
#include "ThunderWrapperFactoryMock.h"
#include "ThunderWrapperMock.h"
#include <chrono>
#include <future>
#include <gst/base/gstbasesink.h>
#include <gst/gst.h>
#include <gtest/gtest.h>
#include <memory>
#include <thread>
#include <utility>

using namespace firebolt::rialto::server;
using namespace firebolt::rialto::wrappers;
using testing::_;
using testing::Invoke;
using testing::Return;
using testing::StrictMock;

namespace
{
struct BlockingMapState
{
    std::promise<void> mapStarted;
    std::shared_future<void> continueMap;
};

struct BlockingAllocator
{
    GstAllocator parent;
    BlockingMapState *state;
};

struct BlockingAllocatorClass
{
    GstAllocatorClass parentClass;
};

struct BlockingMemory
{
    GstMemory memory;
    BlockingMapState *state;
    guint8 *data;
};

struct GstElementUnref
{
    void operator()(GstElement *element) const
    {
        if (element)
        {
            gst_object_unref(element);
        }
    }
};

G_DEFINE_TYPE(BlockingAllocator, blocking_allocator, GST_TYPE_ALLOCATOR)

GstMemory *blockingAllocatorAlloc(GstAllocator *allocator, gsize size, GstAllocationParams *params)
{
    auto *blockingAllocator = reinterpret_cast<BlockingAllocator *>(allocator);
    auto *memory = new BlockingMemory{};
    memory->state = blockingAllocator->state;
    memory->data = static_cast<guint8 *>(g_malloc0(size));
    gst_memory_init(&memory->memory, GST_MEMORY_FLAG_NO_SHARE, allocator, nullptr, size, params->align, 0, size);
    return &memory->memory;
}

void blockingAllocatorFree(GstAllocator *, GstMemory *memory)
{
    auto *blockingMemory = reinterpret_cast<BlockingMemory *>(memory);
    g_free(blockingMemory->data);
    delete blockingMemory;
}

gpointer blockingMemoryMap(GstMemory *memory, gsize, GstMapFlags)
{
    auto *blockingMemory = reinterpret_cast<BlockingMemory *>(memory);
    blockingMemory->state->mapStarted.set_value();
    blockingMemory->state->continueMap.wait();
    return blockingMemory->data;
}

void blockingMemoryUnmap(GstMemory *) {}

void blocking_allocator_class_init(BlockingAllocatorClass *klass) // NOLINT(build/function_format)
{
    auto *allocatorClass = GST_ALLOCATOR_CLASS(klass);
    allocatorClass->alloc = blockingAllocatorAlloc;
    allocatorClass->free = blockingAllocatorFree;
}

void blocking_allocator_init(BlockingAllocator *allocator) // NOLINT(build/function_format)
{
    GST_ALLOCATOR(allocator)->mem_type = "BlockingMap";
    GST_ALLOCATOR(allocator)->mem_map = blockingMemoryMap;
    GST_ALLOCATOR(allocator)->mem_unmap = blockingMemoryUnmap;
    GST_OBJECT_FLAG_SET(allocator, GST_ALLOCATOR_FLAG_CUSTOM_ALLOC);
}

constexpr std::uint32_t kSessionId{1};
constexpr std::uint32_t kNoError{0};
constexpr std::chrono::milliseconds kWaitTimeout{1000};

struct GstTextTrackSinkMocks
{
    std::shared_ptr<StrictMock<TextTrackPluginWrapperFactoryMock>> textTrackPluginWrapperFactory{
        std::make_shared<StrictMock<TextTrackPluginWrapperFactoryMock>>()};
    std::shared_ptr<StrictMock<TextTrackPluginWrapperMock>> textTrackPluginWrapper{
        std::make_shared<StrictMock<TextTrackPluginWrapperMock>>()};
    std::shared_ptr<StrictMock<TextTrackWrapperMock>> textTrackWrapper{
        std::make_shared<StrictMock<TextTrackWrapperMock>>()};
    std::shared_ptr<StrictMock<ThunderWrapperFactoryMock>> thunderWrapperFactory{
        std::make_shared<StrictMock<ThunderWrapperFactoryMock>>()};
    std::shared_ptr<StrictMock<ThunderWrapperMock>> thunderWrapper{std::make_shared<StrictMock<ThunderWrapperMock>>()};
};

GstTextTrackSinkMocks &getGstTextTrackSinkMocks()
{
    static GstTextTrackSinkMocks mocks;
    return mocks;
}
} // namespace

class GstTextTrackSinkTest : public testing::Test
{
protected:
    void SetUp() override
    {
        const auto &mocks = getGstTextTrackSinkMocks();
        m_textTrackPluginWrapperFactory = mocks.textTrackPluginWrapperFactory;
        m_textTrackPluginWrapper = mocks.textTrackPluginWrapper;
        m_textTrackWrapper = mocks.textTrackWrapper;
        m_thunderWrapperFactory = mocks.thunderWrapperFactory;
        m_thunderWrapper = mocks.thunderWrapper;

        EXPECT_CALL(*m_textTrackPluginWrapperFactory, getTextTrackPluginWrapper())
            .Times(testing::AtMost(1))
            .WillRepeatedly(Return(m_textTrackPluginWrapper));
        EXPECT_CALL(*m_textTrackPluginWrapper, open()).WillRepeatedly(Return(kNoError));
        EXPECT_CALL(*m_textTrackPluginWrapper, isOperational()).WillRepeatedly(Return(true));
        EXPECT_CALL(*m_textTrackPluginWrapper, interface()).WillRepeatedly(Return(m_textTrackWrapper));
        EXPECT_CALL(*m_thunderWrapperFactory, getThunderWrapper())
            .Times(testing::AtMost(1))
            .WillRepeatedly(Return(m_thunderWrapper));
        EXPECT_CALL(*m_thunderWrapper, isSuccessful(kNoError)).WillRepeatedly(Return(true));
        EXPECT_CALL(*m_textTrackWrapper, openSession(_, _))
            .WillOnce(Invoke(
                [](const std::string &, std::uint32_t &sessionId)
                {
                    sessionId = kSessionId;
                    return kNoError;
                }));
        IFactoryAccessor::instance().textTrackPluginWrapperFactory() = m_textTrackPluginWrapperFactory;
        IFactoryAccessor::instance().thunderWrapperFactory() = m_thunderWrapperFactory;

        auto factory = GstTextTrackSinkFactory::createFactory();
        ASSERT_TRUE(factory);
        m_sink = factory->createGstTextTrackSink();
        ASSERT_NE(m_sink, nullptr);
        ASSERT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->start(GST_BASE_SINK(m_sink)));
    }

    void TearDown() override
    {
        if (m_sink)
        {
            gst_object_unref(m_sink);
        }
        EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(m_textTrackWrapper.get()));
        EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(m_textTrackPluginWrapper.get()));
        EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(m_thunderWrapper.get()));
        EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(m_textTrackPluginWrapperFactory.get()));
        EXPECT_TRUE(testing::Mock::VerifyAndClearExpectations(m_thunderWrapperFactory.get()));
        IFactoryAccessor::instance().textTrackPluginWrapperFactory() = nullptr;
        IFactoryAccessor::instance().thunderWrapperFactory() = nullptr;
    }

    std::shared_ptr<StrictMock<TextTrackPluginWrapperFactoryMock>> m_textTrackPluginWrapperFactory;
    std::shared_ptr<StrictMock<TextTrackPluginWrapperMock>> m_textTrackPluginWrapper;
    std::shared_ptr<StrictMock<TextTrackWrapperMock>> m_textTrackWrapper;
    std::shared_ptr<StrictMock<ThunderWrapperFactoryMock>> m_thunderWrapperFactory;
    std::shared_ptr<StrictMock<ThunderWrapperMock>> m_thunderWrapper;
    GstElement *m_sink{nullptr};
};

TEST_F(GstTextTrackSinkTest, serializesDecoderUpdateWithClosedCaptionConfigurationAndClosesOutsideStateLock)
{
    EXPECT_CALL(*m_textTrackWrapper, unmuteSession(kSessionId)).Times(2).WillRepeatedly(Return(kNoError));
    std::uint8_t initialDecoder{};
    std::uint8_t updatedDecoder{};
    const std::string initialDecoderId = std::to_string(reinterpret_cast<std::uintptr_t>(&initialDecoder));
    const std::string updatedDecoderId = std::to_string(reinterpret_cast<std::uintptr_t>(&updatedDecoder));
    g_object_set(m_sink, "video-decoder", &initialDecoder, nullptr);

    std::promise<void> selectionStarted;
    std::promise<void> continueSelection;
    auto continueSelectionFuture = continueSelection.get_future().share();
    testing::Sequence captionConfiguration;
    EXPECT_CALL(*m_textTrackWrapper, setSessionClosedCaptionsService(kSessionId, "CC1"))
        .InSequence(captionConfiguration)
        .WillOnce(Invoke(
            [&](std::uint32_t, const std::string &)
            {
                selectionStarted.set_value();
                continueSelectionFuture.wait();
                return kNoError;
            }));
    EXPECT_CALL(*m_textTrackWrapper, associateVideoDecoder(kSessionId, initialDecoderId))
        .InSequence(captionConfiguration)
        .WillOnce(Return(kNoError));
    EXPECT_CALL(*m_textTrackWrapper, associateVideoDecoder(kSessionId, updatedDecoderId))
        .InSequence(captionConfiguration)
        .WillOnce(Return(kNoError));

    GstCaps *caps = gst_caps_from_string("subtitle/x-subtitle-cc");
    ASSERT_NE(caps, nullptr);
    gboolean capsResult{FALSE};
    std::thread capsThread{[&] { capsResult = GST_BASE_SINK_GET_CLASS(m_sink)->set_caps(GST_BASE_SINK(m_sink), caps); }};

    auto selectionStartedFuture = selectionStarted.get_future();
    const bool selectionWasStarted = selectionStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;

    std::thread decoderSetter;
    std::promise<void> decoderSetterDone;
    std::future<void> decoderSetterDoneFuture;
    if (selectionWasStarted)
    {
        decoderSetterDoneFuture = decoderSetterDone.get_future();
        decoderSetter = std::thread{[&]
                                    {
                                        g_object_set(m_sink, "video-decoder", &updatedDecoder, nullptr);
                                        decoderSetterDone.set_value();
                                    }};
        EXPECT_EQ(decoderSetterDoneFuture.wait_for(std::chrono::milliseconds{100}), std::future_status::timeout);
    }
    continueSelection.set_value();
    capsThread.join();
    if (decoderSetter.joinable())
    {
        decoderSetter.join();
    }
    gst_caps_unref(caps);
    ASSERT_TRUE(selectionWasStarted);
    ASSERT_TRUE(capsResult);

    std::promise<void> initialPositionStarted;
    std::promise<void> continueInitialPosition;
    auto continueInitialPositionFuture = continueInitialPosition.get_future().share();
    testing::Sequence positionUpdates;
    EXPECT_CALL(*m_textTrackWrapper, sendSessionTimestamp(kSessionId, 1000))
        .InSequence(positionUpdates)
        .WillOnce(Invoke(
            [&](std::uint32_t, std::uint64_t)
            {
                initialPositionStarted.set_value();
                continueInitialPositionFuture.wait();
                return kNoError;
            }));
    EXPECT_CALL(*m_textTrackWrapper, sendSessionTimestamp(kSessionId, 1020))
        .InSequence(positionUpdates)
        .WillOnce(Return(kNoError));

    std::promise<void> positionSetterDone;
    auto positionSetterDoneFuture = positionSetterDone.get_future();
    std::thread positionSetter{[&]
                               {
                                   g_object_set(m_sink, "position", static_cast<guint64>(1000 * GST_MSECOND), nullptr);
                                   positionSetterDone.set_value();
                               }};
    auto initialPositionStartedFuture = initialPositionStarted.get_future();
    const bool firstPositionStarted = initialPositionStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;

    std::thread offsetSetter;
    std::promise<void> offsetSetterStarted;
    std::promise<void> offsetSetterDone;
    std::future<void> offsetSetterDoneFuture;
    bool offsetSetterWasBlocked{false};
    if (firstPositionStarted)
    {
        offsetSetterDoneFuture = offsetSetterDone.get_future();
        offsetSetter = std::thread{[&]
                                   {
                                       offsetSetterStarted.set_value();
                                       g_object_set(m_sink, "offset", static_cast<guint64>(20 * GST_MSECOND), nullptr);
                                       offsetSetterDone.set_value();
                                   }};
        offsetSetterStarted.get_future().wait();
        offsetSetterWasBlocked = offsetSetterDoneFuture.wait_for(std::chrono::milliseconds{100}) ==
                                 std::future_status::timeout;
    }
    continueInitialPosition.set_value();
    positionSetter.join();
    if (offsetSetter.joinable())
    {
        offsetSetter.join();
    }
    EXPECT_TRUE(firstPositionStarted);
    EXPECT_TRUE(offsetSetterWasBlocked);
    EXPECT_EQ(positionSetterDoneFuture.wait_for(kWaitTimeout), std::future_status::ready);

    GstCaps *webVttCaps = gst_caps_from_string("text/vtt");
    ASSERT_NE(webVttCaps, nullptr);
    EXPECT_CALL(*m_textTrackWrapper, setSessionWebVTTSelection(kSessionId)).WillOnce(Return(kNoError));
    ASSERT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->set_caps(GST_BASE_SINK(m_sink), webVttCaps));
    gst_caps_unref(webVttCaps);

    std::promise<void> sendStarted;
    std::promise<void> continueSend;
    auto continueSendFuture = continueSend.get_future().share();
    EXPECT_CALL(*m_textTrackWrapper, sendSessionData(_, _, _, _))
        .WillOnce(Invoke(
            [&](std::uint32_t, ITextTrackWrapper::DataType, std::int64_t, const std::string &)
            {
                sendStarted.set_value();
                continueSendFuture.wait();
                return kNoError;
            }));

    GstBuffer *buffer = gst_buffer_new_allocate(nullptr, 1, nullptr);
    ASSERT_NE(buffer, nullptr);
    GstFlowReturn renderResult{GST_FLOW_ERROR};
    std::thread renderThread{[&]
                             { renderResult = GST_BASE_SINK_GET_CLASS(m_sink)->render(GST_BASE_SINK(m_sink), buffer); }};
    auto sendStartedFuture = sendStarted.get_future();
    const bool sendWasStarted = sendStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;

    std::promise<void> closeStarted;
    std::promise<void> continueClose;
    auto continueCloseFuture = continueClose.get_future().share();
    EXPECT_CALL(*m_textTrackWrapper, closeSession(kSessionId))
        .WillOnce(Invoke(
            [&](std::uint32_t)
            {
                closeStarted.set_value();
                continueCloseFuture.wait();
                return kNoError;
            }));

    gboolean stopResult{FALSE};
    std::promise<void> stopDone;
    auto stopDoneFuture = stopDone.get_future();
    std::thread stopThread{[&]
                           {
                               stopResult = GST_BASE_SINK_GET_CLASS(m_sink)->stop(GST_BASE_SINK(m_sink));
                               stopDone.set_value();
                           }};
    const bool stopWasCompleted = stopDoneFuture.wait_for(kWaitTimeout) == std::future_status::ready;
    auto closeStartedFuture = closeStarted.get_future();
    const bool closeWasDeferred = closeStartedFuture.wait_for(std::chrono::milliseconds{100}) ==
                                  std::future_status::timeout;

    continueSend.set_value();
    const bool closeWasStarted = closeStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;

    std::promise<void> propertySetterDone;
    auto propertySetterDoneFuture = propertySetterDone.get_future();
    std::thread propertySetter{[&]
                               {
                                   g_object_set(m_sink, "mute", TRUE, nullptr);
                                   propertySetterDone.set_value();
                               }};
    EXPECT_EQ(propertySetterDoneFuture.wait_for(kWaitTimeout), std::future_status::ready);
    continueClose.set_value();
    propertySetter.join();
    renderThread.join();
    stopThread.join();
    gst_buffer_unref(buffer);

    EXPECT_TRUE(sendWasStarted);
    EXPECT_TRUE(stopWasCompleted);
    EXPECT_TRUE(stopResult);
    EXPECT_TRUE(closeWasDeferred);
    EXPECT_TRUE(closeWasStarted);
    EXPECT_EQ(renderResult, GST_FLOW_OK);
}

TEST_F(GstTextTrackSinkTest, serializesFlushWithInFlightRender)
{
    EXPECT_CALL(*m_textTrackWrapper, unmuteSession(kSessionId)).Times(2).WillRepeatedly(Return(kNoError));
    GstCaps *webVttCaps = gst_caps_from_string("text/vtt");
    ASSERT_NE(webVttCaps, nullptr);
    EXPECT_CALL(*m_textTrackWrapper, setSessionWebVTTSelection(kSessionId)).Times(2).WillRepeatedly(Return(kNoError));
    ASSERT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->set_caps(GST_BASE_SINK(m_sink), webVttCaps));
    gst_caps_unref(webVttCaps);

    std::promise<void> sendStarted;
    std::promise<void> continueSend;
    auto continueSendFuture = continueSend.get_future().share();
    EXPECT_CALL(*m_textTrackWrapper, sendSessionData(_, _, _, _))
        .WillOnce(Invoke(
            [&](std::uint32_t, ITextTrackWrapper::DataType, std::int64_t, const std::string &)
            {
                sendStarted.set_value();
                continueSendFuture.wait();
                return kNoError;
            }));

    GstBuffer *buffer = gst_buffer_new_allocate(nullptr, 1, nullptr);
    ASSERT_NE(buffer, nullptr);
    GstEvent *flushEvent = gst_event_new_flush_start();
    ASSERT_NE(flushEvent, nullptr);
    GstFlowReturn renderResult{GST_FLOW_ERROR};
    std::thread renderThread{[&]
                             { renderResult = GST_BASE_SINK_GET_CLASS(m_sink)->render(GST_BASE_SINK(m_sink), buffer); }};
    auto sendStartedFuture = sendStarted.get_future();
    const bool sendWasStarted = sendStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;

    std::promise<void> resetStarted;
    EXPECT_CALL(*m_textTrackWrapper, resetSession(kSessionId))
        .WillOnce(Invoke(
            [&](std::uint32_t)
            {
                resetStarted.set_value();
                return kNoError;
            }));

    gboolean flushResult{FALSE};
    std::promise<void> flushStarted;
    std::promise<void> flushDone;
    auto flushDoneFuture = flushDone.get_future();
    std::thread flushThread{[&]
                            {
                                flushStarted.set_value();
                                flushResult = GST_BASE_SINK_GET_CLASS(m_sink)->event(GST_BASE_SINK(m_sink), flushEvent);
                                flushDone.set_value();
                            }};

    auto resetStartedFuture = resetStarted.get_future();
    flushStarted.get_future().wait();
    const bool resetWasDeferred = resetStartedFuture.wait_for(std::chrono::milliseconds{100}) ==
                                  std::future_status::timeout;

    continueSend.set_value();
    const bool resetWasStarted = resetStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;
    const bool flushWasCompleted = flushDoneFuture.wait_for(kWaitTimeout) == std::future_status::ready;
    renderThread.join();
    flushThread.join();
    gst_buffer_unref(buffer);

    EXPECT_TRUE(sendWasStarted);
    EXPECT_TRUE(resetWasDeferred);
    EXPECT_TRUE(resetWasStarted);
    EXPECT_TRUE(flushWasCompleted);
    EXPECT_TRUE(flushResult);
    EXPECT_EQ(renderResult, GST_FLOW_OK);

    EXPECT_CALL(*m_textTrackWrapper, closeSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->stop(GST_BASE_SINK(m_sink)));
}

TEST_F(GstTextTrackSinkTest, dropsRenderThatResumesAfterFlush)
{
    EXPECT_CALL(*m_textTrackWrapper, unmuteSession(kSessionId)).Times(2).WillRepeatedly(Return(kNoError));
    GstCaps *webVttCaps = gst_caps_from_string("text/vtt");
    ASSERT_NE(webVttCaps, nullptr);
    EXPECT_CALL(*m_textTrackWrapper, setSessionWebVTTSelection(kSessionId)).Times(2).WillRepeatedly(Return(kNoError));
    ASSERT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->set_caps(GST_BASE_SINK(m_sink), webVttCaps));
    gst_caps_unref(webVttCaps);

    BlockingMapState mapState;
    std::promise<void> continueMap;
    mapState.continueMap = continueMap.get_future().share();
    auto *allocator = reinterpret_cast<BlockingAllocator *>(g_object_new(blocking_allocator_get_type(), nullptr));
    ASSERT_NE(allocator, nullptr);
    allocator->state = &mapState;
    GstMemory *memory = gst_allocator_alloc(GST_ALLOCATOR(allocator), 1, nullptr);
    gst_object_unref(allocator);
    ASSERT_NE(memory, nullptr);

    GstBuffer *buffer = gst_buffer_new();
    ASSERT_NE(buffer, nullptr);
    gst_buffer_append_memory(buffer, memory);
    EXPECT_CALL(*m_textTrackWrapper, resetSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_CALL(*m_textTrackWrapper, sendSessionData(_, _, _, _)).Times(0);

    GstFlowReturn renderResult{GST_FLOW_ERROR};
    std::thread renderThread{[&]
                             { renderResult = GST_BASE_SINK_GET_CLASS(m_sink)->render(GST_BASE_SINK(m_sink), buffer); }};
    auto mapStartedFuture = mapState.mapStarted.get_future();
    const bool mapWasStarted = mapStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;

    gboolean flushStartResult{FALSE};
    gboolean flushStopResult{FALSE};
    if (mapWasStarted)
    {
        flushStartResult = GST_BASE_SINK_GET_CLASS(m_sink)->event(GST_BASE_SINK(m_sink), gst_event_new_flush_start());
        flushStopResult = GST_BASE_SINK_GET_CLASS(m_sink)->event(GST_BASE_SINK(m_sink), gst_event_new_flush_stop(TRUE));
    }
    continueMap.set_value();
    renderThread.join();
    gst_buffer_unref(buffer);

    EXPECT_TRUE(mapWasStarted);
    EXPECT_TRUE(flushStartResult);
    EXPECT_TRUE(flushStopResult);
    EXPECT_EQ(renderResult, GST_FLOW_OK);

    EXPECT_CALL(*m_textTrackWrapper, sendSessionData(_, _, _, _)).WillOnce(Return(kNoError));
    GstBuffer *freshBuffer = gst_buffer_new_allocate(nullptr, 1, nullptr);
    ASSERT_NE(freshBuffer, nullptr);
    EXPECT_EQ(GST_BASE_SINK_GET_CLASS(m_sink)->render(GST_BASE_SINK(m_sink), freshBuffer), GST_FLOW_OK);
    gst_buffer_unref(freshBuffer);

    EXPECT_CALL(*m_textTrackWrapper, closeSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->stop(GST_BASE_SINK(m_sink)));
}

TEST_F(GstTextTrackSinkTest, clearsInterruptedFlushWhenSinkRestarts)
{
    EXPECT_CALL(*m_textTrackWrapper, resetSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->event(GST_BASE_SINK(m_sink), gst_event_new_flush_start()));

    EXPECT_CALL(*m_textTrackWrapper, closeSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->stop(GST_BASE_SINK(m_sink)));

    EXPECT_CALL(*m_textTrackWrapper, openSession(_, _))
        .WillOnce(Invoke(
            [](const std::string &, std::uint32_t &sessionId)
            {
                sessionId = kSessionId;
                return kNoError;
            }));
    EXPECT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->start(GST_BASE_SINK(m_sink)));

    EXPECT_CALL(*m_textTrackWrapper, unmuteSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_CALL(*m_textTrackWrapper, setSessionWebVTTSelection(kSessionId)).WillOnce(Return(kNoError));
    GstCaps *webVttCaps = gst_caps_from_string("text/vtt");
    ASSERT_NE(webVttCaps, nullptr);
    EXPECT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->set_caps(GST_BASE_SINK(m_sink), webVttCaps));
    gst_caps_unref(webVttCaps);

    EXPECT_CALL(*m_textTrackWrapper, sendSessionData(_, _, _, _)).WillOnce(Return(kNoError));
    GstBuffer *buffer = gst_buffer_new_allocate(nullptr, 1, nullptr);
    ASSERT_NE(buffer, nullptr);
    EXPECT_EQ(GST_BASE_SINK_GET_CLASS(m_sink)->render(GST_BASE_SINK(m_sink), buffer), GST_FLOW_OK);
    gst_buffer_unref(buffer);

    EXPECT_CALL(*m_textTrackWrapper, closeSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->stop(GST_BASE_SINK(m_sink)));
}

TEST_F(GstTextTrackSinkTest, pipelineShutdownWaitsForInFlightSessionCall)
{
    EXPECT_CALL(*m_textTrackWrapper, closeSession(kSessionId)).WillOnce(Return(kNoError));
    ASSERT_TRUE(GST_BASE_SINK_GET_CLASS(m_sink)->stop(GST_BASE_SINK(m_sink)));

    std::unique_ptr<GstElement, GstElementUnref> pipeline{gst_pipeline_new("text-track-test")};
    std::unique_ptr<GstElement, GstElementUnref> source{gst_element_factory_make("appsrc", "subtitle-source")};
    ASSERT_NE(pipeline, nullptr);
    ASSERT_NE(source, nullptr);

    GstCaps *caps = gst_caps_from_string("text/vtt");
    ASSERT_NE(caps, nullptr);
    g_object_set(source.get(), "caps", caps, "is-live", TRUE, nullptr);
    gst_caps_unref(caps);

    GstElement *sourceElement = source.get();
    ASSERT_TRUE(gst_bin_add(GST_BIN(pipeline.get()), sourceElement));
    source.release();
    gst_object_ref(m_sink);
    if (!gst_bin_add(GST_BIN(pipeline.get()), m_sink))
    {
        gst_object_unref(m_sink);
        FAIL() << "Failed to add text track sink to pipeline";
    }
    ASSERT_TRUE(gst_element_link(sourceElement, m_sink));

    EXPECT_CALL(*m_textTrackWrapper, openSession(_, _))
        .WillOnce(Invoke(
            [](const std::string &, std::uint32_t &sessionId)
            {
                sessionId = kSessionId;
                return kNoError;
            }));
    EXPECT_CALL(*m_textTrackWrapper, unmuteSession(kSessionId)).Times(testing::AtLeast(1)).WillRepeatedly(Return(kNoError));
    EXPECT_CALL(*m_textTrackWrapper, setSessionWebVTTSelection(kSessionId))
        .Times(testing::AtLeast(1))
        .WillRepeatedly(Return(kNoError));
    EXPECT_CALL(*m_textTrackWrapper, resetSession(kSessionId)).Times(testing::AtMost(1)).WillRepeatedly(Return(kNoError));
    EXPECT_CALL(*m_textTrackWrapper, resumeSession(kSessionId)).WillOnce(Return(kNoError));
    EXPECT_CALL(*m_textTrackWrapper, pauseSession(kSessionId)).WillOnce(Return(kNoError));

    std::promise<void> sendStarted;
    std::promise<void> continueSend;
    auto continueSendFuture = continueSend.get_future().share();
    EXPECT_CALL(*m_textTrackWrapper, sendSessionData(_, _, _, _))
        .WillOnce(Invoke(
            [&](std::uint32_t, ITextTrackWrapper::DataType, std::int64_t, const std::string &)
            {
                sendStarted.set_value();
                continueSendFuture.wait();
                return kNoError;
            }));
    EXPECT_CALL(*m_textTrackWrapper, closeSession(kSessionId)).WillOnce(Return(kNoError));

    ASSERT_NE(gst_element_set_state(pipeline.get(), GST_STATE_PLAYING), GST_STATE_CHANGE_FAILURE);

    GstBuffer *buffer = gst_buffer_new_allocate(nullptr, 1, nullptr);
    ASSERT_NE(buffer, nullptr);
    GstFlowReturn pushResult{GST_FLOW_ERROR};
    g_signal_emit_by_name(sourceElement, "push-buffer", buffer, &pushResult);
    gst_buffer_unref(buffer);
    ASSERT_EQ(pushResult, GST_FLOW_OK);

    auto sendStartedFuture = sendStarted.get_future();
    const bool sendWasStarted = sendStartedFuture.wait_for(kWaitTimeout) == std::future_status::ready;

    std::promise<GstStateChangeReturn> stateChangeDone;
    auto stateChangeDoneFuture = stateChangeDone.get_future();
    std::thread stateChangeThread{[&]
                                  { stateChangeDone.set_value(gst_element_set_state(pipeline.get(), GST_STATE_NULL)); }};
    const bool shutdownWaitedForRender = stateChangeDoneFuture.wait_for(std::chrono::milliseconds{100}) ==
                                         std::future_status::timeout;
    continueSend.set_value();
    const bool shutdownCompleted = stateChangeDoneFuture.wait_for(kWaitTimeout) == std::future_status::ready;
    GstStateChangeReturn stateChangeResult{GST_STATE_CHANGE_FAILURE};
    if (shutdownCompleted)
    {
        stateChangeResult = stateChangeDoneFuture.get();
    }
    stateChangeThread.join();

    EXPECT_TRUE(sendWasStarted);
    EXPECT_TRUE(shutdownWaitedForRender);
    EXPECT_TRUE(shutdownCompleted);
    EXPECT_NE(stateChangeResult, GST_STATE_CHANGE_FAILURE);
}
