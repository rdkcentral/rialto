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

#include "ActiveRequests.h"
#include "RialtoServerLogging.h"
#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace firebolt::rialto::server
{
ActiveRequestsData::~ActiveRequestsData() {}

AddSegmentStatus ActiveRequestsData::addSegment(const std::unique_ptr<IMediaPipeline::MediaSegment> &segment)
{
    std::unique_lock<std::mutex> lock{m_dataMutex};
    if (m_bytesWritten + segment->getDataLength() > m_maxMediaBytes)
        return AddSegmentStatus::NO_SPACE;

    std::unique_ptr<IMediaPipeline::MediaSegment> copiedSegment = segment->copy();

    m_segmentBuffers.emplace_back(segment->getDataLength());
    std::memcpy(m_segmentBuffers.back().data(), segment->getData(), segment->getDataLength());

    copiedSegment->setData(m_segmentBuffers.back().size(), m_segmentBuffers.back().data());
    m_segments.push_back(std::move(copiedSegment));

    m_bytesWritten += segment->getDataLength();
    return AddSegmentStatus::OK;
}

void ActiveRequestsData::withSegments(const std::function<void(const IMediaPipeline::MediaSegmentVector &)> &func)
{
    std::unique_lock<std::mutex> lock{m_dataMutex};
    func(m_segments);
}

ActiveRequests::ActiveRequests() : m_currentId{0} {}

std::uint32_t ActiveRequests::insert(const MediaSourceType &mediaSourceType, std::uint32_t maxMediaBytes,
                                     std::uint32_t maxFrames)
{
    std::unique_lock<std::mutex> lock{m_mutex};

    if (m_currentId == std::numeric_limits<std::uint32_t>::max())
    {
        m_currentId = 1;
    }

    auto [it, inserted] = m_requestMap.emplace(
        m_currentId, std::make_shared<ActiveRequestsData>(mediaSourceType, maxMediaBytes, maxFrames));
    if (!inserted)
    {
        do
        {
            ++m_currentId;
        } while (m_requestMap.find(m_currentId) != m_requestMap.end());

        m_requestMap.emplace(m_currentId,
                             std::make_shared<ActiveRequestsData>(mediaSourceType, maxMediaBytes, maxFrames));
    }

    return m_currentId++;
}

MediaSourceType ActiveRequests::getType(std::uint32_t requestId) const
{
    std::unique_lock<std::mutex> lock{m_mutex};
    auto requestIter{m_requestMap.find(requestId)};
    if (requestIter != m_requestMap.end())
    {
        return requestIter->second->getType();
    }
    return MediaSourceType::UNKNOWN;
}

bool ActiveRequests::hasRequest(const MediaSourceType &mediaSourceType) const
{
    std::unique_lock<std::mutex> lock{m_mutex};
    return std::any_of(m_requestMap.begin(), m_requestMap.end(),
                       [&mediaSourceType](const auto &request) { return request.second.getType() == mediaSourceType; });
}

std::uint32_t ActiveRequests::getMaxFrames(std::uint32_t requestId) const
{
    constexpr std::uint32_t kDefaultMaxFrames{24};
    std::unique_lock<std::mutex> lock{m_mutex};
    auto requestIter{m_requestMap.find(requestId)};
    if (requestIter != m_requestMap.end())
    {
        return requestIter->second->getMaxFrames();
    }
    return kDefaultMaxFrames;
}

void ActiveRequests::erase(std::uint32_t requestId)
{
    std::unique_lock<std::mutex> lock{m_mutex};
    m_requestMap.erase(requestId);
}

void ActiveRequests::erase(const MediaSourceType &mediaSourceType)
{
    std::unique_lock<std::mutex> lock{m_mutex};
    for (auto it = m_requestMap.begin(); it != m_requestMap.end();)
    {
        if (it->second->getType() == mediaSourceType)
        {
            it = m_requestMap.erase(it);
        }
        else
        {
            ++it;
        }
    }
}

void ActiveRequests::clear()
{
    std::unique_lock<std::mutex> lock{m_mutex};
    m_requestMap.clear();
}

AddSegmentStatus ActiveRequests::addSegment(std::uint32_t requestId,
                                            const std::unique_ptr<IMediaPipeline::MediaSegment> &segment)
{
    if (nullptr == segment || nullptr == segment->getData())
    {
        return AddSegmentStatus::ERROR;
    }

    std::shared_ptr<ActiveRequestsData> requestData;
    {
        std::unique_lock<std::mutex> lock{m_mutex};
        auto requestIter{m_requestMap.find(requestId)};
        if (requestIter != m_requestMap.end())
        {
            requestData = requestIter->second;
        }
    }

    if (requestData)
    {
        return requestData->addSegment(segment);
    }

    return AddSegmentStatus::ERROR;
}

std::shared_ptr<ActiveRequestsData> ActiveRequests::getRequest(std::uint32_t requestId) const
{
    std::unique_lock<std::mutex> lock{m_mutex};
    auto requestIter{m_requestMap.find(requestId)};
    if (requestIter != m_requestMap.end())
    {
        return requestIter->second;
    }

    return nullptr;
}
} // namespace firebolt::rialto::server
