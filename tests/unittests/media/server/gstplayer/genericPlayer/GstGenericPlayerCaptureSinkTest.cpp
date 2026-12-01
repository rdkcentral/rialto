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

#include "GstGenericPlayerTestCommon.h"
#include "IGstGenericPlayerPrivate.h"

#include <chrono>
#include <cstdlib>

using testing::_;
using testing::DoAll;
using testing::InSequence;
using testing::Invoke;
using testing::Return;
using testing::SetArgPointee;
using testing::StrEq;

namespace
{
constexpr guint kMaxWidth{1920}; // the default primary video requirements
constexpr guint kMaxHeight{1080};
} // namespace

/**
 * The capture sink set-up of the generic player (R7, design D2 to D5), with mocked gst and glib wrappers.
 */
class GstGenericPlayerCaptureSinkTest : public GstGenericPlayerTestCommon
{
protected:
    GstGenericPlayerCaptureSinkTest()
    {
        gstPlayerWillBeCreated();
        m_sut = std::make_unique<GstGenericPlayer>(&m_gstPlayerClient, m_decryptionServiceMock, MediaType::MSE,
                                                   m_videoReq, false, m_gstWrapperMock, m_glibWrapperMock,
                                                   m_rdkGstreamerUtilsWrapperMock, m_gstInitialiserMock,
                                                   std::move(m_flushWatcher), m_gstSrcFactoryMock,
                                                   m_gstProfilerFactoryMock, m_timerFactoryMock, std::move(m_taskFactory),
                                                   std::move(workerThreadFactory), std::move(gstDispatcherThreadFactory),
                                                   m_gstProtectionMetadataFactoryMock);
        m_sink = fakeElement();
        m_factory = gst_element_factory_find("fakesrc"); // a real object: the player casts it
        m_codecCaps = gst_caps_new_empty_simple("video/x-h264");
    }

    ~GstGenericPlayerCaptureSinkTest() override
    {
        gstPlayerWillBeDestroyed();
        m_sut.reset(); // first: the player may still refer to the sink
        gst_caps_unref(m_codecCaps);
        gst_object_unref(m_sink);
        gst_object_unref(m_factory);
    }

    static GstElement *fakeElement()
    {
        GstElementFactory *elementFactory = gst_element_factory_find("fakesrc");
        GstElement *element = gst_element_factory_create(elementFactory, nullptr);
        gst_object_unref(elementFactory);
        return element;
    }

    void westerossinkWillBeCreated()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstElementFactoryFind(StrEq("westerossink"))).WillOnce(Return(m_factory));
        EXPECT_CALL(*m_gstWrapperMock, gstElementFactoryCreate(m_factory, nullptr)).WillOnce(Return(m_sink));
        EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_factory)));
    }

    void sinkHasCaptureProperties()
    {
        for (const char *kName : {"rdk-capture-session", "rdk-codec", "rdk-resolution-width", "rdk-resolution-height"})
            EXPECT_CALL(*m_glibWrapperMock, gObjectClassFindProperty(_, StrEq(kName))).WillOnce(Return(&m_property));
    }

    // The caps builder makes the source's caps; the player turns them into the rdk-codec string and releases both.
    void codecCapsWillBeBuilt(const char *mediaType = "video/x-h264")
    {
        EXPECT_CALL(*m_gstWrapperMock, gstCapsNewEmptySimple(StrEq(mediaType))).WillOnce(Return(m_codecCaps));
        EXPECT_CALL(*m_gstWrapperMock, gstCapsToString(m_codecCaps))
            .WillOnce(Invoke([](const GstCaps *caps) { return gst_caps_to_string(caps); }));
        EXPECT_CALL(*m_gstWrapperMock, gstCapsUnref(m_codecCaps));
        EXPECT_CALL(*m_glibWrapperMock, gFree(_)).WillOnce(Invoke([](gpointer mem) { g_free(mem); }));
    }

    // The rdk-codec value the player must set: the caps as a string.
    std::string codecString() const
    {
        gchar *text = gst_caps_to_string(m_codecCaps);
        std::string result{text};
        g_free(text);
        return result;
    }

    void captureValuesWillBeSet()
    {
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetStrStub(m_sink, StrEq("rdk-codec"), StrEq(codecString())));
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetUintStub(m_sink, StrEq("rdk-resolution-width"), kMaxWidth));
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetUintStub(m_sink, StrEq("rdk-resolution-height"), kMaxHeight));
    }

    bool configure()
    {
        codecCapsWillBeBuilt();
        return m_sut->configureCaptureSink(m_session, m_videoSource);
    }

    std::unique_ptr<IGstGenericPlayer> m_sut;
    VideoRequirements m_videoReq{kMinPrimaryVideoWidth, kMinPrimaryVideoHeight};
    GstElementFactory *m_factory{nullptr};
    GstElement *m_sink{nullptr};
    GstCaps *m_codecCaps{nullptr};
    GParamSpec m_property{};
    void *m_session{reinterpret_cast<void *>(0x5E55)};
    std::unique_ptr<IMediaPipeline::MediaSource> m_videoSource{
        std::make_unique<IMediaPipeline::MediaSourceVideo>("video/h264", false)};
};

TEST_F(GstGenericPlayerCaptureSinkTest, ShouldConfigureEverythingBeforeTheSinkLeavesNull)
{
    executeTaskWhenEnqueued();
    {
        InSequence sequence;
        westerossinkWillBeCreated();
        sinkHasCaptureProperties();
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetPointerStub(m_sink, StrEq("rdk-capture-session"), m_session));
        captureValuesWillBeSet();
        EXPECT_CALL(*m_gstWrapperMock, gstObjectRef(m_sink));
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink")));
        EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY)).WillOnce(Return(GST_STATE_CHANGE_ASYNC));
        EXPECT_CALL(*m_gstWrapperMock, gstElementGetState(m_sink, _, _, 5000 * GST_MSECOND))
            .WillOnce(DoAll(SetArgPointee<1>(GST_STATE_READY), Return(GST_STATE_CHANGE_SUCCESS)));
        // PAUSED is accepted while still asynchronous: no wait follows (the strict mock would flag one)
        EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_PAUSED)).WillOnce(Return(GST_STATE_CHANGE_ASYNC));
    }
    EXPECT_TRUE(configure());
    EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink))); // the player's reference, at destruction
}

class GstGenericPlayerCaptureSinkRollbackTest : public GstGenericPlayerCaptureSinkTest
{
protected:
    void sinkWillBeConfiguredAndAssigned()
    {
        westerossinkWillBeCreated();
        sinkHasCaptureProperties();
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetPointerStub(m_sink, StrEq("rdk-capture-session"), _));
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetStrStub(m_sink, StrEq("rdk-codec"), _));
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetUintStub(m_sink, _, _)).Times(2);
        EXPECT_CALL(*m_gstWrapperMock, gstObjectRef(m_sink));
    }

    // Rollback: NULL first, then video-sink cleared, then the player's reference dropped.
    void sinkWillBeDiscarded()
    {
        InSequence sequence;
        EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_NULL)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink")));
        EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink)));
    }
};

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, FailedReadyDiscardsTheSink)
{
    executeTaskWhenEnqueued();
    sinkWillBeConfiguredAndAssigned();
    EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink"))).Times(2); // assign, clear
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY)).WillOnce(Return(GST_STATE_CHANGE_FAILURE));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_NULL)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink)));
    EXPECT_FALSE(configure());

    m_sut->releaseCaptureSink(); // nothing left to release
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, ReadyTimeoutDiscardsTheSink)
{
    executeTaskWhenEnqueued();
    sinkWillBeConfiguredAndAssigned();
    EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink"))).Times(2);
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY)).WillOnce(Return(GST_STATE_CHANGE_ASYNC));
    EXPECT_CALL(*m_gstWrapperMock, gstElementGetState(m_sink, _, _, _)).WillOnce(Return(GST_STATE_CHANGE_ASYNC));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_NULL)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink)));
    EXPECT_FALSE(configure());
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, RejectedPausedDiscardsTheSink)
{
    executeTaskWhenEnqueued();
    sinkWillBeConfiguredAndAssigned();
    EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink"))).Times(2); // assign, clear
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    EXPECT_CALL(*m_gstWrapperMock, gstElementGetState(m_sink, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(GST_STATE_READY), Return(GST_STATE_CHANGE_SUCCESS)));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_PAUSED)).WillOnce(Return(GST_STATE_CHANGE_FAILURE));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_NULL)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink)));
    EXPECT_FALSE(configure());

    m_sut->releaseCaptureSink(); // nothing left to release
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, NoPrerollCountsAsConfiguredPaused)
{
    executeTaskWhenEnqueued();
    sinkWillBeConfiguredAndAssigned();
    EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink")));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    EXPECT_CALL(*m_gstWrapperMock, gstElementGetState(m_sink, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(GST_STATE_READY), Return(GST_STATE_CHANGE_SUCCESS)));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_PAUSED))
        .WillOnce(Return(GST_STATE_CHANGE_NO_PREROLL));
    EXPECT_TRUE(configure());
    EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink))); // the player's reference, at destruction
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, MissingPropertyLeavesNoSinkAndNoVideoSink)
{
    executeTaskWhenEnqueued();
    westerossinkWillBeCreated();
    for (const char *kName : {"rdk-capture-session", "rdk-codec", "rdk-resolution-width"})
        EXPECT_CALL(*m_glibWrapperMock, gObjectClassFindProperty(_, StrEq(kName))).WillOnce(Return(&m_property));
    EXPECT_CALL(*m_glibWrapperMock, gObjectClassFindProperty(_, StrEq("rdk-resolution-height"))).WillOnce(Return(nullptr));
    EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink)));
    // no video-sink assignment and no state change: the strict mocks would flag them
    EXPECT_FALSE(configure());
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, UnprintableCodecCapsFailBeforeAnySinkIsCreated)
{
    executeTaskWhenEnqueued();
    EXPECT_CALL(*m_gstWrapperMock, gstCapsNewEmptySimple(StrEq("video/x-h264"))).WillOnce(Return(m_codecCaps));
    EXPECT_CALL(*m_gstWrapperMock, gstCapsToString(m_codecCaps)).WillOnce(Return(nullptr));
    EXPECT_CALL(*m_gstWrapperMock, gstCapsUnref(m_codecCaps));
    // no westerossink lookup: the strict mocks would flag it
    EXPECT_FALSE(m_sut->configureCaptureSink(m_session, m_videoSource));
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, MissingWesterossinkFails)
{
    executeTaskWhenEnqueued();
    EXPECT_CALL(*m_gstWrapperMock, gstElementFactoryFind(StrEq("westerossink"))).WillOnce(Return(nullptr));
    EXPECT_FALSE(configure());
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, ReleaseAfterSuccessDiscardsTheSink)
{
    executeTaskWhenEnqueued();
    sinkWillBeConfiguredAndAssigned();
    EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink"))).RetiresOnSaturation();
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    EXPECT_CALL(*m_gstWrapperMock, gstElementGetState(m_sink, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(GST_STATE_READY), Return(GST_STATE_CHANGE_SUCCESS)));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_PAUSED)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    ASSERT_TRUE(configure());

    sinkWillBeDiscarded(); // as after an admission failure
    m_sut->releaseCaptureSink();
}

TEST_F(GstGenericPlayerCaptureSinkRollbackTest, DestroyingThePlayerDropsTheCaptureSinkReference)
{
    executeTaskWhenEnqueued();
    sinkWillBeConfiguredAndAssigned();
    EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink")));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    EXPECT_CALL(*m_gstWrapperMock, gstElementGetState(m_sink, _, _, _))
        .WillOnce(DoAll(SetArgPointee<1>(GST_STATE_READY), Return(GST_STATE_CHANGE_SUCCESS)));
    EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_PAUSED)).WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
    ASSERT_TRUE(configure());

    EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink))); // with the pipeline, in the destructor
}

class GstGenericPlayerCaptureSinkValuesTest : public GstGenericPlayerCaptureSinkTest
{
protected:
    void TearDown() override { unsetenv("RIALTO_VIDEO_FRAME_CAPTURE_READY_TIMEOUT_MS"); }

    // Configures, checking the codec string, the maximum size and the READY wait timeout.
    bool configureExpecting(GstClockTime timeout, const std::unique_ptr<IMediaPipeline::MediaSource> &source,
                            const char *mediaType)
    {
        executeTaskWhenEnqueued();
        westerossinkWillBeCreated();
        sinkHasCaptureProperties();
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetPointerStub(m_sink, StrEq("rdk-capture-session"), m_session));
        captureValuesWillBeSet();
        EXPECT_CALL(*m_gstWrapperMock, gstObjectRef(m_sink));
        EXPECT_CALL(*m_glibWrapperMock, gObjectSetStub(&m_pipeline, StrEq("video-sink")));
        EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_READY))
            .WillOnce(Return(GST_STATE_CHANGE_SUCCESS));
        EXPECT_CALL(*m_gstWrapperMock, gstElementGetState(m_sink, _, _, timeout))
            .WillOnce(DoAll(SetArgPointee<1>(GST_STATE_READY), Return(GST_STATE_CHANGE_SUCCESS)));
        EXPECT_CALL(*m_gstWrapperMock, gstElementSetState(m_sink, GST_STATE_PAUSED)).WillOnce(Return(GST_STATE_CHANGE_ASYNC));
        EXPECT_CALL(*m_gstWrapperMock, gstObjectUnref(GST_OBJECT(m_sink))); // at destruction
        codecCapsWillBeBuilt(mediaType);
        return m_sut->configureCaptureSink(m_session, source);
    }
};

TEST_F(GstGenericPlayerCaptureSinkValuesTest, H264CapsAndResolutionFromVideoRequirements)
{
    EXPECT_TRUE(configureExpecting(5000 * GST_MSECOND, m_videoSource, "video/x-h264"));
}

TEST_F(GstGenericPlayerCaptureSinkValuesTest, ResolutionIsSetWhenTheSourceSizeIsUnknown)
{
    // width and height 0 (undefined): no size in the caps, the resolution still comes from the video requirements
    std::unique_ptr<IMediaPipeline::MediaSource> source{
        std::make_unique<IMediaPipeline::MediaSourceVideo>("video/h264", false, 0, 0)};
    EXPECT_TRUE(configureExpecting(5000 * GST_MSECOND, source, "video/x-h264"));
}

TEST_F(GstGenericPlayerCaptureSinkValuesTest, HevcMain10CapsArePassedThroughAsAString)
{
    // the caps the builder produced for an HEVC Main10 source; the mocked builder hands back this object
    gst_caps_unref(m_codecCaps);
    m_codecCaps = gst_caps_from_string("video/x-h265, profile=(string)main-10, stream-format=(string)hvc1, "
                                       "alignment=(string)au, bit-depth-luma=(uint)10, bit-depth-chroma=(uint)10");
    ASSERT_NE(codecString().find("main-10"), std::string::npos);
    ASSERT_NE(codecString().find("bit-depth-luma=(uint)10"), std::string::npos);
    std::unique_ptr<IMediaPipeline::MediaSource> source{
        std::make_unique<IMediaPipeline::MediaSourceVideo>("video/h265", false)};
    EXPECT_TRUE(configureExpecting(5000 * GST_MSECOND, source, "video/x-h265"));
}

TEST_F(GstGenericPlayerCaptureSinkValuesTest, ConfiguredReadyTimeoutIsUsed)
{
    setenv("RIALTO_VIDEO_FRAME_CAPTURE_READY_TIMEOUT_MS", "2000", 1);
    EXPECT_TRUE(configureExpecting(2000 * GST_MSECOND, m_videoSource, "video/x-h264"));
}

TEST_F(GstGenericPlayerCaptureSinkValuesTest, InvalidReadyTimeoutFallsBackToTheDefault)
{
    setenv("RIALTO_VIDEO_FRAME_CAPTURE_READY_TIMEOUT_MS", "soon", 1);
    EXPECT_TRUE(configureExpecting(5000 * GST_MSECOND, m_videoSource, "video/x-h264"));
}
