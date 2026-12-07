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

#include "IpcServiceExecutor.h"
#include "IpcLogging.h"

#include <pthread.h>

#include <exception>
#include <utility>

namespace firebolt::rialto::ipc
{
ServiceExecutor::ServiceExecutor(const std::string &threadName)
{
    m_thread = std::thread(&ServiceExecutor::run, this);

    constexpr size_t kMaxThreadNameLength{15};
    pthread_setname_np(m_thread.native_handle(), threadName.substr(0, kMaxThreadNameLength).c_str());
}

ServiceExecutor::~ServiceExecutor()
{
    {
        std::lock_guard<std::mutex> lock{m_mutex};
        m_isStopping = true;
    }
    m_taskCv.notify_all();
    if (m_thread.joinable())
    {
        m_thread.join();
    }
}

void ServiceExecutor::enqueue(std::function<void()> &&task)
{
    {
        std::lock_guard<std::mutex> lock{m_mutex};
        m_tasks.push_back(std::move(task));
    }
    m_taskCv.notify_one();
}

void ServiceExecutor::waitUntilIdle()
{
    std::unique_lock<std::mutex> lock{m_mutex};
    m_idleCv.wait(lock, [this]() { return m_tasks.empty() && !m_isTaskRunning; });
}

void ServiceExecutor::run()
{
    std::unique_lock<std::mutex> lock{m_mutex};
    while (true)
    {
        m_taskCv.wait(lock, [this]() { return !m_tasks.empty() || m_isStopping; });
        if (m_tasks.empty())
        {
            // Stopping and nothing left to run
            break;
        }
        std::function<void()> task{std::move(m_tasks.front())};
        m_tasks.pop_front();
        m_isTaskRunning = true;
        lock.unlock();
        try
        {
            task();
        }
        catch (const std::exception &e)
        {
            RIALTO_IPC_LOG_ERROR("Service executor task threw an exception: %s", e.what());
        }
        // Release whatever the task holds (request, service, file descriptors) before reporting idle
        task = nullptr;
        lock.lock();
        m_isTaskRunning = false;
        if (m_tasks.empty())
        {
            m_idleCv.notify_all();
        }
    }
}
} // namespace firebolt::rialto::ipc
