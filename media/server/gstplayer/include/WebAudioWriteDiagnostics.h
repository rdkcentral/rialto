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

#ifndef FIREBOLT_RIALTO_SERVER_WEB_AUDIO_WRITE_DIAGNOSTICS_H_
#define FIREBOLT_RIALTO_SERVER_WEB_AUDIO_WRITE_DIAGNOSTICS_H_

#include "WebAudioPlayerContext.h"

#include <sys/types.h>

#include <chrono>
#include <cstdint>
#include <string>

namespace firebolt::rialto::server
{
/**
 * @brief Diagnostics for slow webaudio writes (the hand-off of each chunk to the webaudio worker thread).
 *
 * For each write it samples, before and after, the worker thread's scheduler statistics
 * (/proc/self/task/<tid>/schedstat: time on CPU and time spent runnable but not running) and the CPU throttling
 * counters of the process's cgroup (cpu.stat). When a write is slow, it logs where the time went: waiting for the
 * worker to be scheduled, inside the task (level query, allocation, copy, push), cgroup CPU throttling, or the
 * writing thread waking up late.
 *
 * Not thread safe: use it from the writing thread only.
 */
class WebAudioWriteDiagnostics
{
public:
    struct Snapshot
    {
        std::chrono::steady_clock::time_point time{};
        bool hasWorkerStat{false};
        uint64_t workerOnCpuNs{0};
        uint64_t workerRunDelayNs{0};
        bool hasCgroupStat{false};
        uint64_t cgroupNrThrottled{0};
        uint64_t cgroupThrottledNs{0};
    };

    WebAudioWriteDiagnostics();
    ~WebAudioWriteDiagnostics();

    WebAudioWriteDiagnostics(const WebAudioWriteDiagnostics &) = delete;
    WebAudioWriteDiagnostics &operator=(const WebAudioWriteDiagnostics &) = delete;
    WebAudioWriteDiagnostics(WebAudioWriteDiagnostics &&) = delete;
    WebAudioWriteDiagnostics &operator=(WebAudioWriteDiagnostics &&) = delete;

    /**
     * @brief Samples the current time, the worker thread's scheduler statistics and the cgroup CPU counters.
     *
     * @param[in] workerThreadId : Kernel thread id of the worker thread, or 0 if not known yet.
     */
    Snapshot take(pid_t workerThreadId);

    /**
     * @brief Logs a slow write if it took at least the threshold.
     *
     * @param[in] before        : Snapshot taken just before the WriteBuffer task was queued.
     * @param[in] after         : Snapshot taken just after the writing thread woke up.
     * @param[in] timing        : Step timing of the WriteBuffer task (only meaningful if completed).
     * @param[in] completed     : False if the write timed out.
     * @param[in] requestedBytes: Bytes requested to be written.
     * @param[in] writtenBytes  : Bytes written to gstreamer.
     */
    void logIfSlow(const Snapshot &before, const Snapshot &after, const WriteBufferTiming &timing, bool completed,
                   uint32_t requestedBytes, uint32_t writtenBytes);

private:
    void openCgroupCpuStat();
    bool readWorkerStat(pid_t workerThreadId, Snapshot &snapshot);
    bool readCgroupStat(Snapshot &snapshot);

    int m_workerStatFd{-1};
    pid_t m_workerStatTid{0};
    int m_cgroupStatFd{-1};
    bool m_cgroupStatInUsec{false};
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_WEB_AUDIO_WRITE_DIAGNOSTICS_H_
