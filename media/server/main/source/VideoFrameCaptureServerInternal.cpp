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

#include "VideoFrameCaptureServerInternal.h"
#include "RialtoServerLogging.h"

#include <limits>
#include <stdexcept>
#include <utility>

namespace firebolt::rialto::server
{
std::shared_ptr<IVideoFrameCaptureServerInternalFactory> IVideoFrameCaptureServerInternalFactory::createFactory()
{
    try
    {
        return std::make_shared<VideoFrameCaptureServerInternalFactory>();
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create video frame capture server internal factory, reason: %s", e.what());
        return nullptr;
    }
}

VideoFrameCaptureStatus VideoFrameCaptureServerInternal::mapCaptureStatus(capture::CaptureStatus status)
{
    switch (status)
    {
    case capture::CaptureStatus::OK:
        return VideoFrameCaptureStatus::OK;
    case capture::CaptureStatus::NO_NEW_FRAME:
        return VideoFrameCaptureStatus::NO_NEW_FRAME;
    case capture::CaptureStatus::UNSUPPORTED:
        return VideoFrameCaptureStatus::UNSUPPORTED;
    case capture::CaptureStatus::INVALID_ARGUMENT:
        return VideoFrameCaptureStatus::INVALID_ARGUMENT;
    case capture::CaptureStatus::NO_RESOURCES:
        return VideoFrameCaptureStatus::NO_RESOURCES;
    case capture::CaptureStatus::NO_FRAME:
        return VideoFrameCaptureStatus::NO_FRAME;
    case capture::CaptureStatus::FATAL_ERROR:
        return VideoFrameCaptureStatus::FATAL_ERROR;
    case capture::CaptureStatus::CAPABILITIES_NOT_AVAILABLE_YET:
        return VideoFrameCaptureStatus::SESSION_NOT_READY;
    default:
        return VideoFrameCaptureStatus::FATAL_ERROR;
    }
}

VideoFrameCaptureServerInternal::VideoFrameCaptureServerInternal(
    wrappers::CaptureSessionPtr captureSession, const std::shared_ptr<IMainThreadFactory> &mainThreadFactory)
    : m_captureSession{std::move(captureSession)}
{
    m_mainThread = mainThreadFactory ? mainThreadFactory->getMainThread() : nullptr;
    if (!m_mainThread)
    {
        throw std::runtime_error("Failed to get the main thread");
    }
    m_mainThreadClientId = m_mainThread->registerClient();
}

VideoFrameCaptureServerInternal::~VideoFrameCaptureServerInternal()
{
    auto task = [&]()
    {
        m_captureSession.reset();
        m_mainThread->unregisterClient(m_mainThreadClientId);
    };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
}

VideoFrameCaptureStatus VideoFrameCaptureServerInternal::getCapabilities(VideoFrameCaptureCaps &out) const
{
    VideoFrameCaptureStatus status{VideoFrameCaptureStatus::FATAL_ERROR};
    auto task = [&]() { status = getCapabilitiesInternal(out); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

VideoFrameCaptureStatus VideoFrameCaptureServerInternal::acquireCurrentFrame(std::shared_ptr<IVideoFrame> &out)
{
    VideoFrameCaptureStatus status{VideoFrameCaptureStatus::FATAL_ERROR};
    auto task = [&]() { status = acquireCurrentFrameInternal(out); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

bool VideoFrameCaptureServerInternal::createPool()
{
    bool result{false};
    auto task = [&]() { result = createPoolInternal(); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return result;
}

capture::ICaptureSession *VideoFrameCaptureServerInternal::getCaptureSession() const
{
    capture::ICaptureSession *session{nullptr};
    auto task = [&]() { session = getCaptureSessionInternal(); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return session;
}

VideoFrameCaptureStatus VideoFrameCaptureServerInternal::releaseFrame(std::uint32_t slotIndex,
                                                                      std::uint64_t acquisitionToken)
{
    VideoFrameCaptureStatus status{VideoFrameCaptureStatus::FATAL_ERROR};
    auto task = [&]() { status = releaseFrameInternal(slotIndex, acquisitionToken); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

void VideoFrameCaptureServerInternal::retire()
{
    auto task = [&]() { retireInternal(); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
}

bool VideoFrameCaptureServerInternal::hasOutstandingFrames() const
{
    bool result{false};
    auto task = [&]() { result = hasOutstandingFramesInternal(); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return result;
}

VideoFrameCaptureStatus VideoFrameCaptureServerInternal::getCapabilitiesInternal(VideoFrameCaptureCaps &out) const
{
    if (!m_poolAdmitted)
    {
        return VideoFrameCaptureStatus::SESSION_NOT_READY;
    }

    out = m_capabilities;
    return VideoFrameCaptureStatus::OK;
}

VideoFrameCaptureStatus VideoFrameCaptureServerInternal::acquireCurrentFrameInternal(std::shared_ptr<IVideoFrame> &)
{
    return m_retired ? VideoFrameCaptureStatus::INVALID_ARGUMENT : VideoFrameCaptureStatus::SESSION_NOT_READY;
}

bool VideoFrameCaptureServerInternal::createPoolInternal()
{
    if (m_poolAdmitted || !m_captureSession)
    {
        return m_poolAdmitted;
    }

    capture::CaptureCapabilities halCapabilities{};
    const auto capabilitiesStatus = m_captureSession->getCapabilities(halCapabilities);
    if (capabilitiesStatus != capture::CaptureStatus::OK)
    {
        return false;
    }
    if (halCapabilities.maximumContentSize.width > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()) ||
        halCapabilities.maximumContentSize.height > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
    {
        return false;
    }

    const uint32_t admittedSlots{halCapabilities.minimumSlots};
    capture::CapturePool pool;
    if (m_captureSession->createPool(admittedSlots, pool) != capture::CaptureStatus::OK)
    {
        return false;
    }

    m_capabilities = {halCapabilities.drmFormat,
                      halCapabilities.drmModifier,
                      {static_cast<int32_t>(halCapabilities.maximumContentSize.width),
                       static_cast<int32_t>(halCapabilities.maximumContentSize.height)},
                      halCapabilities.minimumSlots,
                      halCapabilities.maximumSlots,
                      admittedSlots};
    m_admittedSlots = admittedSlots;
    m_poolAdmitted = true;
    return true;
}

capture::ICaptureSession *VideoFrameCaptureServerInternal::getCaptureSessionInternal() const
{
    return m_captureSession.get();
}

VideoFrameCaptureStatus VideoFrameCaptureServerInternal::releaseFrameInternal(std::uint32_t, std::uint64_t)
{
    return VideoFrameCaptureStatus::INVALID_ARGUMENT;
}

void VideoFrameCaptureServerInternal::retireInternal()
{
    m_retired = true;
}

bool VideoFrameCaptureServerInternal::hasOutstandingFramesInternal() const
{
    return !m_leases.empty();
}

std::shared_ptr<IVideoFrameCaptureServerInternal> VideoFrameCaptureServerInternalFactory::createVideoFrameCapture() const
{
    auto halFactory = wrappers::ICaptureHalLibraryFactory::createFactory();
    if (!halFactory)
    {
        return nullptr;
    }
    auto halLibrary = halFactory->getCaptureHalLibrary();
    if (!halLibrary)
    {
        return nullptr;
    }
    auto captureSession = halLibrary->createSession();
    if (!captureSession)
    {
        return nullptr;
    }

    try
    {
        return std::make_shared<VideoFrameCaptureServerInternal>(std::move(captureSession),
                                                                 IMainThreadFactory::createFactory());
    }
    catch (const std::exception &)
    {
        return nullptr;
    }
}
} // namespace firebolt::rialto::server
