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


#ifndef FIREBOLT_RIALTO_SERVER_THREAD_PRIORITY_H_
#define FIREBOLT_RIALTO_SERVER_THREAD_PRIORITY_H_

#include "RialtoServerLogging.h"
#include <cerrno>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

namespace firebolt::rialto::server
{
/**
 * @brief Nice value for the threads on the webaudio data path (webaudio IPC executor, webaudio main thread, and the
 *        session IPC thread that reads every webaudio request).
 *
 * Threads that start GStreamer tasks (e.g. the webaudio GStreamer worker) must not be boosted: GStreamer streaming
 * threads come from GLib's shared thread pool, which inherits the priority of the thread that first needs it, so
 * the boost would leak into every pipeline's streaming threads.
 *
 * Webaudio is fed in small real-time chunks with little buffering, so these threads must be scheduled promptly
 * when the CPU is busy (for example during media pipeline pre-roll). They use very little CPU themselves, so a
 * higher priority cannot starve other work. Plain nice values are used (no real-time scheduling policy).
 */
constexpr int kWebAudioThreadNiceValue{-10};

/**
 * @brief Raises the priority of the calling thread to the given nice value (on Linux the nice value is a per-thread
 *        attribute). Does nothing if the thread already runs with this nice value or a lower one (higher priority).
 *
 * Lowering the nice value below 0 needs CAP_SYS_NICE or a suitable RLIMIT_NICE. If it is not permitted, a warning
 * is logged and the thread keeps its current priority.
 *
 * @param[in] niceValue : The nice value to set (-20 = highest priority, 19 = lowest).
 */
inline void setCurrentThreadNiceValue(int niceValue)
{
    const pid_t kThreadId{static_cast<pid_t>(syscall(SYS_gettid))};
    errno = 0;
    const int kCurrentNiceValue{getpriority(PRIO_PROCESS, static_cast<id_t>(kThreadId))};
    if (errno == 0 && kCurrentNiceValue <= niceValue)
    {
        // Already at this priority or higher (e.g. the whole process runs with a lower nice value): never lower it
        return;
    }
    if (setpriority(PRIO_PROCESS, static_cast<id_t>(kThreadId), niceValue) != 0)
    {
        RIALTO_SERVER_LOG_SYS_WARN(errno, "Failed to set nice value %d for thread %d", niceValue, kThreadId);
        return;
    }
    RIALTO_SERVER_LOG_MIL("Nice value of thread %d set to %d", kThreadId, niceValue);
}

/**
 * @brief Resets the nice value of the calling thread to the process default (the nice value of the main thread).
 *
 * A new thread inherits the nice value of the thread that created it. Server threads call this when they start, so
 * that a thread created from a boosted thread (for example a MediaKeys thread created on the IPC thread) does not
 * silently run with the boosted priority. Only threads explicitly given a nice value run boosted.
 */
inline void resetCurrentThreadNiceValueToProcessDefault()
{
    errno = 0;
    const int kProcessNiceValue{getpriority(PRIO_PROCESS, static_cast<id_t>(getpid()))};
    if (errno != 0)
    {
        return;
    }
    const pid_t kThreadId{static_cast<pid_t>(syscall(SYS_gettid))};
    errno = 0;
    const int kThreadNiceValue{getpriority(PRIO_PROCESS, static_cast<id_t>(kThreadId))};
    if (errno != 0 || kThreadNiceValue == kProcessNiceValue)
    {
        return;
    }
    if (setpriority(PRIO_PROCESS, static_cast<id_t>(kThreadId), kProcessNiceValue) != 0)
    {
        RIALTO_SERVER_LOG_SYS_WARN(errno, "Failed to reset nice value of thread %d to %d", kThreadId,
                                   kProcessNiceValue);
        return;
    }
    RIALTO_SERVER_LOG_MIL("Nice value of thread %d reset from inherited %d to process default %d", kThreadId,
                          kThreadNiceValue, kProcessNiceValue);
}
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_THREAD_PRIORITY_H_
