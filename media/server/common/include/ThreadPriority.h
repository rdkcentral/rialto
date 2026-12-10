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
#include <sched.h>

namespace firebolt::rialto::server
{
/**
 * @brief Real-time priority (SCHED_RR) for the threads on the webaudio data path: the session IPC thread, the webaudio
 *        IPC executor, the webaudio main thread and the webaudio GStreamer worker.
 *
 * Webaudio is fed in small real-time chunks with little buffering, and every chunk crosses these threads. At a normal
 * priority the real-time media streaming threads preempt them for tens of milliseconds and the audio runs dry. The
 * value matches the application's UI audio streaming thread (SCHED_RR 23 for Netflix).
 */
constexpr int kWebAudioThreadRealtimePriority{23};

/**
 * @brief Gives the calling thread the SCHED_RR real-time policy at the given priority. Threads that it creates do not
 *        inherit the policy (SCHED_RESET_ON_FORK).
 *
 * Needs CAP_SYS_NICE or a suitable RLIMIT_RTPRIO. If it is not permitted, a warning is logged and the thread keeps its
 * current policy.
 *
 * @param[in] priority : The SCHED_RR priority (1 = lowest, 99 = highest).
 */
inline void setCurrentThreadRealtimePriority(int priority)
{
    struct sched_param param = {};
    param.sched_priority = priority;
    if (sched_setscheduler(0, SCHED_RR | SCHED_RESET_ON_FORK, &param) != 0)
    {
        RIALTO_SERVER_LOG_SYS_WARN(errno, "Failed to set real-time priority SCHED_RR %d", priority);
        return;
    }
    RIALTO_SERVER_LOG_MIL("Thread set to real-time priority SCHED_RR %d", priority);
}
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_THREAD_PRIORITY_H_
