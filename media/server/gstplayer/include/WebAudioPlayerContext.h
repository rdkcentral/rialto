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

#ifndef FIREBOLT_RIALTO_SERVER_WEB_AUDIO_PLAYER_CONTEXT_H_
#define FIREBOLT_RIALTO_SERVER_WEB_AUDIO_PLAYER_CONTEXT_H_

#include <gst/gst.h>
#include <gst/pbutils/pbutils.h>

#include <sys/types.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <list>
#include <memory>
#include <mutex>

#include "IGstSrc.h"

namespace firebolt::rialto::server
{
constexpr uint32_t kMaxWebAudioBytes{20 * 1024};

/**
 * @brief Diagnostics: when each step of the last WriteBuffer task finished. Written by the worker thread under
 *        writeBufferMutex, read by the writing thread after the write completes.
 */
struct WriteBufferTiming
{
    std::chrono::steady_clock::time_point taskStart{};
    std::chrono::steady_clock::time_point levelQueried{};
    std::chrono::steady_clock::time_point allocated{};
    std::chrono::steady_clock::time_point filled{};
    std::chrono::steady_clock::time_point pushed{};
    std::chrono::steady_clock::time_point notified{};
};

/**
 * @brief Diagnostics: state of the cushion measurement, i.e. how much audio is queued downstream of the writer (appsrc,
 *        the queue element and the sink's own buffering), computed as bytes pushed minus the playback position.
 *        Worker thread only. Reset when the pipeline's time restarts (EOS flush, READY).
 */
struct WebAudioCushionState
{
    uint64_t bytesPushed{0};
    std::chrono::steady_clock::time_point firstPush{};
    std::chrono::steady_clock::time_point lastPush{};
    bool lastHadPosition{false};
    double lastPositionMs{0.0};
    double lastCushionAfterPushMs{0.0};

    // Summary of the current window
    std::chrono::steady_clock::time_point summaryStart{};
    unsigned summaryWrites{0};
    unsigned summarySamples{0};
    unsigned summaryQueryFailures{0};
    unsigned summaryBelowLow{0};
    double summaryMinMs{0.0};
    double summaryMaxMs{0.0};
    double summarySumMs{0.0};
    double summaryMaxGapMs{0.0};
    double summaryMaxQueryMs{0.0};
    unsigned summaryMaxQueueBytes{0};
};

struct WebAudioPlayerContext
{
    /**
     * @brief The rialto src object.
     */
    std::shared_ptr<IGstSrc> gstSrc{nullptr};

    /**
     * @brief The gstreamer pipeline.
     */
    GstElement *pipeline{nullptr};

    /**
     * @brief The gstreamer audio source.
     */
    GstElement *source{nullptr};

    /**
     * @brief Write buffer mutex.
     */
    std::mutex writeBufferMutex;

    /**
     * @brief Write buffer condition variable.
     */
    std::condition_variable writeBufferCond;

    /**
     * @brief The previous number of bytes written to the gstreamer buffers.
     */
    uint32_t lastBytesWritten{};

    /**
     * @brief Counter that increments each time a write operation completes.
     */
    uint32_t writeCompletionCounter{};

    /**
     * @brief The number of bytes per sample.
     */
    uint32_t bytesPerSample{};

    /**
     * @brief Pointer to the gstreamer volume element
     */
    GstStreamVolume *gstVolumeElement{nullptr};

    /**
     * @brief Diagnostics: step timing of the last completed WriteBuffer task (protected by writeBufferMutex).
     */
    WriteBufferTiming lastWriteBufferTiming{};

    /**
     * @brief Diagnostics: kernel thread id of the worker thread, recorded by the first WriteBuffer task (0 until then).
     */
    std::atomic<pid_t> workerThreadId{0};

    /**
     * @brief The sample rate (Hz) of the configured PCM format, 0 until the caps are set.
     */
    uint32_t sampleRate{0};

    /**
     * @brief Diagnostics: the queue element in front of the sink (owned by the pipeline).
     */
    GstElement *queue{nullptr};

    /**
     * @brief Diagnostics: cushion measurement state (worker thread only).
     */
    WebAudioCushionState cushionState{};
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_WEB_AUDIO_PLAYER_CONTEXT_H_
