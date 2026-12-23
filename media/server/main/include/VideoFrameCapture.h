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

#ifndef FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_H_
#define FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_H_

#include "IVideoFrameCaptureServerInternal.h"
#include <cstdint>
#include <memory>
#include <mutex>
#include <set>
#include <utility>

namespace firebolt::rialto::server
{
class VideoFrameCaptureFactory : public IVideoFrameCaptureServerInternalFactory
{
public:
    std::shared_ptr<IVideoFrameCaptureServerInternal> createVideoFrameCapture() const override;
};

/**
 * @brief Server implementation of the public IVideoFrameCapture interface.
 *
 * One instance exists per video source attached with capture enabled and is found through session id + source id.
 * It maps HAL capture statuses to VideoFrameCaptureStatus and tracks frame leases so releases stay valid after
 * the source or pipeline is gone. HAL calls are serialized by m_mutex.
 */
class VideoFrameCapture : public IVideoFrameCaptureServerInternal
{
public:
    VideoFrameCapture() = default;
    ~VideoFrameCapture() override = default;

    VideoFrameCapture(const VideoFrameCapture &) = delete;
    VideoFrameCapture &operator=(const VideoFrameCapture &) = delete;
    VideoFrameCapture(VideoFrameCapture &&) = delete;
    VideoFrameCapture &operator=(VideoFrameCapture &&) = delete;

    firebolt::rialto::VideoFrameCaptureStatus getCapabilities(firebolt::rialto::VideoFrameCaptureCaps &out) const override;
    firebolt::rialto::VideoFrameCaptureStatus
    acquireCurrentFrame(std::shared_ptr<firebolt::rialto::IVideoFrame> &out) override;

    bool createPool() override;
    firebolt::rialto::VideoFrameCaptureStatus releaseFrame(std::uint32_t slotIndex,
                                                           std::uint64_t acquisitionToken) override;
    void retire() override;
    bool hasOutstandingFrames() const override;

private:
    mutable std::mutex m_mutex;
    bool m_poolAdmitted{false};
    bool m_retired{false};
    std::uint32_t m_admittedSlots{0};

    /**
     * @brief Acquired frame leases, as (slot index, acquisition token).
     */
    std::set<std::pair<std::uint32_t, std::uint64_t>> m_leases;
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_H_
