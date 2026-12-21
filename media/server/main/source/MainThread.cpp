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
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

namespace firebolt::rialto::server
{
std::weak_ptr<IMainThread> MainThreadFactory::m_mainThread;
std::mutex MainThreadFactory::m_creationMutex;
std::weak_ptr<IMainThread> DrmThreadFactory::m_drmThread;
std::mutex DrmThreadFactory::m_creationMutex;

namespace
{
bool isDrmOnMainThreadForced()
{
    const char *kValue = std::getenv("RIALTO_DRM_ON_MAIN_THREAD");
    return kValue && (std::strcmp(kValue, "1") == 0 || std::strcmp(kValue, "true") == 0);
}
} // namespace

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

std::shared_ptr<IMainThread> MainThreadFactory::getMainThread() const
{
    std::lock_guard<std::mutex> lock{m_creationMutex};

    std::shared_ptr<IMainThread> mainThread = m_mainThread.lock();
    if (!mainThread)
    {
        try
        {
            mainThread = std::make_shared<MainThread>();
        }
        catch (const std::exception &e)
        {
            RIALTO_SERVER_LOG_ERROR("Failed to create the main thread, reason: %s", e.what());
        }

        m_mainThread = mainThread;
    }

    return mainThread;
}

std::shared_ptr<IMainThreadFactory> IMainThreadFactory::createDrmThreadFactory()
{
    if (isDrmOnMainThreadForced())
    {
        RIALTO_SERVER_LOG_MIL("RIALTO_DRM_ON_MAIN_THREAD set, DRM tasks run on the main thread");
        return createFactory();
    }

    std::shared_ptr<IMainThreadFactory> factory;
    try
    {
        factory = std::make_shared<DrmThreadFactory>();
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the drm thread factory, reason: %s", e.what());
    }

    return factory;
}

std::shared_ptr<IMainThread> DrmThreadFactory::getMainThread() const
{
    std::lock_guard<std::mutex> lock{m_creationMutex};

    std::shared_ptr<IMainThread> drmThread = m_drmThread.lock();
    if (!drmThread)
    {
        try
        {
            drmThread = std::make_shared<MainThread>();
            RIALTO_SERVER_LOG_MIL("DRM thread created");
        }
        catch (const std::exception &e)
        {
            RIALTO_SERVER_LOG_ERROR("Failed to create the drm thread, reason: %s", e.what());
        }

        m_drmThread = drmThread;
    }

    return drmThread;
}

MainThread::MainThread() : m_isMainThreadRunning{true}, m_mainThreadClientId{0}, m_nextClientId{1}
{
    RIALTO_SERVER_LOG_DEBUG("MainThread is constructed");
    m_thread = std::thread(std::bind(&MainThread::mainThreadLoop, this));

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
    while (m_isMainThreadRunning)
    {
        const std::shared_ptr<TaskInfo> kTaskInfo = waitForTask();
        if (m_registeredClients.find(kTaskInfo->clientId) != m_registeredClients.end())
        {
            kTaskInfo->task();
        }
        else
        {
            RIALTO_SERVER_LOG_WARN("Task ignored, client '%d' not registered", kTaskInfo->clientId);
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
    if (std::this_thread::get_id() == m_thread.get_id())
    {
        task();
        return;
    }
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
