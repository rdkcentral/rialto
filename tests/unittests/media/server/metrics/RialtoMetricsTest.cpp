/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2025 Sky UK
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

#include "RialtoMetrics.h"
#include "GlibWrapperFactoryMock.h"
#include "GlibWrapperMock.h"
#include "GstWrapperFactoryMock.h"
#include "GstWrapperMock.h"
#include "IFactoryAccessor.h"
#include "RialtoLogging.h"
#include <atomic>
#include <chrono>
#include <gmock/gmock.h>
#include <gst/gst.h>
#include <gtest/gtest.h>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace firebolt::rialto;
using namespace firebolt::rialto::server;
using firebolt::rialto::MetricEvent;
using firebolt::rialto::MetricPhase;
using firebolt::rialto::MetricType;
using firebolt::rialto::VideoFrameCounters;
using firebolt::rialto::wrappers::GlibWrapperFactoryMock;
using firebolt::rialto::wrappers::GlibWrapperMock;
using firebolt::rialto::wrappers::GstWrapperFactoryMock;
using firebolt::rialto::wrappers::GstWrapperMock;
using firebolt::rialto::wrappers::IFactoryAccessor;
using ::testing::_;
using ::testing::AnyNumber;
using ::testing::Invoke;
using ::testing::Return;
using ::testing::StrictMock;

namespace
{
struct MetricWrappers
{
    std::shared_ptr<StrictMock<GstWrapperMock>> gst;
    std::shared_ptr<StrictMock<GlibWrapperMock>> glib;
};

// Strict mocks whose calls forward to the real GStreamer/GLib functions.
MetricWrappers makeForwardingWrappers()
{
    MetricWrappers wrappers{std::make_shared<StrictMock<GstWrapperMock>>(),
                            std::make_shared<StrictMock<GlibWrapperMock>>()};

    EXPECT_CALL(*wrappers.gst, gstMessageGetStructure(_))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](GstMessage *message) { return gst_message_get_structure(message); }));
    EXPECT_CALL(*wrappers.gst, gstStructureHasName(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GstStructure *structure, const gchar *name)
                               { return gst_structure_has_name(structure, name) != FALSE; }));
    EXPECT_CALL(*wrappers.gst, gstStructureGetName(_))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GstStructure *structure) { return gst_structure_get_name(structure); }));
    EXPECT_CALL(*wrappers.gst, gstStructureHasField(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GstStructure *structure, const gchar *field)
                               { return gst_structure_has_field(structure, field) != FALSE; }));
    EXPECT_CALL(*wrappers.gst, gstStructureGetValue(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GstStructure *structure, const gchar *field)
                               { return gst_structure_get_value(structure, field); }));
    EXPECT_CALL(*wrappers.gst, gstIsElement(_))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](GstObject *object) { return GST_IS_ELEMENT(object) != FALSE; }));

    EXPECT_CALL(*wrappers.glib, gTypeName(_))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](GType type) { return g_type_name(type); }));
    EXPECT_CALL(*wrappers.glib, gValueHolds(_, _))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GValue *value, GType type) { return g_type_check_value_holds(value, type); }));
    EXPECT_CALL(*wrappers.glib, gValueGetUint(_))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GValue *value) { return g_value_get_uint(value); }));
    EXPECT_CALL(*wrappers.glib, gValueGetInt64(_))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GValue *value) { return g_value_get_int64(value); }));
    EXPECT_CALL(*wrappers.glib, gValueGetUint64(_))
        .Times(AnyNumber())
        .WillRepeatedly(Invoke([](const GValue *value) { return g_value_get_uint64(value); }));

    return wrappers;
}

// Installs mock factories on IFactoryAccessor for the whole run, as the gstplayer and main unit tests do. Unit-test
// builds do not provide real wrappers, so the mocks forward to the real GStreamer/GLib functions. RialtoMetrics and the
// default validateMediaPipelineMetric() resolve their wrappers through these factories.
class MetricWrapperFactoryEnvironment : public ::testing::Environment
{
public:
    void SetUp() override
    {
        m_wrappers = makeForwardingWrappers();
        m_gstWrapperFactory = std::make_shared<StrictMock<GstWrapperFactoryMock>>();
        EXPECT_CALL(*m_gstWrapperFactory, getGstWrapper()).WillRepeatedly(Return(m_wrappers.gst));
        m_glibWrapperFactory = std::make_shared<StrictMock<GlibWrapperFactoryMock>>();
        EXPECT_CALL(*m_glibWrapperFactory, getGlibWrapper()).WillRepeatedly(Return(m_wrappers.glib));

        IFactoryAccessor::instance().gstWrapperFactory() = m_gstWrapperFactory;
        IFactoryAccessor::instance().glibWrapperFactory() = m_glibWrapperFactory;
    }

    void TearDown() override
    {
        IFactoryAccessor::instance().gstWrapperFactory() = nullptr;
        IFactoryAccessor::instance().glibWrapperFactory() = nullptr;

        // gtest never deletes global environments, so release the mocks here to avoid leak reports at exit
        m_wrappers = {};
        m_gstWrapperFactory.reset();
        m_glibWrapperFactory.reset();
    }

private:
    MetricWrappers m_wrappers;
    std::shared_ptr<StrictMock<GstWrapperFactoryMock>> m_gstWrapperFactory;
    std::shared_ptr<StrictMock<GlibWrapperFactoryMock>> m_glibWrapperFactory;
};

[[maybe_unused]] const bool kMetricWrapperFactoryEnvironmentRegistered =
    (::testing::AddGlobalTestEnvironment(new MetricWrapperFactoryEnvironment), true);

RialtoMetrics makeMetrics(IRialtoMetrics::SinkStatsGetter getSinkStats = nullptr)
{
    return RialtoMetrics{getSinkStats};
}

GstFlowReturn validateMetric(const GstStructure *msg, MetricEvent &out, GstMessage *gstMessage = nullptr,
                             ElementToSourceMapper *mapper = nullptr, int32_t *outSessionId = nullptr)
{
    return validateMediaPipelineMetric(msg, out, gstMessage, mapper, outSessionId);
}
} // namespace

TEST(RialtoMetricsTest, ConvertsObservationKindValues)
{
    EXPECT_EQ(MetricPhase::OCCURRENCE, firebolt::rialto::server::convertObservationKind(1U));
    EXPECT_EQ(MetricPhase::EPISODE_STARTED, firebolt::rialto::server::convertObservationKind(2U));
    EXPECT_EQ(MetricPhase::EPISODE_RESOLVED, firebolt::rialto::server::convertObservationKind(3U));
}

TEST(RialtoMetricsTest, ParsesElementMetricMessageWithMappedSessionAndSource)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    RialtoMetrics metrics = makeMetrics();
    metrics.getElementToSourceMapper()->RegisterElement(source, 7U, 11U);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, "pts-ns", G_TYPE_INT64, gint64{9001}, nullptr);
    ASSERT_NE(nullptr, structure);
    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    gst_object_unref(source);
    ASSERT_NE(nullptr, message);

    const auto parsed = metrics.onMetricMessage(message);
    gst_message_unref(message);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(11, parsed->sourceId);
    EXPECT_EQ(MetricType::VIDEO_FRAME_DROP, parsed->type);
    EXPECT_EQ(MetricPhase::OCCURRENCE, parsed->phase);
    ASSERT_TRUE(parsed->presentationTimeStampNs.has_value());
    EXPECT_EQ(9001, *parsed->presentationTimeStampNs);
}

TEST(RialtoMetricsTest, UnmappedElementDefaultsSessionAndSourceToZero)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    RialtoMetrics metrics = makeMetrics();

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, nullptr);
    ASSERT_NE(nullptr, structure);
    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    gst_object_unref(source);
    ASSERT_NE(nullptr, message);

    const auto parsed = metrics.onMetricMessage(message);
    gst_message_unref(message);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(0, parsed->sourceId);
}

TEST(RialtoMetricsTest, ObservedAtUsesGstMessageTimestamp)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 3U, "observation-kind",
                                                G_TYPE_UINT, 2U, nullptr);
    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    gst_object_unref(source);
    ASSERT_NE(nullptr, message);

    const auto nowNs = static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    constexpr std::uint64_t kAgeNs{1000000};
    GST_MESSAGE_TIMESTAMP(message) = nowNs - kAgeNs;

    RialtoMetrics metrics = makeMetrics();
    metrics.setSessionId(7);
    const auto unixBefore =
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    const auto parsed = metrics.onMetricMessage(message);
    gst_message_unref(message);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(nowNs - kAgeNs, parsed->observedAtMonotonicNs);
    // The unix value is derived from the same instant, so it is at least the message age before the call.
    EXPECT_LE(parsed->observedAtUnixNs, unixBefore - static_cast<std::int64_t>(kAgeNs));
}

TEST(RialtoMetricsTest, IgnoresMalformedElementMetricMessage)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    GstStructure *structure = gst_structure_new_empty("media-pipeline-metric");
    ASSERT_NE(nullptr, structure);
    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    gst_object_unref(source);
    ASSERT_NE(nullptr, message);

    RialtoMetrics metrics = makeMetrics();
    metrics.setSessionId(7);
    const auto parsed = metrics.onMetricMessage(message);
    gst_message_unref(message);

    EXPECT_FALSE(parsed.has_value());
    CounterSnapshot counters;
    EXPECT_FALSE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
}

TEST(RialtoMetricsTest, AcceptsValidMessageAfterRejectedMessage)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    RialtoMetrics metrics = makeMetrics();
    metrics.setSessionId(7);
    metrics.getElementToSourceMapper()->RegisterElement(source, 7U, 11U);

    auto postMetric = [&](guint metric, guint observationKind)
    {
        GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, metric,
                                                    "observation-kind", G_TYPE_UINT, observationKind, nullptr);
        GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
        const auto parsed = metrics.onMetricMessage(message);
        gst_message_unref(message);
        return parsed;
    };

    EXPECT_FALSE(postMetric(0U, 1U).has_value());
    const auto parsed = postMetric(1U, 1U);
    gst_object_unref(source);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(11, parsed->sourceId);
}

TEST(RialtoMetricsTest, CountsVideoDecodeErrorOccurrencesAsCorrupted)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    RialtoMetrics metrics = makeMetrics();
    metrics.setSessionId(7);
    metrics.getElementToSourceMapper()->RegisterElement(source, 7U, 11U);

    auto postMetric = [&](guint metric, guint observationKind)
    {
        GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, metric,
                                                    "observation-kind", G_TYPE_UINT, observationKind, nullptr);
        ASSERT_NE(nullptr, structure);
        GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
        ASSERT_NE(nullptr, message);
        const auto parsed = metrics.onMetricMessage(message);
        gst_message_unref(message);
        EXPECT_TRUE(parsed.has_value());
    };

    postMetric(3U, 1U);
    postMetric(3U, 1U);
    postMetric(4U, 1U);
    postMetric(1U, 1U);

    gst_object_unref(source);
    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(2U, counters.counters.corruptedFrames);
    EXPECT_EQ(0U, counters.counters.droppedFrames);
}

TEST(RialtoMetricsTest, RepeatedMessagesWithIncreasingPtsDoNotChangeOrDuplicateCounters)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    RialtoMetrics metrics = makeMetrics();
    metrics.setSessionId(7);
    metrics.getElementToSourceMapper()->RegisterElement(source, 7U, 11U);

    guint64 nextPts{1000};
    auto postMetric = [&](guint metric, guint observationKind)
    {
        GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, metric,
                                                    "observation-kind", G_TYPE_UINT, observationKind, "pts-ns",
                                                    G_TYPE_INT64, static_cast<gint64>(nextPts), nullptr);
        ASSERT_NE(nullptr, structure);
        GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
        ASSERT_NE(nullptr, message);
        const auto parsed = metrics.onMetricMessage(message);
        gst_message_unref(message);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(static_cast<std::int64_t>(nextPts), parsed->presentationTimeStampNs.value());
        nextPts += 1000;
    };

    // Frame drops are reported through sink stats, so parsing them must not create or change counters.
    for (int i = 0; i < 5; ++i)
    {
        postMetric(1U, 1U);
    }
    CounterSnapshot counters;
    EXPECT_FALSE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));

    // Each decode error must increment corrupted exactly once, regardless of interleaved drops.
    postMetric(3U, 1U);
    postMetric(1U, 1U);
    postMetric(3U, 1U);
    postMetric(3U, 1U);

    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(3U, counters.counters.corruptedFrames);
    EXPECT_EQ(0U, counters.counters.droppedFrames);

    gst_object_unref(source);
}

TEST(RialtoMetricsTest, ReturnsLatestSnapshotForSessionAndSource)
{
    RialtoMetrics metrics = makeMetrics();
    metrics.updateFrameCounters(7, 11, CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 1, 2, 3}, 4});
    metrics.updateFrameCounters(7, 11, CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 5, 6, 7}, 8});

    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(5U, counters.counters.renderedFrames);
    EXPECT_EQ(6U, counters.counters.droppedFrames);
    EXPECT_EQ(7U, counters.counters.corruptedFrames);
    EXPECT_EQ(8U, counters.timestamp);
    EXPECT_FALSE(metrics.getFrameCounters(7, 12, MediaSourceType::VIDEO, counters));
}

TEST(RialtoMetricsTest, UpdatingSinkStatsUsesServerTimestampAndPreservesCorruption)
{
    RialtoMetrics metrics = makeMetrics();
    metrics.updateFrameCounters(7, 11, CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 1, 2, 3}, 4});
    metrics.updateSinkStats(7, 11, 9, 6);

    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(9U, counters.counters.renderedFrames);
    EXPECT_EQ(6U, counters.counters.droppedFrames);
    EXPECT_EQ(3U, counters.counters.corruptedFrames);
    EXPECT_GT(counters.timestamp, 0U);

    const std::uint64_t lastTimestamp{counters.timestamp};
    metrics.updateSinkStats(7, 11, 0, 0);
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(9U, counters.counters.renderedFrames);
    EXPECT_EQ(6U, counters.counters.droppedFrames);
    EXPECT_EQ(3U, counters.counters.corruptedFrames);
    EXPECT_GE(counters.timestamp, lastTimestamp);
}

TEST(RialtoMetricsTest, GetFrameCountersRefreshesCacheFromSinkStatsAndKeepsCorruptedFrames)
{
    RialtoMetrics metrics = makeMetrics(
        [](const MediaSourceType &, std::uint64_t &rendered, std::uint64_t &dropped)
        {
            rendered = 20;
            dropped = 5;
            return true;
        });
    metrics.updateFrameCounters(7, 11, CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 1, 2, 3}, 4});

    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(20U, counters.counters.renderedFrames);
    EXPECT_EQ(5U, counters.counters.droppedFrames);
    EXPECT_EQ(3U, counters.counters.corruptedFrames);
}

TEST(RialtoMetricsTest, GetFrameCountersRequestsSinkStatsForRequestedSourceType)
{
    MediaSourceType requestedType{MediaSourceType::UNKNOWN};
    RialtoMetrics metrics = makeMetrics(
        [&requestedType](const MediaSourceType &type, std::uint64_t &rendered, std::uint64_t &dropped)
        {
            requestedType = type;
            rendered = 20;
            dropped = 5;
            return true;
        });
    metrics.updateFrameCounters(7, 11, CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 1, 2, 3}, 4});

    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::AUDIO, counters));
    EXPECT_EQ(MediaSourceType::AUDIO, requestedType);
}

TEST(RialtoMetricsTest, GetFrameCountersRetainsCachedCountsWhenSinkStatsUnavailable)
{
    RialtoMetrics metrics = makeMetrics([](const MediaSourceType &, std::uint64_t &, std::uint64_t &) { return false; });
    metrics.updateFrameCounters(7, 11, CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 1, 2, 3}, 4});

    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(1U, counters.counters.renderedFrames);
    EXPECT_EQ(2U, counters.counters.droppedFrames);
}

TEST(RialtoMetricsTest, FrameCountersNeverDecrease)
{
    RialtoMetrics metrics = makeMetrics();
    metrics.updateFrameCounters(7, 11,
                                CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 10, 5, 3}, 100});
    metrics.updateFrameCounters(7, 11, CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 8, 4, 2}, 90});
    metrics.updateSinkStats(7, 11, 7, 3);

    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(10U, counters.counters.renderedFrames);
    EXPECT_EQ(5U, counters.counters.droppedFrames);
    EXPECT_EQ(3U, counters.counters.corruptedFrames);
}

TEST(RialtoMetricsTest, ConcurrentQueriesReadConsistentSnapshots)
{
    constexpr int32_t kSessionId{3};
    constexpr int32_t kSourceId{9};
    constexpr std::uint64_t kIterations{10000};
    constexpr unsigned int kReaderCount{4};

    RialtoMetrics metrics = makeMetrics();
    metrics.updateFrameCounters(kSessionId, kSourceId,
                                CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), 0, 1, 2}, 3});

    std::atomic<unsigned int> ready{0};
    std::atomic<bool> start{false};
    std::atomic<bool> snapshotsConsistent{true};
    std::vector<std::thread> readers;

    for (unsigned int reader = 0; reader < kReaderCount; ++reader)
    {
        readers.emplace_back(
            [&]()
            {
                ++ready;
                while (!start.load())
                {
                    std::this_thread::yield();
                }

                for (std::uint64_t i = 0; i < kIterations; ++i)
                {
                    CounterSnapshot counters;
                    if (!metrics.getFrameCounters(kSessionId, kSourceId, MediaSourceType::VIDEO, counters) ||
                        counters.counters.droppedFrames != counters.counters.renderedFrames + 1 ||
                        counters.counters.corruptedFrames != counters.counters.renderedFrames + 2 ||
                        counters.timestamp != counters.counters.renderedFrames + 3)
                    {
                        snapshotsConsistent = false;
                        return;
                    }
                }
            });
    }

    std::thread writer(
        [&]()
        {
            ++ready;
            while (!start.load())
            {
                std::this_thread::yield();
            }

            for (std::uint64_t i = 1; i <= kIterations; ++i)
            {
                metrics.updateFrameCounters(kSessionId, kSourceId,
                                            CounterSnapshot{{static_cast<uint32_t>(sizeof(VideoFrameCounters)), i,
                                                             i + 1, i + 2},
                                                            i + 3});
            }
        });

    while (ready.load() != kReaderCount + 1)
    {
        std::this_thread::yield();
    }
    start = true;

    writer.join();
    for (auto &reader : readers)
    {
        reader.join();
    }

    EXPECT_TRUE(snapshotsConsistent.load());
}

TEST(RialtoMetricsTest, RapidBusBurstOfValidAndInvalidMessagesLeavesStateConsistent)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    GstBus *bus = gst_bus_new();
    ASSERT_NE(nullptr, bus);

    RialtoMetrics metrics = makeMetrics();
    metrics.setSessionId(7);
    metrics.getElementToSourceMapper()->RegisterElement(source, 7U, 11U);

    constexpr int kMessageCount = 200;
    for (int i = 0; i < kMessageCount; ++i)
    {
        GstStructure *structure = nullptr;
        if (i % 2 == 0)
        {
            structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 3U, "observation-kind",
                                          G_TYPE_UINT, 1U, nullptr);
        }
        else
        {
            structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 9U, "observation-kind",
                                          G_TYPE_UINT, 1U, nullptr);
        }
        ASSERT_NE(nullptr, structure);
        ASSERT_TRUE(gst_bus_post(bus, gst_message_new_element(GST_OBJECT(source), structure)));
    }

    int parsedCount = 0;
    int receivedCount = 0;
    while (GstMessage *message = gst_bus_timed_pop_filtered(bus, 0, GST_MESSAGE_ELEMENT))
    {
        const bool isValid = (receivedCount % 2 == 0);
        const auto parsed = metrics.onMetricMessage(message);
        gst_message_unref(message);
        EXPECT_EQ(isValid, parsed.has_value());
        if (parsed.has_value())
        {
            ++parsedCount;
        }
        ++receivedCount;
    }

    EXPECT_EQ(kMessageCount, receivedCount);
    EXPECT_EQ(kMessageCount / 2, parsedCount);

    CounterSnapshot counters;
    ASSERT_TRUE(metrics.getFrameCounters(7, 11, MediaSourceType::VIDEO, counters));
    EXPECT_EQ(static_cast<std::uint64_t>(kMessageCount / 2), counters.counters.corruptedFrames);
    EXPECT_EQ(0U, counters.counters.droppedFrames);

    gst_object_unref(bus);
    gst_object_unref(source);
}

TEST(ValidateMediaPipelineMetricTest, AcceptsValidMediaPipelineMetricStructureName)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_OK, result);
}

TEST(ValidateMediaPipelineMetricTest, ReusedOutputDoesNotKeepOptionalFieldsFromPreviousMessage)
{
    gst_init(nullptr, nullptr);

    GstStructure *episode = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                              G_TYPE_UINT, 3U, "pts-ns", G_TYPE_INT64, gint64{9001}, "duration-ns",
                                              G_TYPE_UINT64, guint64{5000}, nullptr);
    GstStructure *occurrence = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                 G_TYPE_UINT, 1U, nullptr);
    ASSERT_NE(nullptr, episode);
    ASSERT_NE(nullptr, occurrence);

    MetricEvent out;
    EXPECT_EQ(GST_FLOW_OK, validateMetric(episode, out));
    ASSERT_TRUE(out.presentationTimeStampNs.has_value());
    ASSERT_TRUE(out.durationNs.has_value());

    EXPECT_EQ(GST_FLOW_OK, validateMetric(occurrence, out));
    EXPECT_EQ(MetricPhase::OCCURRENCE, out.phase);
    EXPECT_FALSE(out.presentationTimeStampNs.has_value());
    EXPECT_FALSE(out.durationNs.has_value());
    EXPECT_FALSE(out.count.has_value());

    gst_structure_free(episode);
    gst_structure_free(occurrence);
}

TEST(ValidateMediaPipelineMetricTest, RejectsStructureNamedMetric)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new_empty("metric");
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsStructureNamedLegacyMetric)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new_empty("legacy-metric");
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsNullStructure)
{
    MetricEvent out;
    GstFlowReturn result = validateMetric(nullptr, out);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsMissingMetricField)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new_empty("media-pipeline-metric");
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsMetricFieldWithWrongType)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_INT64, gint64{5}, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, AcceptsAllValidMetricValuesOneToSeven)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    for (guint metricVal = 1; metricVal <= 7; ++metricVal)
    {
        GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, metricVal,
                                                    "observation-kind", G_TYPE_UINT, 1U, nullptr);
        ASSERT_NE(nullptr, structure);

        GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
        ASSERT_NE(nullptr, message);

        const GstStructure *msgStructure = gst_message_get_structure(message);
        ASSERT_NE(nullptr, msgStructure);

        MetricEvent out;
        GstFlowReturn result = validateMetric(msgStructure, out);

        gst_message_unref(message);

        EXPECT_EQ(GST_FLOW_OK, result) << "Failed for metric value " << metricVal;
        EXPECT_EQ(metricVal, static_cast<uint32_t>(out.type))
            << "Metric value not correctly stored for value " << metricVal;
    }

    gst_object_unref(source);
}

TEST(ValidateMediaPipelineMetricTest, RejectsMetricValueZero)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 0U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsMetricValueEight)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 8U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsMetricValueTwoFiftFive)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 255U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsMissingObservationPhaseField)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsObservationPhaseFieldWithWrongType)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_INT64, gint64{1}, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, AcceptsAllValidObservationPhaseValues)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    for (guint kindVal = 1; kindVal <= 3; ++kindVal)
    {
        GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U,
                                                    "observation-kind", G_TYPE_UINT, kindVal, nullptr);
        ASSERT_NE(nullptr, structure);

        GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
        ASSERT_NE(nullptr, message);

        const GstStructure *msgStructure = gst_message_get_structure(message);
        ASSERT_NE(nullptr, msgStructure);

        MetricEvent out;
        GstFlowReturn result = validateMetric(msgStructure, out);

        gst_message_unref(message);

        EXPECT_EQ(GST_FLOW_OK, result) << "Failed for observation-kind value " << kindVal;
        EXPECT_EQ(kindVal, static_cast<uint32_t>(out.phase))
            << "Observation-kind value not correctly stored for value " << kindVal;
    }

    gst_object_unref(source);
}

TEST(ValidateMediaPipelineMetricTest, RejectsObservationPhaseValueZero)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 0U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

TEST(ValidateMediaPipelineMetricTest, RejectsObservationPhaseValueFour)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 4U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

namespace
{
std::string validateAndCaptureWarnings(const GstStructure *structure, GstFlowReturn &result)
{
    std::string logs;
    firebolt::rialto::logging::setLogHandler(
        RIALTO_COMPONENT_SERVER,
        [&logs](RIALTO_DEBUG_LEVEL level, const char *, int, const char *, const char *message, std::size_t messageLen)
        {
            if (level == RIALTO_DEBUG_LEVEL_WARNING)
            {
                logs.append(message, messageLen);
                logs.append("\n");
            }
        },
        true);

    MetricEvent out;
    result = validateMetric(structure, out);
    firebolt::rialto::logging::setLogHandler(RIALTO_COMPONENT_SERVER, nullptr, false);
    return logs;
}
void expectRejectedWithWarning(GstStructure *structure)
{
    ASSERT_NE(nullptr, structure);
    GstFlowReturn result{GST_FLOW_OK};
    const std::string logs = validateAndCaptureWarnings(structure, result);
    gst_structure_free(structure);
    EXPECT_EQ(GST_FLOW_ERROR, result);
    EXPECT_FALSE(logs.empty());
}
} // namespace

TEST(ValidateMediaPipelineMetricLoggingTest, EveryRejectionPathLogsWarning)
{
    gst_init(nullptr, nullptr);

    expectRejectedWithWarning(gst_structure_new_empty("metric"));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "observation-kind", G_TYPE_UINT, 1U, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_STRING, "1",
                                                "observation-kind", G_TYPE_UINT, 1U, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 0U, "observation-kind",
                                                G_TYPE_UINT, 1U, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_STRING, "1", nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 0U, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, "pts-ns", G_TYPE_UINT, 5U, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 2U, "duration-ns", G_TYPE_INT64, gint64{5}, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 2U, "count", G_TYPE_INT64, gint64{5}, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, "duration-ns", G_TYPE_UINT64, guint64{1}, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, "count", G_TYPE_UINT64, guint64{1}, nullptr));
    expectRejectedWithWarning(gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 7U, "observation-kind",
                                                G_TYPE_UINT, 3U, "count", G_TYPE_UINT64, guint64{1}, nullptr));
}

TEST(ValidateMediaPipelineMetricLoggingTest, WrongTypeLogsExpectedAndActualType)
{
    gst_init(nullptr, nullptr);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_STRING, "1", nullptr);
    ASSERT_NE(nullptr, structure);

    GstFlowReturn result{GST_FLOW_OK};
    const std::string logs = validateAndCaptureWarnings(structure, result);
    gst_structure_free(structure);

    EXPECT_EQ(GST_FLOW_ERROR, result);
    EXPECT_NE(std::string::npos, logs.find("field 'metric' has wrong type, expected G_TYPE_UINT, actual gchararray"));
}

TEST(ValidateMediaPipelineMetricLoggingTest, WrongPtsTypeLogsExpectedAndActualType)
{
    gst_init(nullptr, nullptr);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, "pts-ns", G_TYPE_UINT, 5U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstFlowReturn result{GST_FLOW_OK};
    const std::string logs = validateAndCaptureWarnings(structure, result);
    gst_structure_free(structure);

    EXPECT_EQ(GST_FLOW_ERROR, result);
    EXPECT_NE(std::string::npos, logs.find("field 'pts-ns' has wrong type, expected G_TYPE_INT64, actual guint"));
}

TEST(ValidateMediaPipelineMetricLoggingTest, OutOfRangeMetricLogsRejectedValue)
{
    gst_init(nullptr, nullptr);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 9U, "observation-kind",
                                                G_TYPE_UINT, 1U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstFlowReturn result{GST_FLOW_OK};
    const std::string logs = validateAndCaptureWarnings(structure, result);
    gst_structure_free(structure);

    EXPECT_EQ(GST_FLOW_ERROR, result);
    EXPECT_NE(std::string::npos, logs.find("field 'metric' value 9 is outside valid range"));
}

TEST(ElementToSourceMapperTest, UnregisterElementRemovesOnlyThatElement)
{
    gst_init(nullptr, nullptr);

    GstElement *first = gst_pipeline_new("first-element");
    GstElement *second = gst_pipeline_new("second-element");
    ASSERT_NE(nullptr, first);
    ASSERT_NE(nullptr, second);

    RialtoMetrics metrics = makeMetrics();
    ElementToSourceMapper *mapper = metrics.getElementToSourceMapper();
    mapper->RegisterElement(first, 1U, 2U);
    mapper->RegisterElement(second, 3U, 4U);

    mapper->UnregisterElement(first);

    uint32_t sessionId{0};
    uint32_t sourceId{0};
    EXPECT_FALSE(mapper->MapElement(first, sessionId, sourceId));
    EXPECT_TRUE(mapper->MapElement(second, sessionId, sourceId));
    EXPECT_EQ(3U, sessionId);
    EXPECT_EQ(4U, sourceId);

    gst_object_unref(first);
    gst_object_unref(second);
}

TEST(ElementToSourceMapperTest, UnregisterAllElementsClearsEveryMapping)
{
    gst_init(nullptr, nullptr);

    GstElement *first = gst_pipeline_new("first-element");
    GstElement *second = gst_pipeline_new("second-element");
    ASSERT_NE(nullptr, first);
    ASSERT_NE(nullptr, second);

    RialtoMetrics metrics = makeMetrics();
    ElementToSourceMapper *mapper = metrics.getElementToSourceMapper();
    mapper->RegisterElement(first, 1U, 2U);
    mapper->RegisterElement(second, 3U, 4U);

    mapper->UnregisterAllElements();

    uint32_t sessionId{0};
    uint32_t sourceId{0};
    EXPECT_FALSE(mapper->MapElement(first, sessionId, sourceId));
    EXPECT_FALSE(mapper->MapElement(second, sessionId, sourceId));

    gst_object_unref(first);
    gst_object_unref(second);
}

TEST(ElementToSourceMapperTest, NullElementsAreIgnoredAndUnknownElementIsNoOp)
{
    gst_init(nullptr, nullptr);

    GstElement *registered = gst_pipeline_new("registered-element");
    GstElement *unknown = gst_pipeline_new("unknown-element");
    ASSERT_NE(nullptr, registered);
    ASSERT_NE(nullptr, unknown);

    RialtoMetrics metrics = makeMetrics();
    ElementToSourceMapper *mapper = metrics.getElementToSourceMapper();
    mapper->RegisterElement(nullptr, 1U, 2U);
    mapper->RegisterElement(registered, 3U, 4U);

    uint32_t sessionId{0};
    uint32_t sourceId{0};
    EXPECT_FALSE(mapper->MapElement(nullptr, sessionId, sourceId));
    mapper->UnregisterElement(nullptr);
    mapper->UnregisterElement(unknown);
    EXPECT_TRUE(mapper->MapElement(registered, sessionId, sourceId));
    EXPECT_EQ(3U, sessionId);
    EXPECT_EQ(4U, sourceId);

    gst_object_unref(registered);
    gst_object_unref(unknown);
}

TEST(RialtoMetricsTest, OnMetricMessageIgnoresNullAndUnrelatedMessages)
{
    gst_init(nullptr, nullptr);

    RialtoMetrics metrics = makeMetrics();
    EXPECT_FALSE(metrics.onMetricMessage(nullptr).has_value());

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);

    GstMessage *eosMessage = gst_message_new_eos(GST_OBJECT(source));
    ASSERT_NE(nullptr, eosMessage);
    EXPECT_FALSE(metrics.onMetricMessage(eosMessage).has_value());
    gst_message_unref(eosMessage);

    GstMessage *otherMessage = gst_message_new_element(GST_OBJECT(source), gst_structure_new_empty("other-message"));
    gst_object_unref(source);
    ASSERT_NE(nullptr, otherMessage);
    EXPECT_FALSE(metrics.onMetricMessage(otherMessage).has_value());
    gst_message_unref(otherMessage);
}

TEST(RialtoMetricsTest, FutureMessageTimestampFallsBackToCurrentTime)
{
    gst_init(nullptr, nullptr);

    auto monotonicNowNs = []()
    {
        return static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch())
                .count());
    };

    GstElement *source = gst_pipeline_new("metrics-source");
    ASSERT_NE(nullptr, source);
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 3U, "observation-kind",
                                                G_TYPE_UINT, 2U, nullptr);
    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    gst_object_unref(source);
    ASSERT_NE(nullptr, message);

    constexpr std::uint64_t kOneHourNs{3600000000000ULL};
    const std::uint64_t beforeNs = monotonicNowNs();
    GST_MESSAGE_TIMESTAMP(message) = beforeNs + kOneHourNs;

    RialtoMetrics metrics = makeMetrics();
    const auto parsed = metrics.onMetricMessage(message);
    const std::uint64_t afterNs = monotonicNowNs();
    gst_message_unref(message);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_GE(parsed->observedAtMonotonicNs, beforeNs);
    EXPECT_LE(parsed->observedAtMonotonicNs, afterNs);
}

TEST(RialtoMetricsTest, MetricFromNonElementSourceKeepsDefaultSessionAndSource)
{
    gst_init(nullptr, nullptr);

    GstObject *bus = GST_OBJECT(gst_bus_new());
    ASSERT_NE(nullptr, bus);
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, nullptr);
    GstMessage *message = gst_message_new_application(bus, structure);
    gst_object_unref(bus);
    ASSERT_NE(nullptr, message);

    RialtoMetrics metrics = makeMetrics();
    metrics.setSessionId(7);
    const auto parsed = metrics.onMetricMessage(message);
    gst_message_unref(message);

    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(0, parsed->sourceId);
    EXPECT_EQ(MetricType::VIDEO_FRAME_DROP, parsed->type);
}

TEST(ValidateMediaPipelineMetricTest, RejectsCountValueZero)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 7U, "observation-kind",
                                                G_TYPE_UINT, 2U, "count", G_TYPE_UINT64, guint64{0}, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}

static GstFlowReturn validateOwnedStructure(GstStructure *structure, MetricEvent &out)
{
    gst_init(nullptr, nullptr);
    GstElement *source = gst_pipeline_new("test-source");
    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    const GstStructure *msgStructure = gst_message_get_structure(message);
    GstFlowReturn result = validateMetric(msgStructure, out);
    gst_message_unref(message);
    gst_object_unref(source);
    return result;
}

TEST(ValidateMediaPipelineMetricTest, AcceptsPtsNsAsInt64IncludingZeroAndNegative)
{
    for (gint64 pts : {gint64{0}, gint64{-1000}, gint64{1000000}})
    {
        GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U,
                                                    "observation-kind", G_TYPE_UINT, 1U, "pts-ns", G_TYPE_INT64, pts,
                                                    nullptr);
        MetricEvent out;
        EXPECT_EQ(GST_FLOW_OK, validateOwnedStructure(structure, out));
        ASSERT_TRUE(out.presentationTimeStampNs.has_value());
        EXPECT_EQ(pts, *out.presentationTimeStampNs);
    }
}

TEST(ValidateMediaPipelineMetricTest, RejectsPtsNsWithWrongType)
{
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 1U, "pts-ns", G_TYPE_UINT64, guint64{5}, nullptr);
    MetricEvent out;
    EXPECT_EQ(GST_FLOW_ERROR, validateOwnedStructure(structure, out));
}

TEST(ValidateMediaPipelineMetricTest, AcceptsDurationNsAsUint64)
{
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 6U, "observation-kind",
                                                G_TYPE_UINT, 3U, "duration-ns", G_TYPE_UINT64, guint64{250000}, nullptr);
    MetricEvent out;
    EXPECT_EQ(GST_FLOW_OK, validateOwnedStructure(structure, out));
    ASSERT_TRUE(out.durationNs.has_value());
    EXPECT_EQ(250000U, *out.durationNs);
}

TEST(ValidateMediaPipelineMetricTest, RejectsDurationNsWithWrongType)
{
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 6U, "observation-kind",
                                                G_TYPE_UINT, 3U, "duration-ns", G_TYPE_INT64, gint64{250000}, nullptr);
    MetricEvent out;
    EXPECT_EQ(GST_FLOW_ERROR, validateOwnedStructure(structure, out));
}

TEST(ValidateMediaPipelineMetricTest, AcceptsCountValuesAboveOne)
{
    for (guint64 count : {guint64{5}, guint64{1000}})
    {
        GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 5U,
                                                    "observation-kind", G_TYPE_UINT, 3U, "count", G_TYPE_UINT64, count,
                                                    nullptr);
        MetricEvent out;
        EXPECT_EQ(GST_FLOW_OK, validateOwnedStructure(structure, out));
        ASSERT_TRUE(out.count.has_value());
        EXPECT_EQ(count, *out.count);
    }
}

TEST(ValidateMediaPipelineMetricTest, RejectsCountWithWrongType)
{
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 5U, "observation-kind",
                                                G_TYPE_UINT, 3U, "count", G_TYPE_UINT, 4U, nullptr);
    MetricEvent out;
    EXPECT_EQ(GST_FLOW_ERROR, validateOwnedStructure(structure, out));
}

TEST(ValidateMediaPipelineMetricTest, AcceptsEpisodeResolvedWithCountForVideoFrameRepeat)
{
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 5U, "observation-kind",
                                                G_TYPE_UINT, 3U, "count", G_TYPE_UINT64, guint64{4}, nullptr);
    MetricEvent out;
    EXPECT_EQ(GST_FLOW_OK, validateOwnedStructure(structure, out));
}

TEST(ValidateMediaPipelineMetricTest, AcceptsEpisodeResolvedWithDurationForAudioGap)
{
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 6U, "observation-kind",
                                                G_TYPE_UINT, 3U, "duration-ns", G_TYPE_UINT64, guint64{100}, nullptr);
    MetricEvent out;
    EXPECT_EQ(GST_FLOW_OK, validateOwnedStructure(structure, out));
}

TEST(ValidateMediaPipelineMetricTest, RejectsBufferUnderflowEpisodeResolvedWithCount)
{
    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 7U, "observation-kind",
                                                G_TYPE_UINT, 3U, "count", G_TYPE_UINT64, guint64{2}, nullptr);
    MetricEvent out;
    EXPECT_EQ(GST_FLOW_ERROR, validateOwnedStructure(structure, out));
}

TEST(ValidateMediaPipelineMetricTest, RejectsObservationPhaseValueTwoFiftFive)
{
    gst_init(nullptr, nullptr);

    GstElement *source = gst_pipeline_new("test-source");
    ASSERT_NE(nullptr, source);

    GstStructure *structure = gst_structure_new("media-pipeline-metric", "metric", G_TYPE_UINT, 1U, "observation-kind",
                                                G_TYPE_UINT, 255U, nullptr);
    ASSERT_NE(nullptr, structure);

    GstMessage *message = gst_message_new_element(GST_OBJECT(source), structure);
    ASSERT_NE(nullptr, message);

    const GstStructure *msgStructure = gst_message_get_structure(message);
    ASSERT_NE(nullptr, msgStructure);

    MetricEvent out;
    GstFlowReturn result = validateMetric(msgStructure, out);

    gst_message_unref(message);
    gst_object_unref(source);

    EXPECT_EQ(GST_FLOW_ERROR, result);
}
