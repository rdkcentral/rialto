/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2022 Sky UK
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

#include "MainThread.h"
#include "RialtoServerLogging.h"
#include "ThreadPriority.h"
#include <chrono>
#include <pthread.h>
#include <string>
#include <utility>
#include <vector>

namespace
{
/**
 * @brief Diagnostics threshold (ms): a task is reported when it waited in the queue, or ran, at least this long.
 *        Waiting tasks delay every client of this main thread (e.g. webaudio and media pipeline share one).
 */
constexpr long long kSlowTaskThresholdMs{20};
} // namespace

namespace firebolt::rialto::server
{
std::shared_ptr<IMainThreadFactory> IMainThreadFactory::createFactory()
{
    std::shared_ptr<IMainThreadFactory> factory;
    try
    {
        factory = std::make_shared<MainThreadFactory>();
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the main thread factory, reason: %s", e.what());
    }

    return factory;
}

std::shared_ptr<IMainThread> MainThreadFactory::createMainThread() const
{
    return std::make_shared<MainThread>();
}

MainThread::MainThread() : m_isMainThreadRunning{true}, m_mainThreadClientId{0}, m_nextClientId{1}
{
    RIALTO_SERVER_LOG_DEBUG("MainThread is constructed");
    m_thread = std::thread(std::bind(&MainThread::mainThreadLoop, this));
    setName("rlt-main");

    // Register itself
    m_registeredClients.insert(m_mainThreadClientId);
}

MainThread::~MainThread()
{
    RIALTO_SERVER_LOG_DEBUG("MainThread is destructed");
    auto shutdownTask = [this]() { m_isMainThreadRunning = false; };
    enqueueTask(m_mainThreadClientId, shutdownTask);
    m_thread.join();
}

void MainThread::mainThreadLoop()
{
    resetCurrentThreadNiceValueToProcessDefault();
    while (m_isMainThreadRunning)
    {
        const std::shared_ptr<TaskInfo> kTaskInfo = waitForTask();
        const auto kStartTime = std::chrono::steady_clock::now();
        if (m_registeredClients.find(kTaskInfo->clientId) != m_registeredClients.end())
        {
            kTaskInfo->task();
        }
        else
        {
            RIALTO_SERVER_LOG_WARN("Task ignored, client '%d' not registered", kTaskInfo->clientId);
        }

        // Diagnostics: report tasks that waited in the queue or ran for long.
        const auto kEndTime = std::chrono::steady_clock::now();
        const auto kWaitMs =
            std::chrono::duration_cast<std::chrono::milliseconds>(kStartTime - kTaskInfo->enqueueTime).count();
        const auto kRunMs = std::chrono::duration_cast<std::chrono::milliseconds>(kEndTime - kStartTime).count();
        if (kWaitMs >= kSlowTaskThresholdMs || kRunMs >= kSlowTaskThresholdMs)
        {
            size_t queueDepth{0};
            {
                std::unique_lock<std::mutex> lock(m_taskQueueMutex);
                queueDepth = m_taskQueue.size();
            }
            RIALTO_SERVER_LOG_MIL("Slow main thread task: client '%u', %s, waited %lld ms in queue, ran %lld ms, "
                                  "%zu task(s) still queued",
                                  kTaskInfo->clientId, kTaskInfo->state ? "caller waiting" : "async",
                                  static_cast<long long>(kWaitMs), static_cast<long long>(kRunMs), queueDepth);
        }

        if (kTaskInfo->state)
        {
            std::unique_lock<std::mutex> lockTask(kTaskInfo->state->mutex);
            kTaskInfo->state->done = true;
            kTaskInfo->state->cv.notify_one();
        }
    }
}

const std::shared_ptr<MainThread::TaskInfo> MainThread::waitForTask()
{
    std::unique_lock<std::mutex> lock(m_taskQueueMutex);
    if (m_taskQueue.empty())
    {
        m_taskQueueCv.wait(lock, [this] { return !m_taskQueue.empty(); });
    }
    auto taskInfo = std::move(m_taskQueue.front());
    m_taskQueue.pop_front();
    return taskInfo;
}

void MainThread::setName(const std::string &name)
{
    constexpr size_t kMaxThreadNameLength{15};
    if (m_thread.joinable())
    {
        pthread_setname_np(m_thread.native_handle(), name.substr(0, kMaxThreadNameLength).c_str());
    }
}

void MainThread::setNiceValue(int niceValue)
{
    enqueueTask(m_mainThreadClientId, [niceValue]() { setCurrentThreadNiceValue(niceValue); });
}

void MainThread::setRealtimePriority(int priority)
{
    enqueueTask(m_mainThreadClientId, [priority]() { setCurrentThreadRealtimePriority(priority); });
}

int32_t MainThread::registerClient()
{
    uint32_t clientId = m_nextClientId++;

    auto task = [&, clientId]()
    {
        RIALTO_SERVER_LOG_INFO("Registering client '%u'", clientId);
        m_registeredClients.insert(clientId);
    };
    enqueueTask(m_mainThreadClientId, task);

    return clientId;
}

void MainThread::unregisterClient(uint32_t clientId)
{
    RIALTO_SERVER_LOG_INFO("Unregistering client '%u'", clientId);
    m_registeredClients.erase(clientId);
}

void MainThread::enqueueTask(uint32_t clientId, const Task &task)
{
    std::shared_ptr<TaskInfo> newTask = std::make_shared<TaskInfo>();
    newTask->clientId = clientId;
    newTask->task = std::move(task);
    {
        std::unique_lock<std::mutex> lock(m_taskQueueMutex);
        m_taskQueue.push_back(std::move(newTask));
    }
    m_taskQueueCv.notify_one();
}

void MainThread::enqueueTaskAndWait(uint32_t clientId, const Task &task)
{
    thread_local TaskState taskState;
    taskState.done = false;
    std::shared_ptr<TaskInfo> newTask = std::make_shared<TaskInfo>();
    newTask->clientId = clientId;
    newTask->task = std::move(task);
    newTask->state = &taskState;

    {
        std::unique_lock<std::mutex> lockTask(taskState.mutex);
        {
            std::unique_lock<std::mutex> lockQueue(m_taskQueueMutex);
            m_taskQueue.push_back(newTask);
        }
        m_taskQueueCv.notify_one();

        newTask->state->cv.wait(lockTask, [&] { return taskState.done; });
    }
}

void MainThread::enqueuePriorityTaskAndWait(uint32_t clientId, const Task &task)
{
    thread_local TaskState taskState;
    taskState.done = false;
    std::shared_ptr<TaskInfo> newTask = std::make_shared<TaskInfo>();
    newTask->clientId = clientId;
    newTask->task = std::move(task);
    newTask->state = &taskState;

    {
        std::unique_lock<std::mutex> lockTask(taskState.mutex);
        {
            std::unique_lock<std::mutex> lockQueue(m_taskQueueMutex);
            m_taskQueue.push_front(newTask);
        }
        m_taskQueueCv.notify_one();

        newTask->state->cv.wait(lockTask, [&] { return taskState.done; });
    }
}
} // namespace firebolt::rialto::server
