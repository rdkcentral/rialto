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
#include "GstDecryptorElementFactory.h"
#include "GstWrapperFactoryMock.h"
#include "GstWrapperMock.h"
#include "IFactoryAccessor.h"
#include <gst/base/gstbasetransform.h>
#include <gst/gst.h>
#include <gtest/gtest.h>
#include <memory>

using namespace firebolt::rialto;
using namespace firebolt::rialto::server;

using firebolt::rialto::wrappers::GlibWrapperFactoryMock;
using firebolt::rialto::wrappers::GlibWrapperMock;
using firebolt::rialto::wrappers::GstWrapperFactoryMock;
using firebolt::rialto::wrappers::GstWrapperMock;
using firebolt::rialto::wrappers::IFactoryAccessor;
using ::testing::_;
using ::testing::Invoke;
using ::testing::Return;
using ::testing::StrictMock;

namespace
{
constexpr bool kBatchDecryption{true};
const gchar *kDecryptorName{"rialtodecryptor"};
} // namespace

/**
 * Tests of the real decryptor GStreamer elements created by GstDecryptorElementFactory, which cover the static
 * callbacks (change_state, sink_event, pad functions) that are registered in the element classes.
 */
class RialtoServerDecryptorElementTest : public ::testing::Test
{
protected:
    StrictMock<DecryptionServiceMock> m_decryptionServiceMock;
    std::shared_ptr<StrictMock<GstWrapperFactoryMock>> m_gstWrapperFactoryMock{
        std::make_shared<StrictMock<GstWrapperFactoryMock>>()};
    std::shared_ptr<StrictMock<GlibWrapperFactoryMock>> m_glibWrapperFactoryMock{
        std::make_shared<StrictMock<GlibWrapperFactoryMock>>()};
    std::shared_ptr<StrictMock<GstWrapperMock>> m_gstWrapperMock{std::make_shared<StrictMock<GstWrapperMock>>()};
    std::shared_ptr<StrictMock<GlibWrapperMock>> m_glibWrapperMock{std::make_shared<StrictMock<GlibWrapperMock>>()};
    GstDecryptorElementFactory m_sut;
    GstElement *m_element{nullptr};

    RialtoServerDecryptorElementTest()
    {
        // The element obtains its wrappers from the global factories when it is initialised
        IFactoryAccessor::instance().gstWrapperFactory() = m_gstWrapperFactoryMock;
        IFactoryAccessor::instance().glibWrapperFactory() = m_glibWrapperFactoryMock;
    }

    ~RialtoServerDecryptorElementTest() override
    {
        if (m_element)
        {
            gst_element_set_state(m_element, GST_STATE_NULL);
            gst_object_unref(m_element);
        }
        IFactoryAccessor::instance().gstWrapperFactory() = nullptr;
        IFactoryAccessor::instance().glibWrapperFactory() = nullptr;
    }

    void expectInitDecryptorPrivate()
    {
        EXPECT_CALL(*m_gstWrapperFactoryMock, getGstWrapper()).WillOnce(Return(m_gstWrapperMock));
        EXPECT_CALL(*m_glibWrapperFactoryMock, getGlibWrapper()).WillOnce(Return(m_glibWrapperMock));
    }

    void createElement(bool batchDecryption, IDecryptionService *decryptionService = nullptr)
    {
        expectInitDecryptorPrivate();
        m_element = m_sut.createDecryptorElement(nullptr, decryptionService, m_gstWrapperMock, batchDecryption);
        ASSERT_NE(m_element, nullptr);
        gst_object_ref_sink(m_element);
    }

    gboolean sendSinkEvent(GstEvent *event)
    {
        GstBaseTransform *base{GST_BASE_TRANSFORM(m_element)};
        return GST_BASE_TRANSFORM_GET_CLASS(base)->sink_event(base, event);
    }
};

/**
 * Test that the decryptor element is created when batch decryption is disabled.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldCreateDecryptorElement)
{
    createElement(!kBatchDecryption);
}

/**
 * Test that the batch decryptor element is created with sink and src pads when batch decryption is enabled.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldCreateBatchDecryptorElement)
{
    createElement(kBatchDecryption);

    GstPad *sinkPad = gst_element_get_static_pad(m_element, "sink");
    GstPad *srcPad = gst_element_get_static_pad(m_element, "src");
    EXPECT_NE(sinkPad, nullptr);
    EXPECT_NE(srcPad, nullptr);
    gst_object_unref(sinkPad);
    gst_object_unref(srcPad);
}

/**
 * Test that the decryptor element gets the requested name.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldCreateBatchDecryptorElementWithName)
{
    expectInitDecryptorPrivate();
    EXPECT_CALL(*m_gstWrapperMock, gstObjectSetName(_, kDecryptorName)).WillOnce(Return(TRUE));

    m_element = m_sut.createDecryptorElement(kDecryptorName, nullptr, m_gstWrapperMock, kBatchDecryption);
    ASSERT_NE(m_element, nullptr);
    gst_object_ref_sink(m_element);
}

/**
 * Test that the decryptor element is not created when setting the name fails.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldFailToCreateBatchDecryptorElementWhenSetNameFails)
{
    expectInitDecryptorPrivate();
    EXPECT_CALL(*m_gstWrapperMock, gstObjectSetName(_, kDecryptorName)).WillOnce(Return(FALSE));

    EXPECT_EQ(m_sut.createDecryptorElement(kDecryptorName, nullptr, m_gstWrapperMock, kBatchDecryption), nullptr);
}

/**
 * Test that a buffer received on the sink pad is handled by the batch decryptor.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldHandleBufferOnSinkPad)
{
    createElement(kBatchDecryption);
    GstPad *sinkPad = gst_element_get_static_pad(m_element, "sink");
    ASSERT_NE(sinkPad, nullptr);

    // The buffer is not marked as batch end, so it is kept until the element is destroyed
    GstBuffer *buffer = gst_buffer_new();
    EXPECT_CALL(*m_gstWrapperMock, gstBufferUnref(buffer)).WillOnce(Invoke([](GstBuffer *buf) { gst_buffer_unref(buf); }));

    EXPECT_EQ(GST_FLOW_OK, GST_PAD_CHAINFUNC(sinkPad)(sinkPad, GST_OBJECT(m_element), buffer));
    gst_object_unref(sinkPad);
}

/**
 * Test that an event received on the sink pad is handled by the batch decryptor.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldHandleEventOnSinkPad)
{
    createElement(kBatchDecryption);
    GstPad *sinkPad = gst_element_get_static_pad(m_element, "sink");
    ASSERT_NE(sinkPad, nullptr);

    GstEvent *event = gst_event_new_eos();
    EXPECT_CALL(*m_gstWrapperMock, gstPadEventDefault(sinkPad, GST_OBJECT(m_element), event)).WillOnce(Return(TRUE));

    EXPECT_TRUE(GST_PAD_EVENTFUNC(sinkPad)(sinkPad, GST_OBJECT(m_element), event));
    gst_event_unref(event);
    gst_object_unref(sinkPad);
}

/**
 * Test that flush events received on the sink pad are handled by the batch decryptor and forwarded.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldHandleFlushEventsOnBatchDecryptorSinkPad)
{
    createElement(kBatchDecryption);
    GstPad *sinkPad = gst_element_get_static_pad(m_element, "sink");
    ASSERT_NE(sinkPad, nullptr);

    GstEvent *flushStart = gst_event_new_flush_start();
    GstEvent *flushStop = gst_event_new_flush_stop(TRUE);
    EXPECT_CALL(*m_gstWrapperMock, gstPadEventDefault(sinkPad, GST_OBJECT(m_element), flushStart)).WillOnce(Return(TRUE));
    EXPECT_CALL(*m_gstWrapperMock, gstPadEventDefault(sinkPad, GST_OBJECT(m_element), flushStop)).WillOnce(Return(TRUE));

    EXPECT_TRUE(GST_PAD_EVENTFUNC(sinkPad)(sinkPad, GST_OBJECT(m_element), flushStart));
    EXPECT_TRUE(GST_PAD_EVENTFUNC(sinkPad)(sinkPad, GST_OBJECT(m_element), flushStop));
    gst_event_unref(flushStart);
    gst_event_unref(flushStop);
    gst_object_unref(sinkPad);
}

/**
 * Test that all state transitions handled by the batch decryptor are accepted by the element.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldChangeBatchDecryptorStateThroughAllHandledTransitions)
{
    createElement(kBatchDecryption, &m_decryptionServiceMock);

    // NULL -> READY: not handled by decryptor, passed to the parent only
    EXPECT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_READY));
    // READY -> PAUSED: onStateChangeToPaused
    EXPECT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_PAUSED));
    // PAUSED -> READY: onStateChangeToNull
    EXPECT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_READY));
    // READY -> NULL: onStateChangeToNull
    EXPECT_EQ(GST_STATE_CHANGE_SUCCESS, gst_element_set_state(m_element, GST_STATE_NULL));
}

/**
 * Test that the buffers accumulated by the batch decryptor are released on the state change from paused to ready.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldReleaseBatchDecryptorBuffersOnStateChangeToReady)
{
    createElement(kBatchDecryption);
    ASSERT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_PAUSED));
    GstPad *sinkPad = gst_element_get_static_pad(m_element, "sink");
    ASSERT_NE(sinkPad, nullptr);

    // The buffer is not marked as batch end, so it is kept by the batch decryptor
    GstBuffer *buffer = gst_buffer_new();
    EXPECT_EQ(GST_FLOW_OK, GST_PAD_CHAINFUNC(sinkPad)(sinkPad, GST_OBJECT(m_element), buffer));
    gst_object_unref(sinkPad);

    EXPECT_CALL(*m_gstWrapperMock, gstBufferUnref(buffer)).WillOnce(Invoke([](GstBuffer *buf) { gst_buffer_unref(buf); }));
    EXPECT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_READY));
    // Released by the state change, not on the element destruction
    ::testing::Mock::VerifyAndClearExpectations(m_gstWrapperMock.get());
}

/**
 * Test that all state transitions handled by the decryptor are accepted by the element.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldChangeStateThroughAllHandledTransitions)
{
    createElement(!kBatchDecryption, &m_decryptionServiceMock);

    // NULL -> READY: not handled by decryptor, passed to the parent only
    EXPECT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_READY));
    // READY -> PAUSED: onStateChangeToPaused
    EXPECT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_PAUSED));
    // PAUSED -> READY: onStateChangeToNull
    EXPECT_NE(GST_STATE_CHANGE_FAILURE, gst_element_set_state(m_element, GST_STATE_READY));
    // READY -> NULL: onStateChangeToNull
    EXPECT_EQ(GST_STATE_CHANGE_SUCCESS, gst_element_set_state(m_element, GST_STATE_NULL));
}

/**
 * Test that flush events are handled by the decryptor and forwarded to the parent class.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldHandleFlushEvents)
{
    createElement(!kBatchDecryption, &m_decryptionServiceMock);

    sendSinkEvent(gst_event_new_flush_start());
    sendSinkEvent(gst_event_new_flush_stop(TRUE));
}

/**
 * Test that other events are only forwarded to the parent class.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldForwardOtherEvents)
{
    createElement(!kBatchDecryption, &m_decryptionServiceMock);

    sendSinkEvent(gst_event_new_eos());
}
