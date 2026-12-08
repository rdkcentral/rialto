/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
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

#include "DecryptionServiceMock.h"
#include "GlibWrapperFactoryMock.h"
#include "GlibWrapperMock.h"
#include "GstBatchDecryptionFlags.h"
#include "GstBatchDecryptorPrivate.h"
#include "GstWrapperFactoryMock.h"
#include "GstWrapperMock.h"
#include <array>
#include <gtest/gtest.h>
#include <thread>
#include <vector>

using namespace firebolt::rialto;
using namespace firebolt::rialto::server;
using namespace firebolt::rialto::wrappers;

using ::testing::_;
using ::testing::InSequence;
using ::testing::Invoke;
using ::testing::Return;
using ::testing::SetArgPointee;
using ::testing::StrictMock;

namespace
{
/**
 * GstRialtoBatchDecryptorPrivate with mocked decryption, so that only the batching logic is tested.
 * Decryption itself is covered by RialtoServerDecryptorPrivateDecryptMultiTest.
 */
class GstRialtoBatchDecryptorPrivateTestable : public GstRialtoBatchDecryptorPrivate
{
public:
    using GstRialtoBatchDecryptorPrivate::DecryptResult;
    using GstRialtoBatchDecryptorPrivate::decryptWithRetries;
    using GstRialtoBatchDecryptorPrivate::GstRialtoBatchDecryptorPrivate;
    MOCK_METHOD(DecryptMultiResult, decryptMulti, (GstCaps * caps), (override));
};

const std::vector<uint8_t> kKeyId{};

constexpr size_t kBatchSize{GstRialtoBatchDecryptorPrivate::kMaxBatchSize};
constexpr size_t kNumOfBuffers{kBatchSize + 8};

std::vector<bool> noneDropped(size_t numOfBuffers)
{
    return std::vector<bool>(numOfBuffers, false);
}
} // namespace

class RialtoServerBatchDecryptorPrivateTest : public ::testing::Test
{
protected:
    std::shared_ptr<StrictMock<GstWrapperFactoryMock>> m_gstWrapperFactoryMock{
        std::make_shared<StrictMock<GstWrapperFactoryMock>>()};
    std::shared_ptr<StrictMock<GlibWrapperFactoryMock>> m_glibWrapperFactoryMock{
        std::make_shared<StrictMock<GlibWrapperFactoryMock>>()};
    std::shared_ptr<StrictMock<GstWrapperMock>> m_gstWrapperMock{std::make_shared<StrictMock<GstWrapperMock>>()};
    std::shared_ptr<StrictMock<GlibWrapperMock>> m_glibWrapperMock{std::make_shared<StrictMock<GlibWrapperMock>>()};
    StrictMock<DecryptionServiceMock> m_decryptionServiceMock;

    GstElement m_decryptorElement{};
    GstObject *m_parent{reinterpret_cast<GstObject *>(&m_decryptorElement)};
    GstPad m_srcPad{};
    GstPad m_sinkPad{};
    std::array<GstBuffer, kNumOfBuffers> m_buffers{};
    GstCaps m_caps{};
    GstEvent m_event{};

    std::unique_ptr<StrictMock<GstRialtoBatchDecryptorPrivateTestable>> m_sut;

    RialtoServerBatchDecryptorPrivateTest()
    {
        EXPECT_CALL(*m_gstWrapperFactoryMock, getGstWrapper()).WillOnce(Return(m_gstWrapperMock));
        EXPECT_CALL(*m_glibWrapperFactoryMock, getGlibWrapper()).WillOnce(Return(m_glibWrapperMock));

        m_sut = std::make_unique<StrictMock<GstRialtoBatchDecryptorPrivateTestable>>(&m_decryptorElement,
                                                                                     m_gstWrapperFactoryMock,
                                                                                     m_glibWrapperFactoryMock);
        m_sut->setSrcPad(&m_srcPad);
    }

    GstEvent *createEvent(GstEventType type)
    {
        m_event.type = type;
        return &m_event;
    }

    void markBatchEnd(size_t index) { GST_BUFFER_FLAG_SET(&m_buffers[index], kBatchEndBufferFlag); }

    void chainBuffers(size_t first, size_t count)
    {
        for (size_t i = first; i < first + count; ++i)
        {
            EXPECT_EQ(GST_FLOW_OK, m_sut->chain(&m_buffers[i]));
        }
    }

    void expectDecrypt(const std::vector<bool> &dropped, GstCaps *caps = nullptr)
    {
        EXPECT_CALL(*m_sut, decryptMulti(caps))
            .WillOnce(Return(GstRialtoBatchDecryptorPrivate::DecryptMultiResult{dropped, false}));
    }

    void expectPush(size_t first, size_t count)
    {
        for (size_t i = first; i < first + count; ++i)
        {
            EXPECT_CALL(*m_gstWrapperMock, gstPadPush(&m_srcPad, &m_buffers[i])).WillOnce(Return(GST_FLOW_OK));
        }
    }

    void expectUnref(size_t first, size_t count)
    {
        for (size_t i = first; i < first + count; ++i)
        {
            EXPECT_CALL(*m_gstWrapperMock, gstBufferUnref(&m_buffers[i]));
        }
    }

    void expectForwardEvent(gboolean result = TRUE)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstPadEventDefault(&m_sinkPad, m_parent, &m_event)).WillOnce(Return(result));
    }

    void expectCapsEvent()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstEventParseCaps(&m_event, _)).WillOnce(SetArgPointee<1>(&m_caps));
        EXPECT_CALL(*m_gstWrapperMock, gstCapsReplace(_, &m_caps))
            .WillOnce(Invoke(
                [](GstCaps **oldCaps, GstCaps *newCaps)
                {
                    *oldCaps = newCaps;
                    return TRUE;
                }));
        EXPECT_CALL(*m_gstWrapperMock, gstPadSetCaps(&m_srcPad, &m_caps)).WillOnce(Return(TRUE));
        EXPECT_CALL(*m_gstWrapperMock, gstEventUnref(&m_event));
    }
};

/**
 * Test that buffers are accumulated until a buffer marked as batch end is received, then decrypted and pushed.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldDecryptAndPushBuffersOnBatchEnd)
{
    chainBuffers(0, 2);

    markBatchEnd(2);
    {
        InSequence s;
        expectDecrypt(noneDropped(3));
        expectPush(0, 3);
    }
    EXPECT_EQ(GST_FLOW_OK, m_sut->chain(&m_buffers[2]));
    EXPECT_FALSE(GST_BUFFER_FLAG_IS_SET(&m_buffers[2], kBatchEndBufferFlag));
}

/**
 * Test that buffers are decrypted and pushed when the batch is full.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldDecryptAndPushBuffersWhenBatchIsFull)
{
    chainBuffers(0, kBatchSize - 1);

    {
        InSequence s;
        expectDecrypt(noneDropped(kBatchSize));
        expectPush(0, kBatchSize);
    }
    EXPECT_EQ(GST_FLOW_OK, m_sut->chain(&m_buffers[kBatchSize - 1]));

    // A new batch is started after the full one
    chainBuffers(kBatchSize, kNumOfBuffers - kBatchSize);
    expectUnref(kBatchSize, kNumOfBuffers - kBatchSize);
}

/**
 * Test that only buffers that failed to decrypt are dropped and the other buffers are pushed in order.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldDropOnlyBuffersFailedToDecrypt)
{
    chainBuffers(0, 3);

    markBatchEnd(3);
    {
        InSequence s;
        expectDecrypt({false, true, true, false});
        expectPush(0, 1);
        expectUnref(1, 2);
        expectPush(3, 1);
    }
    EXPECT_EQ(GST_FLOW_OK, m_sut->chain(&m_buffers[3]));
}

/**
 * Test that the flow continues when all buffers failed to decrypt.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldContinueWhenAllBuffersFailedToDecrypt)
{
    chainBuffers(0, 2);

    markBatchEnd(2);
    expectDecrypt({true, true, true});
    expectUnref(0, 3);
    EXPECT_EQ(GST_FLOW_OK, m_sut->chain(&m_buffers[2]));
}

/**
 * Test that buffers not pushed yet are released when push fails.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldReleaseNotPushedBuffersWhenPushFails)
{
    chainBuffers(0, 2);

    markBatchEnd(2);
    expectDecrypt(noneDropped(3));
    expectPush(0, 1);
    EXPECT_CALL(*m_gstWrapperMock, gstPadPush(&m_srcPad, &m_buffers[1])).WillOnce(Return(GST_FLOW_FLUSHING));
    expectUnref(2, 1);
    EXPECT_EQ(GST_FLOW_FLUSHING, m_sut->chain(&m_buffers[2]));
}

/**
 * Test that all buffers are dropped without pushing, when the decryption is interrupted by the flush.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldDropBuffersWhenDecryptionIsFlushing)
{
    chainBuffers(0, 2);

    markBatchEnd(2);
    EXPECT_CALL(*m_sut, decryptMulti(nullptr))
        .WillOnce(Return(GstRialtoBatchDecryptorPrivate::DecryptMultiResult{noneDropped(3), true}));
    expectUnref(0, 3);
    EXPECT_EQ(GST_FLOW_FLUSHING, m_sut->chain(&m_buffers[2]));
}

/**
 * Test that caps received in caps event are used for decryption.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldDecryptWithCapsFromCapsEvent)
{
    expectCapsEvent();
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_CAPS)));

    markBatchEnd(0);
    expectDecrypt(noneDropped(1), &m_caps);
    expectPush(0, 1);
    EXPECT_EQ(GST_FLOW_OK, m_sut->chain(&m_buffers[0]));

    EXPECT_CALL(*m_gstWrapperMock, gstCapsUnref(&m_caps));
    m_sut.reset();
}

/**
 * Test that accumulated buffers are decrypted with the old caps and pushed before the caps event is handled.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldPushBuffersBeforeCapsEvent)
{
    chainBuffers(0, 2);

    {
        InSequence s;
        expectDecrypt(noneDropped(2));
        expectPush(0, 2);
        expectCapsEvent();
    }
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_CAPS)));

    EXPECT_CALL(*m_gstWrapperMock, gstCapsUnref(&m_caps));
    m_sut.reset();
}

/**
 * Test that accumulated buffers are decrypted and pushed before a serialized event is forwarded.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldPushBuffersBeforeSerializedEvent)
{
    chainBuffers(0, 2);

    {
        InSequence s;
        expectDecrypt(noneDropped(2));
        expectPush(0, 2);
        expectForwardEvent();
    }
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_SEGMENT)));
}

/**
 * Test that a serialized event is forwarded even if the accumulated buffers could not be pushed.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldForwardSerializedEventWhenPushingBuffersFails)
{
    chainBuffers(0, 2);

    {
        InSequence s;
        expectDecrypt(noneDropped(2));
        EXPECT_CALL(*m_gstWrapperMock, gstPadPush(&m_srcPad, &m_buffers[0])).WillOnce(Return(GST_FLOW_FLUSHING));
        expectUnref(1, 1);
        expectForwardEvent();
    }
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_EOS)));
}

/**
 * Test that a serialized event is forwarded without decryption when no buffers are accumulated.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldForwardSerializedEventWithoutBuffers)
{
    expectForwardEvent(FALSE);
    EXPECT_FALSE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_SEGMENT)));
}

/**
 * Test that accumulated buffers are dropped on flush stop.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldDropBuffersOnFlushStop)
{
    chainBuffers(0, 2);

    {
        InSequence s;
        expectUnref(0, 2);
        expectForwardEvent();
    }
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_FLUSH_STOP)));
}

/**
 * Test that a non serialized event is forwarded without touching the accumulated buffers.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldForwardNonSerializedEventWithoutPushingBuffers)
{
    chainBuffers(0, 2);

    expectForwardEvent();
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_FLUSH_START)));

    // The buffers are still kept and released on destruction
    expectUnref(0, 2);
    m_sut.reset();
}

/**
 * Test that flush start wakes up the decryption waiting for the usable key.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldStopWaitingForUsableKeyOnFlushStart)
{
    // The current key (no key selected yet) is pending, so the decryption waits until the key status changes
    m_sut->onKeyStatusChanged(kKeyId, KeyStatus::PENDING);

    GstRialtoBatchDecryptorPrivateTestable::DecryptResult result{
        GstRialtoBatchDecryptorPrivateTestable::DecryptResult::OK};
    std::thread decryptThread{[&]()
                              {
                                  result = m_sut->decryptWithRetries(m_decryptionServiceMock, true,
                                                                     []()
                                                                     {
                                                                         ADD_FAILURE() << "Decrypted while flushing";
                                                                         return wrappers::DecryptionStatus::OK;
                                                                     });
                              }};

    expectForwardEvent();
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_FLUSH_START)));

    decryptThread.join();
    EXPECT_EQ(GstRialtoBatchDecryptorPrivateTestable::DecryptResult::FLUSHING, result);
}

/**
 * Test that decryption is possible again after flush stop.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldDecryptAfterFlushStop)
{
    expectForwardEvent();
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_FLUSH_START)));
    expectForwardEvent();
    EXPECT_TRUE(m_sut->sinkEvent(&m_sinkPad, m_parent, createEvent(GST_EVENT_FLUSH_STOP)));

    m_sut->onKeyStatusChanged(kKeyId, KeyStatus::USABLE);
    EXPECT_EQ(GstRialtoBatchDecryptorPrivateTestable::DecryptResult::OK,
              m_sut->decryptWithRetries(m_decryptionServiceMock, true, []() { return wrappers::DecryptionStatus::OK; }));
}

/**
 * Test that accumulated buffers are released when the state is changed to ready.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldReleaseBuffersOnStateChangeToReady)
{
    chainBuffers(0, 2);

    expectUnref(0, 2);
    m_sut->onStateChangeToReady();

    // Nothing is left to release on destruction
    m_sut.reset();
}

/**
 * Test that accumulated buffers are released when the decryptor is destroyed.
 */
TEST_F(RialtoServerBatchDecryptorPrivateTest, ShouldReleaseBuffersOnDestruction)
{
    chainBuffers(0, 2);

    expectUnref(0, 2);
    m_sut.reset();
}
