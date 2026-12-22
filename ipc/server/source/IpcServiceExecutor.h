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

#ifndef FIREBOLT_RIALTO_IPC_IPC_SERVICE_EXECUTOR_H_
#define FIREBOLT_RIALTO_IPC_IPC_SERVICE_EXECUTOR_H_

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace firebolt::rialto::ipc
{
/**
 * @brief A serial executor: one thread that runs queued tasks in order.
 *
 * Used by the IPC server to run the method calls of one service off the IPC thread
 */
class ServiceExecutor
{
public:
    /**
     * @brief The maximum number of tasks that can wait in the queue.
     *
     * Rialto clients wait for the reply before they send the next request on the same thread, so in normal use only a
     * few tasks are queued. The limit protects the server from a client that does not wait.
     */
    static constexpr size_t kMaxQueuedTasks{128};

    /**
     * @brief Starts the executor thread.
     */
    ServiceExecutor();

    /**
     * @brief Runs the tasks still queued, then stops and joins the thread.
     */
    ~ServiceExecutor();

    ServiceExecutor(const ServiceExecutor &) = delete;
    ServiceExecutor &operator=(const ServiceExecutor &) = delete;
    ServiceExecutor(ServiceExecutor &&) = delete;
    ServiceExecutor &operator=(ServiceExecutor &&) = delete;

    /**
     * @brief Queues a task. Tasks run in the order they were queued.
     *
     * @retval true if the task was queued, false if the queue is full.
     */
    bool enqueue(std::function<void()> &&task);

    /**
     * @brief Blocks until the queue is empty and no task is running.
     *
     * Only waits for the tasks queued before the call if no other thread queues tasks during the wait. The IPC server
     * guarantees this by calling it on the IPC thread, which is the only thread that queues method calls.
     * Must not be called on the executor thread.
     */
    void waitUntilIdle();

private:
    void run();

    std::mutex m_mutex;
    std::condition_variable m_taskCv;
    std::condition_variable m_idleCv;
    std::deque<std::function<void()>> m_tasks;
    bool m_isTaskRunning{false};
    bool m_isStopping{false};
    std::thread m_thread;
};
} // namespace firebolt::rialto::ipc

#endif // FIREBOLT_RIALTO_IPC_IPC_SERVICE_EXECUTOR_H_
