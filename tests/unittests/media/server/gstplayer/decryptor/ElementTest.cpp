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

using namespace firebolt::rialto;
using namespace firebolt::rialto::server;

using ::testing::Return;
using ::testing::StrictMock;
using firebolt::rialto::wrappers::GlibWrapperFactoryMock;
using firebolt::rialto::wrappers::GlibWrapperMock;
using firebolt::rialto::wrappers::GstWrapperFactoryMock;
using firebolt::rialto::wrappers::GstWrapperMock;
using firebolt::rialto::wrappers::IFactoryAccessor;

/**
 * Tests of the real decryptor GStreamer element, which cover the static callbacks (change_state, sink_event)
 * that are registered in the element class.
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
    GstElement *m_element{nullptr};

    void SetUp() override
    {
        // The element obtains its wrappers from the global factories when it is initialised
        EXPECT_CALL(*m_gstWrapperFactoryMock, getGstWrapper()).WillOnce(Return(m_gstWrapperMock));
        EXPECT_CALL(*m_glibWrapperFactoryMock, getGlibWrapper()).WillOnce(Return(m_glibWrapperMock));
        IFactoryAccessor::instance().gstWrapperFactory() = m_gstWrapperFactoryMock;
        IFactoryAccessor::instance().glibWrapperFactory() = m_glibWrapperFactoryMock;

        m_element = GstDecryptorElementFactory{}.createDecryptorElement(nullptr, &m_decryptionServiceMock,
                                                                        m_gstWrapperMock);
        ASSERT_NE(nullptr, m_element);
    }

    void TearDown() override
    {
        if (m_element)
        {
            gst_element_set_state(m_element, GST_STATE_NULL);
            gst_object_unref(m_element);
        }
        IFactoryAccessor::instance().gstWrapperFactory() = nullptr;
        IFactoryAccessor::instance().glibWrapperFactory() = nullptr;
    }

    gboolean sendSinkEvent(GstEvent *event)
    {
        GstBaseTransform *base{GST_BASE_TRANSFORM(m_element)};
        return GST_BASE_TRANSFORM_GET_CLASS(base)->sink_event(base, event);
    }
};

/**
 * Test that all state transitions handled by the decryptor are accepted by the element.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldChangeStateThroughAllHandledTransitions)
{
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
    sendSinkEvent(gst_event_new_flush_start());
    sendSinkEvent(gst_event_new_flush_stop(TRUE));
}

/**
 * Test that other events are only forwarded to the parent class.
 */
TEST_F(RialtoServerDecryptorElementTest, ShouldForwardOtherEvents)
{
    sendSinkEvent(gst_event_new_eos());
}
