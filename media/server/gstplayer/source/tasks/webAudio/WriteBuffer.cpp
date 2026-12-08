/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2023 Sky UK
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

#include <algorithm>
#include <cinttypes>
#include <sys/syscall.h>
#include <unistd.h>

#include "IGstWrapper.h"
#include "RialtoServerLogging.h"
#include "WebAudioPlayerContext.h"
#include "tasks/webAudio/WriteBuffer.h"

namespace
{
// Diagnostics: cushion measurement (how much audio is queued downstream of the writer)
constexpr double kFeedGapLogThresholdMs{30.0};
constexpr double kLowCushionMs{10.0};
constexpr std::chrono::milliseconds kCushionSummaryPeriod{1000};

double toMs(std::chrono::steady_clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

struct CushionSample
{
    bool hasPosition{false};
    double positionMs{0.0};
    double pushedMs{0.0};
    double cushionMs{0.0};
    unsigned queueBytes{0};
    double queryMs{0.0};
};

double bytesToMs(const firebolt::rialto::server::WebAudioPlayerContext &context, uint64_t bytes)
{
    return static_cast<double>(bytes) * 1000.0 /
           (static_cast<double>(context.bytesPerSample) * static_cast<double>(context.sampleRate));
}

/**
 * @brief Samples the playback position and the queue level before a write, and computes the cushion: the audio
 *        pushed so far minus the position, i.e. what is still queued in appsrc, the queue and the sink.
 */
CushionSample sampleCushion(firebolt::rialto::server::WebAudioPlayerContext &context,
                            firebolt::rialto::wrappers::IGstWrapper &gstWrapper,
                            firebolt::rialto::wrappers::IGlibWrapper *glibWrapper)
{
    CushionSample sample;
    const auto kQueryStart{std::chrono::steady_clock::now()};
    gint64 position{0};
    sample.hasPosition = gstWrapper.gstElementQueryPosition(context.pipeline, GST_FORMAT_TIME, &position) &&
                         (position >= 0);
    if (context.queue && glibWrapper)
    {
        guint queueBytes{0};
        glibWrapper->gObjectGet(context.queue, "current-level-bytes", &queueBytes, nullptr);
        sample.queueBytes = queueBytes;
    }
    sample.queryMs = toMs(std::chrono::steady_clock::now() - kQueryStart);
    sample.pushedMs = bytesToMs(context, context.cushionState.bytesPushed);
    if (sample.hasPosition)
    {
        sample.positionMs = static_cast<double>(position) / 1000000.0;
        sample.cushionMs = sample.pushedMs - sample.positionMs;
    }
    return sample;
}

/**
 * @brief Records a write in the cushion measurement: logs a feed gap with the cushion before and after it, and a
 *        summary once per period.
 */
void updateCushion(firebolt::rialto::server::WebAudioPlayerContext &context, const CushionSample &sample,
                   std::chrono::steady_clock::time_point taskStart, uint64_t bytesWritten)
{
    firebolt::rialto::server::WebAudioCushionState &state{context.cushionState};
    if (state.summaryStart.time_since_epoch().count() == 0)
    {
        state.summaryStart = taskStart;
    }

    if (bytesWritten > 0)
    {
        if (state.bytesPushed == 0)
        {
            state.firstPush = taskStart;
        }
        else
        {
            const double kGapMs{toMs(taskStart - state.lastPush)};
            state.summaryMaxGapMs = std::max(state.summaryMaxGapMs, kGapMs);
            if (kGapMs >= kFeedGapLogThresholdMs)
            {
                if (sample.hasPosition && state.lastHadPosition)
                {
                    RIALTO_SERVER_LOG_MIL("WebAudio cushion: feed gap %.1f ms. Queued downstream after the previous "
                                          "write %.1f ms, now %.1f ms (playing out in real time would leave %.1f ms); "
                                          "position advanced %.1f ms; Rialto queue %u bytes",
                                          kGapMs, state.lastCushionAfterPushMs, sample.cushionMs,
                                          state.lastCushionAfterPushMs - kGapMs, sample.positionMs - state.lastPositionMs,
                                          sample.queueBytes);
                }
                else
                {
                    RIALTO_SERVER_LOG_MIL("WebAudio cushion: feed gap %.1f ms, position not available (before the gap: "
                                          "%s, now: %s); Rialto queue %u bytes",
                                          kGapMs, state.lastHadPosition ? "yes" : "no",
                                          sample.hasPosition ? "yes" : "no", sample.queueBytes);
                }
            }
        }
        state.bytesPushed += bytesWritten;
        state.lastPush = taskStart;
    }

    ++state.summaryWrites;
    state.summaryMaxQueryMs = std::max(state.summaryMaxQueryMs, sample.queryMs);
    state.summaryMaxQueueBytes = std::max(state.summaryMaxQueueBytes, sample.queueBytes);
    if (sample.hasPosition)
    {
        if (state.summarySamples == 0)
        {
            state.summaryMinMs = state.summaryMaxMs = sample.cushionMs;
        }
        state.summaryMinMs = std::min(state.summaryMinMs, sample.cushionMs);
        state.summaryMaxMs = std::max(state.summaryMaxMs, sample.cushionMs);
        state.summarySumMs += sample.cushionMs;
        ++state.summarySamples;
        if (sample.cushionMs < kLowCushionMs)
        {
            ++state.summaryBelowLow;
        }
        state.lastHadPosition = true;
        state.lastPositionMs = sample.positionMs;
        state.lastCushionAfterPushMs = sample.cushionMs + bytesToMs(context, bytesWritten);
    }
    else
    {
        ++state.summaryQueryFailures;
        state.lastHadPosition = false;
    }

    if (taskStart - state.summaryStart >= kCushionSummaryPeriod)
    {
        const double kPositionMs{state.lastHadPosition ? state.lastPositionMs : -1.0};
        const double kSinceFirstPushMs{state.bytesPushed > 0 ? toMs(taskStart - state.firstPush) : 0.0};
        if (state.summarySamples > 0)
        {
            RIALTO_SERVER_LOG_MIL("WebAudio cushion: %.0f ms window, %u writes: queued downstream before each write "
                                  "min %.1f / avg %.1f / max %.1f ms, %u below %.0f ms; longest feed gap %.1f ms; Rialto "
                                  "queue max %u bytes; position query slowest %.2f ms, %u failed. Totals: pushed %.1f "
                                  "ms, position %.1f ms, %.1f ms since the first write",
                                  toMs(taskStart - state.summaryStart), state.summaryWrites, state.summaryMinMs,
                                  state.summarySumMs / state.summarySamples, state.summaryMaxMs, state.summaryBelowLow,
                                  kLowCushionMs, state.summaryMaxGapMs, state.summaryMaxQueueBytes,
                                  state.summaryMaxQueryMs, state.summaryQueryFailures, sample.pushedMs, kPositionMs,
                                  kSinceFirstPushMs);
        }
        else
        {
            RIALTO_SERVER_LOG_MIL("WebAudio cushion: %.0f ms window, %u writes, position not available (%u queries "
                                  "failed, slowest %.2f ms); longest feed gap %.1f ms; Rialto queue max %u bytes. "
                                  "Totals: pushed %.1f ms, %.1f ms since the first write",
                                  toMs(taskStart - state.summaryStart), state.summaryWrites,
                                  state.summaryQueryFailures, state.summaryMaxQueryMs, state.summaryMaxGapMs,
                                  state.summaryMaxQueueBytes, sample.pushedMs, kSinceFirstPushMs);
        }
        state.summaryStart = taskStart;
        state.summaryWrites = 0;
        state.summarySamples = 0;
        state.summaryQueryFailures = 0;
        state.summaryBelowLow = 0;
        state.summaryMinMs = state.summaryMaxMs = state.summarySumMs = 0.0;
        state.summaryMaxGapMs = 0.0;
        state.summaryMaxQueryMs = 0.0;
        state.summaryMaxQueueBytes = 0;
    }
}
} // namespace

namespace firebolt::rialto::server::tasks::webaudio
{
WriteBuffer::WriteBuffer(WebAudioPlayerContext &context,
                         const std::shared_ptr<firebolt::rialto::wrappers::IGstWrapper> &gstWrapper, uint8_t *mainPtr,
                         uint32_t mainLength, uint8_t *wrapPtr, uint32_t wrapLength,
                         const std::shared_ptr<firebolt::rialto::wrappers::IGlibWrapper> &glibWrapper)
    : m_context{context}, m_gstWrapper{gstWrapper}, m_glibWrapper{glibWrapper}, m_mainPtr{mainPtr},
      m_mainLength{mainLength}, m_wrapPtr{wrapPtr}, m_wrapLength{wrapLength}
{
    RIALTO_SERVER_LOG_DEBUG("Constructing WriteBuffer");
}

WriteBuffer::~WriteBuffer()
{
    RIALTO_SERVER_LOG_DEBUG("WriteBuffer finished");
}

void WriteBuffer::execute() const
{
    RIALTO_SERVER_LOG_DEBUG("Executing WriteBuffer");

    // Diagnostics: time each step, so that a slow write can be attributed (see GstWebAudioPlayer::writeBuffer)
    WriteBufferTiming timing;
    timing.taskStart = std::chrono::steady_clock::now();
    timing.levelQueried = timing.allocated = timing.filled = timing.pushed = timing.taskStart;
    if (0 == m_context.workerThreadId.load())
    {
        m_context.workerThreadId = static_cast<pid_t>(syscall(SYS_gettid));
    }

    // Diagnostics: sample the cushion (what is still queued downstream) before this write
    const bool kMeasureCushion{m_context.pipeline && m_context.sampleRate > 0 && m_context.bytesPerSample > 0};
    CushionSample cushion;
    if (kMeasureCushion)
    {
        cushion = sampleCushion(m_context, *m_gstWrapper, m_glibWrapper.get());
    }

    uint64_t freeBytes = kMaxWebAudioBytes - m_gstWrapper->gstAppSrcGetCurrentLevelBytes(GST_APP_SRC(m_context.source));
    timing.levelQueried = timing.allocated = timing.filled = timing.pushed = std::chrono::steady_clock::now();
    uint64_t maxBytesToWrite = std::min(freeBytes, m_mainLength + m_wrapLength);
    uint64_t bytesToWrite = maxBytesToWrite - (maxBytesToWrite % m_context.bytesPerSample);
    uint64_t bytesWritten = 0;

    if (bytesToWrite > 0)
    {
        GstBuffer *gstBuffer = m_gstWrapper->gstBufferNewAllocate(nullptr, bytesToWrite, nullptr);
        timing.allocated = timing.filled = timing.pushed = std::chrono::steady_clock::now();
        if (gstBuffer)
        {
            if (bytesToWrite == m_mainLength + m_wrapLength)
            {
                bytesWritten += m_gstWrapper->gstBufferFill(gstBuffer, 0, m_mainPtr, m_mainLength);
                if (m_wrapLength > 0)
                {
                    bytesWritten += m_gstWrapper->gstBufferFill(gstBuffer, bytesWritten, m_wrapPtr, m_wrapLength);
                }
            }
            else if (bytesToWrite > m_mainLength)
            {
                bytesWritten += m_gstWrapper->gstBufferFill(gstBuffer, 0, m_mainPtr, m_mainLength);
                bytesWritten +=
                    m_gstWrapper->gstBufferFill(gstBuffer, bytesWritten, m_wrapPtr, bytesToWrite - bytesWritten);
            }
            else
            {
                bytesWritten += m_gstWrapper->gstBufferFill(gstBuffer, 0, m_mainPtr, bytesToWrite);
            }

            timing.filled = timing.pushed = std::chrono::steady_clock::now();

            if (bytesWritten != bytesToWrite)
            {
                RIALTO_SERVER_LOG_WARN("Did not write the correct number of bytes! expected %" PRIu64
                                       ", actual %" PRIu64,
                                       bytesToWrite, bytesWritten);
            }

            if (GST_FLOW_OK != m_gstWrapper->gstAppSrcPushBuffer(GST_APP_SRC(m_context.source), gstBuffer))
            {
                RIALTO_SERVER_LOG_ERROR("Failed to push the buffers to the appsrc");
                m_gstWrapper->gstBufferUnref(gstBuffer);
                bytesWritten = 0;
            }
            timing.pushed = std::chrono::steady_clock::now();

            RIALTO_SERVER_LOG_INFO("%" PRIu64 "bytes written to gstreamer", bytesWritten);
        }
        else
        {
            RIALTO_SERVER_LOG_ERROR("Failed to create the gst buffer");
        }
    }
    else
    {
        RIALTO_SERVER_LOG_INFO("No space in gstreamer buffer to write samples");
    }

    if (kMeasureCushion)
    {
        updateCushion(m_context, cushion, timing.taskStart, bytesWritten);
    }

    {
        std::unique_lock<std::mutex> lock(m_context.writeBufferMutex);
        m_context.lastBytesWritten = bytesWritten;
        timing.notified = std::chrono::steady_clock::now();
        m_context.lastWriteBufferTiming = timing;
        ++m_context.writeCompletionCounter;
    }
    m_context.writeBufferCond.notify_one();
}
} // namespace firebolt::rialto::server::tasks::webaudio
