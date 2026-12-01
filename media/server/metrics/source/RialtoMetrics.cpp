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
#include "IGlibWrapper.h"
#include "IGstWrapper.h"
#include "RialtoLogging.h"
#include <algorithm>
#include <chrono>
#include <cstring>
#include <gst/gst.h>
#include <limits>
#include <mutex>
#include <unordered_map>

namespace firebolt::rialto::server
{
class ElementToSourceMapperImpl : public ElementToSourceMapper
{
private:
    std::unordered_map<uintptr_t, std::pair<uint32_t, uint32_t>> m_elementMap;
    mutable std::mutex m_mapMutex;

public:
    ElementToSourceMapperImpl() : m_elementMap(), m_mapMutex()
    {
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "ElementToSourceMapperImpl created");
    }

    virtual ~ElementToSourceMapperImpl()
    {
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "ElementToSourceMapperImpl destroyed");
    }

    void RegisterElement(GstElement *element, uint32_t session_id, uint32_t source_id) override
    {
        if (!element)
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                            "ElementToSourceMapperImpl::RegisterElement: null element provided");
            return;
        }

        std::lock_guard<std::mutex> lock(m_mapMutex);
        uintptr_t elementKey = reinterpret_cast<uintptr_t>(element);
        m_elementMap[elementKey] = std::make_pair(session_id, source_id);
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "ElementToSourceMapperImpl::RegisterElement: registered element %p with session_id %u, source_id %u",
                         element, session_id, source_id);
    }

    bool MapElement(GstElement *element, uint32_t &out_session_id, uint32_t &out_source_id) override
    {
        if (!element)
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ElementToSourceMapperImpl::MapElement: null element provided");
            return false;
        }

        std::lock_guard<std::mutex> lock(m_mapMutex);
        uintptr_t elementKey = reinterpret_cast<uintptr_t>(element);
        auto it = m_elementMap.find(elementKey);

        if (it == m_elementMap.end())
        {
            RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                             "ElementToSourceMapperImpl::MapElement: element %p not found in map", element);
            return false;
        }

        out_session_id = it->second.first;
        out_source_id = it->second.second;
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                         "ElementToSourceMapperImpl::MapElement: mapped element %p to session_id %u, source_id %u",
                         element, out_session_id, out_source_id);
        return true;
    }

    void UnregisterElement(GstElement *element) override
    {
        if (!element)
        {
            return;
        }

        std::lock_guard<std::mutex> lock(m_mapMutex);
        if (m_elementMap.erase(reinterpret_cast<uintptr_t>(element)) > 0)
        {
            RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                             "ElementToSourceMapperImpl::UnregisterElement: removed element %p", element);
        }
    }

    void UnregisterAllElements() override
    {
        std::lock_guard<std::mutex> lock(m_mapMutex);
        m_elementMap.clear();
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "ElementToSourceMapperImpl::UnregisterAllElements: map cleared");
    }
};

namespace
{
std::uint64_t getMonotonicTimestampNs()
{
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

std::int64_t getUnixTimestampNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}
} // namespace

MetricPhase convertObservationKind(std::uint32_t observationKind)
{
    switch (observationKind)
    {
    case 1U:
        return MetricPhase::OCCURRENCE;
    case 2U:
        return MetricPhase::EPISODE_STARTED;
    case 3U:
        return MetricPhase::EPISODE_RESOLVED;
    default:
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "convertObservationKind: unhandled southbound observation-kind value %u, defaulting to OCCURRENCE",
                        observationKind);
        return MetricPhase::OCCURRENCE;
    }
}

RialtoMetrics::RialtoMetrics(SinkStatsGetter getSinkStats, std::shared_ptr<wrappers::IGstWrapper> gstWrapper,
                             std::shared_ptr<wrappers::IGlibWrapper> glibWrapper)
    : m_elementToSourceMapper(std::make_unique<ElementToSourceMapperImpl>()), m_getSinkStats(std::move(getSinkStats)),
      m_gstWrapper(gstWrapper ? std::move(gstWrapper) : wrappers::IGstWrapperFactory::getFactory()->getGstWrapper()),
      m_glibWrapper(glibWrapper ? std::move(glibWrapper) : wrappers::IGlibWrapperFactory::getFactory()->getGlibWrapper())
{
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics created");
}

RialtoMetrics::~RialtoMetrics()
{
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics destroyed");
}

void RialtoMetrics::setSessionId(int32_t sessionId)
{
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::setSessionId sessionId: %d", sessionId);
    std::lock_guard<std::mutex> lock{m_counterMutex};
    m_sessionId = sessionId;
}

std::optional<MetricEvent> RialtoMetrics::onMetricMessage(GstMessage *message)
{
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::onMetricMessage received message: %p", message);
    if (!message)
    {
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::onMetricMessage ignored null message");
        return std::nullopt;
    }

    const GstStructure *structure = m_gstWrapper->gstMessageGetStructure(message);
    if (!structure)
    {
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::onMetricMessage ignored message without structure");
        return std::nullopt;
    }

    if (!m_gstWrapper->gstStructureHasName(structure, "media-pipeline-metric"))
    {
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                         "RialtoMetrics::onMetricMessage ignored non-media-pipeline-metric message");
        return std::nullopt;
    }

    // Validate the metric message; the session/source pair is resolved once here and reused for the counter cache key.
    MetricEvent parsedMessage;
    int32_t sessionId = 0;
    GstFlowReturn validationResult = validateMediaPipelineMetric(*m_gstWrapper, *m_glibWrapper, structure, parsedMessage,
                                                                 message, m_elementToSourceMapper.get(), &sessionId);

    if (validationResult != GST_FLOW_OK)
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "RialtoMetrics::onMetricMessage validation failed for metric message");
        return std::nullopt;
    }

    // The GstMessage timestamp is taken from a monotonic clock when the message was posted on the bus. Unix time is
    // derived with the same offset so both observed-at values describe one instant. If the timestamp is invalid or in
    // the future, the current time is used instead.
    const std::uint64_t nowMonotonicNs = getMonotonicTimestampNs();
    const std::int64_t nowUnixNs = getUnixTimestampNs();
    const GstClockTime messageTimestamp = GST_MESSAGE_TIMESTAMP(message);
    if (GST_CLOCK_TIME_IS_VALID(messageTimestamp) && messageTimestamp <= nowMonotonicNs)
    {
        parsedMessage.observedAtMonotonicNs = messageTimestamp;
        parsedMessage.observedAtUnixNs = nowUnixNs - static_cast<std::int64_t>(nowMonotonicNs - messageTimestamp);
    }
    else
    {
        parsedMessage.observedAtMonotonicNs = nowMonotonicNs;
        parsedMessage.observedAtUnixNs = nowUnixNs;
    }

    // Counted after validation, so rejected messages never reach the counters.
    if (parsedMessage.type == MetricType::VIDEO_DECODE_ERROR && parsedMessage.phase == MetricPhase::OCCURRENCE)
    {
        std::lock_guard<std::mutex> lock{m_counterMutex};
        ++m_counterCache[{sessionId, parsedMessage.sourceId}].counters.corruptedFrames;
    }
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::onMetricMessage validated metric: %u, observation_kind: %u, session_id: %d, source_id: %d",
                     static_cast<uint32_t>(parsedMessage.type), static_cast<uint32_t>(parsedMessage.phase), sessionId,
                     parsedMessage.sourceId);

    return parsedMessage;
}

void RialtoMetrics::updateFrameCounters(int32_t sessionId, int32_t sourceId, const CounterSnapshot &snapshot)
{
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                     "RialtoMetrics::updateFrameCounters sessionId: %d, sourceId: %d, rendered: %llu, dropped: %llu, "
                     "corrupted: %llu, timestamp: %llu",
                     sessionId, sourceId,
                     static_cast<unsigned long long>(snapshot.counters.renderedFrames),  // NOLINT(runtime/int)
                     static_cast<unsigned long long>(snapshot.counters.droppedFrames),   // NOLINT(runtime/int)
                     static_cast<unsigned long long>(snapshot.counters.corruptedFrames), // NOLINT(runtime/int)
                     static_cast<unsigned long long>(snapshot.timestamp));               // NOLINT(runtime/int)
    std::lock_guard<std::mutex> lock{m_counterMutex};
    auto &current = m_counterCache[{sessionId, sourceId}];
    current.counters.renderedFrames = std::max(current.counters.renderedFrames, snapshot.counters.renderedFrames);
    current.counters.droppedFrames = std::max(current.counters.droppedFrames, snapshot.counters.droppedFrames);
    current.counters.corruptedFrames = std::max(current.counters.corruptedFrames, snapshot.counters.corruptedFrames);
    current.timestamp = snapshot.timestamp;
}

void RialtoMetrics::updateSinkStats(int32_t sessionId, int32_t sourceId, std::uint64_t renderedFrames,
                                    std::uint64_t droppedFrames)
{
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                     "RialtoMetrics::updateSinkStats sessionId: %d, sourceId: %d, rendered: %llu, dropped: %llu",
                     sessionId, sourceId, static_cast<unsigned long long>(renderedFrames), // NOLINT(runtime/int)
                     static_cast<unsigned long long>(droppedFrames));                      // NOLINT(runtime/int)
    std::lock_guard<std::mutex> lock{m_counterMutex};
    auto &counters = m_counterCache[{sessionId, sourceId}];
    counters.counters.renderedFrames = std::max(counters.counters.renderedFrames, renderedFrames);
    counters.counters.droppedFrames = std::max(counters.counters.droppedFrames, droppedFrames);
    counters.timestamp = getMonotonicTimestampNs();
}

bool RialtoMetrics::getFrameCounters(int32_t sessionId, int32_t sourceId, const MediaSourceType &mediaSourceType,
                                     CounterSnapshot &snapshot)
{
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::getFrameCounters sessionId: %d, sourceId: %d", sessionId,
                     sourceId);
    refreshFrameCounters(sessionId, sourceId, mediaSourceType);

    bool found = false;
    {
        std::lock_guard<std::mutex> lock{m_counterMutex};
        const auto it = m_counterCache.find({sessionId, sourceId});
        if (it != m_counterCache.end())
        {
            snapshot = it->second;
            found = true;
        }
    }
    if (!found)
    {
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::getFrameCounters no snapshot found");
        return false;
    }

    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "RialtoMetrics::getFrameCounters found rendered: %llu, dropped: %llu, corrupted: %llu, timestamp: %llu",
                     static_cast<unsigned long long>(snapshot.counters.renderedFrames),  // NOLINT(runtime/int)
                     static_cast<unsigned long long>(snapshot.counters.droppedFrames),   // NOLINT(runtime/int)
                     static_cast<unsigned long long>(snapshot.counters.corruptedFrames), // NOLINT(runtime/int)
                     static_cast<unsigned long long>(snapshot.timestamp));               // NOLINT(runtime/int)
    return true;
}

bool RialtoMetrics::refreshFrameCounters(int32_t sessionId, int32_t sourceId, const MediaSourceType &mediaSourceType)
{
    uint64_t renderedFrames{0};
    uint64_t droppedFrames{0};
    if (m_getSinkStats && m_getSinkStats(mediaSourceType, renderedFrames, droppedFrames))
    {
        updateSinkStats(sessionId, sourceId, renderedFrames, droppedFrames);
        return true;
    }

    RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                    "Playback metric sink stats unavailable - retaining cached rendered and dropped counts");
    return false;
}

ElementToSourceMapper *RialtoMetrics::getElementToSourceMapper()
{
    return m_elementToSourceMapper.get();
}

// Validates a "media-pipeline-metric" structure and fills out, which is reset on every call. Checks run in order:
// structure name, metric, observation-kind, optional pts-ns, duration-ns and count, then field combinations. Any
// failure logs a warning and returns GST_FLOW_ERROR, so the caller drops only that message. Session and source IDs are
// filled in last from GST_MESSAGE_SRC(); an unregistered element keeps source 0 rather than rejecting the message.
GstFlowReturn validateMediaPipelineMetric(const GstStructure *msg, MetricEvent &out, GstMessage *gstMessage,
                                          ElementToSourceMapper *mapper, int32_t *outSessionId)
{
    static const std::shared_ptr<wrappers::IGstWrapper> defaultGstWrapper =
        wrappers::IGstWrapperFactory::getFactory()->getGstWrapper();
    static const std::shared_ptr<wrappers::IGlibWrapper> defaultGlibWrapper =
        wrappers::IGlibWrapperFactory::getFactory()->getGlibWrapper();
    return validateMediaPipelineMetric(*defaultGstWrapper, *defaultGlibWrapper, msg, out, gstMessage, mapper,
                                       outSessionId);
}

GstFlowReturn validateMediaPipelineMetric(const wrappers::IGstWrapper &gstWrapper,
                                          const wrappers::IGlibWrapper &glibWrapper, const GstStructure *msg,
                                          MetricEvent &out, GstMessage *gstMessage, ElementToSourceMapper *mapper,
                                          int32_t *outSessionId)
{
    out = MetricEvent{};

    if (!msg)
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: null structure provided");
        return GST_FLOW_ERROR;
    }

    const char *structureName = gstWrapper.gstStructureGetName(msg);
    if (!structureName || strcmp(structureName, "media-pipeline-metric") != 0)
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                        "ValidateMediaPipelineMetric: invalid structure name '%s', expected 'media-pipeline-metric'",
                        structureName ? structureName : "null");
        return GST_FLOW_ERROR;
    }

    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: structure name validation passed");

    // Validate 'metric' field - required, must be G_TYPE_UINT, value in range 1-7
    if (!gstWrapper.gstStructureHasField(msg, "metric"))
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: required field 'metric' is missing");
        return GST_FLOW_ERROR;
    }

    const GValue *metricValue = gstWrapper.gstStructureGetValue(msg, "metric");
    if (!metricValue || !glibWrapper.gValueHolds(metricValue, G_TYPE_UINT))
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                        "ValidateMediaPipelineMetric: field 'metric' has wrong type, expected G_TYPE_UINT, actual %s",
                        metricValue ? glibWrapper.gTypeName(G_VALUE_TYPE(metricValue)) : "null");
        return GST_FLOW_ERROR;
    }

    guint metricVal = glibWrapper.gValueGetUint(metricValue);
    if (metricVal < static_cast<guint>(MetricType::VIDEO_FRAME_DROP) ||
        metricVal > static_cast<guint>(MetricType::BUFFER_UNDERFLOW))
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                        "ValidateMediaPipelineMetric: field 'metric' value %u is outside valid range %u-%u", metricVal,
                        static_cast<guint>(MetricType::VIDEO_FRAME_DROP),
                        static_cast<guint>(MetricType::BUFFER_UNDERFLOW));
        return GST_FLOW_ERROR;
    }

    out.type = static_cast<MetricType>(metricVal);
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                     "ValidateMediaPipelineMetric: southbound metric %u translated to MetricType=%u", metricVal,
                     static_cast<unsigned int>(out.type));

    // Validate 'observation-kind' field - required, must be G_TYPE_UINT, value in {1, 2, 3}
    if (!gstWrapper.gstStructureHasField(msg, "observation-kind"))
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                        "ValidateMediaPipelineMetric: required field 'observation-kind' is missing");
        return GST_FLOW_ERROR;
    }

    const GValue *observationKindValue = gstWrapper.gstStructureGetValue(msg, "observation-kind");
    if (!observationKindValue || !glibWrapper.gValueHolds(observationKindValue, G_TYPE_UINT))
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: field 'observation-kind' has wrong type, expected G_TYPE_UINT, actual %s",
                        observationKindValue ? glibWrapper.gTypeName(G_VALUE_TYPE(observationKindValue)) : "null");
        return GST_FLOW_ERROR;
    }

    guint observationKindVal = glibWrapper.gValueGetUint(observationKindValue);
    if (observationKindVal < static_cast<guint>(MetricPhase::OCCURRENCE) ||
        observationKindVal > static_cast<guint>(MetricPhase::EPISODE_RESOLVED))
    {
        RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                        "ValidateMediaPipelineMetric: field 'observation-kind' value %u is outside valid range %u-%u",
                        observationKindVal, static_cast<guint>(MetricPhase::OCCURRENCE),
                        static_cast<guint>(MetricPhase::EPISODE_RESOLVED));
        return GST_FLOW_ERROR;
    }

    out.phase = convertObservationKind(observationKindVal);
    RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                     "ValidateMediaPipelineMetric: southbound observation-kind %u translated to MetricPhase=%u",
                     observationKindVal, static_cast<unsigned int>(out.phase));

    // Validate 'pts-ns' field - optional, when present must be G_TYPE_INT64
    if (gstWrapper.gstStructureHasField(msg, "pts-ns"))
    {
        const GValue *ptsNsValue = gstWrapper.gstStructureGetValue(msg, "pts-ns");
        if (!ptsNsValue || !glibWrapper.gValueHolds(ptsNsValue, G_TYPE_INT64))
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: field 'pts-ns' has wrong type, expected G_TYPE_INT64, actual %s",
                            ptsNsValue ? glibWrapper.gTypeName(G_VALUE_TYPE(ptsNsValue)) : "null");
            return GST_FLOW_ERROR;
        }

        gint64 ptsNsVal = glibWrapper.gValueGetInt64(ptsNsValue);
        out.presentationTimeStampNs = ptsNsVal;
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                         "ValidateMediaPipelineMetric: pts-ns field validation passed with value %" G_GINT64_FORMAT,
                         ptsNsVal);
    }

    // Validate 'duration-ns' field - optional, when present must be G_TYPE_UINT64 and non-negative
    if (gstWrapper.gstStructureHasField(msg, "duration-ns"))
    {
        const GValue *durationNsValue = gstWrapper.gstStructureGetValue(msg, "duration-ns");
        if (!durationNsValue || !glibWrapper.gValueHolds(durationNsValue, G_TYPE_UINT64))
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: field 'duration-ns' has wrong type, expected G_TYPE_UINT64, actual %s",
                            durationNsValue ? glibWrapper.gTypeName(G_VALUE_TYPE(durationNsValue)) : "null");
            return GST_FLOW_ERROR;
        }

        guint64 durationNsVal = glibWrapper.gValueGetUint64(durationNsValue);
        out.durationNs = durationNsVal;
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                         "ValidateMediaPipelineMetric: duration-ns field validation passed with value %llu",
                         static_cast<unsigned long long>(durationNsVal)); // NOLINT(runtime/int)
    }

    // Validate 'count' field - optional, when present must be G_TYPE_UINT64
    if (gstWrapper.gstStructureHasField(msg, "count"))
    {
        const GValue *countValue = gstWrapper.gstStructureGetValue(msg, "count");
        if (!countValue || !glibWrapper.gValueHolds(countValue, G_TYPE_UINT64))
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: field 'count' has wrong type, expected G_TYPE_UINT64, actual %s",
                            countValue ? glibWrapper.gTypeName(G_VALUE_TYPE(countValue)) : "null");
            return GST_FLOW_ERROR;
        }

        guint64 countVal = glibWrapper.gValueGetUint64(countValue);
        if (countVal < 1)
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: field 'count' must be >= 1, got %llu",
                            static_cast<unsigned long long>(countVal)); // NOLINT(runtime/int)
            return GST_FLOW_ERROR;
        }
        out.count = countVal;
        RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                         "ValidateMediaPipelineMetric: count field validation passed with value %llu",
                         static_cast<unsigned long long>(countVal)); // NOLINT(runtime/int)
    }

    // Semantic field-combination validation
    // Reject OCCURRENCE (observation-kind=1) with duration-ns or count present
    if (observationKindVal == static_cast<guint>(MetricPhase::OCCURRENCE))
    {
        if (gstWrapper.gstStructureHasField(msg, "duration-ns"))
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                            "ValidateMediaPipelineMetric: OCCURRENCE observation-kind cannot have 'duration-ns' field");
            return GST_FLOW_ERROR;
        }
        if (gstWrapper.gstStructureHasField(msg, "count"))
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER,
                            "ValidateMediaPipelineMetric: OCCURRENCE observation-kind cannot have 'count' field");
            return GST_FLOW_ERROR;
        }
    }

    // Reject BUFFER_UNDERFLOW (metric=7) in EPISODE_RESOLVED (observation-kind=3) with count present
    if (metricVal == static_cast<guint>(MetricType::BUFFER_UNDERFLOW) &&
        observationKindVal == static_cast<guint>(MetricPhase::EPISODE_RESOLVED))
    {
        if (gstWrapper.gstStructureHasField(msg, "count"))
        {
            RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: BUFFER_UNDERFLOW metric with "
                                                     "EPISODE_RESOLVED observation-kind cannot have 'count' field");
            return GST_FLOW_ERROR;
        }
    }

    out.sourceId = 0;
    if (outSessionId)
    {
        *outSessionId = 0;
    }
    // Enrichment: Extract source element from GstMessage and map to session_id and source_id in a single lookup
    if (gstMessage && mapper)
    {
        GstObject *sourceObject = GST_MESSAGE_SRC(gstMessage);
        GstElement *sourceElement = gstWrapper.gstIsElement(sourceObject) ? GST_ELEMENT(sourceObject) : nullptr;
        if (sourceElement)
        {
            uint32_t enrichedSessionId = 0;
            uint32_t enrichedSourceId = 0;

            if (mapper->MapElement(sourceElement, enrichedSessionId, enrichedSourceId))
            {
                const int32_t sessionIdForLog = static_cast<int32_t>(enrichedSessionId);
                out.sourceId = static_cast<int32_t>(enrichedSourceId);
                if (outSessionId)
                {
                    *outSessionId = sessionIdForLog;
                }
                RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                                 "ValidateMediaPipelineMetric: enriched message with session_id %d, source_id %d",
                                 sessionIdForLog, out.sourceId);
            }
            else
            {
                RIALTO_LOG_WARN(RIALTO_COMPONENT_SERVER, "ValidateMediaPipelineMetric: failed to map element %p to session/source IDs, continuing with defaults",
                                sourceElement);
            }
        }
        else
        {
            RIALTO_LOG_DEBUG(RIALTO_COMPONENT_SERVER,
                             "ValidateMediaPipelineMetric: no source element available in GstMessage");
        }
    }

    return GST_FLOW_OK;
}

} // namespace firebolt::rialto::server
