/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2024 Sky UK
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

#include "SqoeeeCollector.h"
#include "RialtoServerLogging.h"

#ifdef RIALTO_ENABLE_SQOEEE
#include "ISqoeePluginWrapper.h"
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#endif // RIALTO_ENABLE_SQOEEE

namespace firebolt::rialto::server::sqoeee
{
#ifdef RIALTO_ENABLE_SQOEEE
namespace
{
constexpr std::size_t kMaxQueuedEvents{256};
const std::string kSourceId{"video"};

enum class EventType
{
    CREATE,
    DESTROY,
    FIRST_FRAME
};

struct Event
{
    EventType type;
    std::string appId;
    std::string pipelineId;
    std::string resolution;
    bool lowLatency;
    bool dolbyVision;
    std::string audioFormat;
    std::uint64_t timestampMs;
};

std::uint64_t currentTimeMs()
{
    return static_cast<std::uint64_t>(
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count());
}

/**
 * Collects events on the caller's thread and delivers them to the SQoEEE plugin on a worker thread,
 * so that reporting never blocks playback. Events are dropped when the queue is full.
 */
class Collector
{
public:
    static Collector &instance()
    {
        static Collector collector;
        return collector;
    }

    void enqueue(Event &&event)
    {
        {
            std::lock_guard<std::mutex> lock{m_mutex};
            if (m_queue.size() >= kMaxQueuedEvents)
            {
                RIALTO_SERVER_LOG_WARN("SQoEEE event queue is full, dropping event");
                return;
            }
            m_queue.push_back(std::move(event));
        }
        m_cv.notify_one();
    }

private:
    Collector() : m_thread{&Collector::run, this} {}

    ~Collector()
    {
        {
            std::lock_guard<std::mutex> lock{m_mutex};
            m_running = false;
        }
        m_cv.notify_one();
        if (m_thread.joinable())
        {
            m_thread.join();
        }
    }

    void run()
    {
        std::unique_lock<std::mutex> lock{m_mutex};
        while (true)
        {
            m_cv.wait(lock, [this]() { return !m_running || !m_queue.empty(); });
            if (!m_running)
            {
                break;
            }
            Event event{std::move(m_queue.front())};
            m_queue.pop_front();
            lock.unlock();
            process(event);
            lock.lock();
        }
    }

    void process(const Event &event)
    {
        if (!m_plugin)
        {
            auto factory = wrappers::ISqoeePluginWrapperFactory::getFactory();
            if (!factory)
            {
                return;
            }
            m_plugin = factory->getSqoeePluginWrapper();
        }
        if (!m_plugin->isOperational())
        {
            m_plugin->open();
        }
        if (!m_plugin->isOperational())
        {
            RIALTO_SERVER_LOG_DEBUG("SQoEEE plugin is not available, dropping event");
            return;
        }

        std::uint32_t result{0};
        switch (event.type)
        {
        case EventType::CREATE:
            result = m_plugin->notifyMediaPipelineCreate(event.appId, event.pipelineId, kSourceId, event.resolution,
                                                         event.lowLatency, event.dolbyVision, event.audioFormat,
                                                         event.timestampMs);
            break;
        case EventType::DESTROY:
            result = m_plugin->notifyMediaPipelineDestroy(event.appId, event.pipelineId, kSourceId, event.timestampMs);
            break;
        case EventType::FIRST_FRAME:
            result = m_plugin->notifyFirstFrameReceived(event.appId, event.pipelineId, kSourceId, event.timestampMs);
            break;
        }
        if (result != 0)
        {
            RIALTO_SERVER_LOG_WARN("SQoEEE notification for pipeline %s failed with code %u", event.pipelineId.c_str(),
                                   result);
        }
    }

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<Event> m_queue;
    bool m_running{true};
    std::shared_ptr<wrappers::ISqoeePluginWrapper> m_plugin;
    std::thread m_thread;
};
} // namespace
#endif // RIALTO_ENABLE_SQOEEE

void reportMediaPipelineCreate(const std::string &appId, int pipelineId, const std::string &resolution,
                               bool lowLatency, bool dolbyVision, const std::string &audioFormat)
{
#ifdef RIALTO_ENABLE_SQOEEE
    Collector::instance().enqueue(Event{EventType::CREATE, appId, std::to_string(pipelineId), resolution, lowLatency,
                                        dolbyVision, audioFormat, currentTimeMs()});
#else
    (void)appId;
    (void)pipelineId;
    (void)resolution;
    (void)lowLatency;
    (void)dolbyVision;
    (void)audioFormat;
#endif // RIALTO_ENABLE_SQOEEE
}

void reportMediaPipelineDestroy(const std::string &appId, int pipelineId)
{
#ifdef RIALTO_ENABLE_SQOEEE
    Collector::instance().enqueue(Event{EventType::DESTROY, appId, std::to_string(pipelineId), {}, false, false, {},
                                        currentTimeMs()});
#else
    (void)appId;
    (void)pipelineId;
#endif // RIALTO_ENABLE_SQOEEE
}

void reportFirstFrameReceived(const std::string &appId, int pipelineId)
{
#ifdef RIALTO_ENABLE_SQOEEE
    Collector::instance().enqueue(Event{EventType::FIRST_FRAME, appId, std::to_string(pipelineId), {}, false, false,
                                        {}, currentTimeMs()});
#else
    (void)appId;
    (void)pipelineId;
#endif // RIALTO_ENABLE_SQOEEE
}
} // namespace firebolt::rialto::server::sqoeee
