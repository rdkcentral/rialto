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

#ifndef FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_H_
#define FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_H_

#include "ICaptureHalLibrary.h"
#include "IMainThread.h"
#include "IVideoFrameCaptureServerInternal.h"

#include <cstdint>
#include <memory>
#include <set>
#include <utility>

namespace firebolt::rialto::server
{
class VideoFrameCaptureServerInternalFactory : public IVideoFrameCaptureServerInternalFactory
{
public:
    std::shared_ptr<IVideoFrameCaptureServerInternal> createVideoFrameCapture() const override;
};

class VideoFrameCaptureServerInternal : public IVideoFrameCaptureServerInternal
{
public:
    static firebolt::rialto::VideoFrameCaptureStatus mapCaptureStatus(firebolt::rialto::capture::CaptureStatus status);

    VideoFrameCaptureServerInternal(wrappers::CaptureSessionPtr captureSession,
                                    const std::shared_ptr<IMainThreadFactory> &mainThreadFactory);
    ~VideoFrameCaptureServerInternal() override;

    VideoFrameCaptureServerInternal(const VideoFrameCaptureServerInternal &) = delete;
    VideoFrameCaptureServerInternal &operator=(const VideoFrameCaptureServerInternal &) = delete;
    VideoFrameCaptureServerInternal(VideoFrameCaptureServerInternal &&) = delete;
    VideoFrameCaptureServerInternal &operator=(VideoFrameCaptureServerInternal &&) = delete;

    firebolt::rialto::VideoFrameCaptureStatus getCapabilities(firebolt::rialto::VideoFrameCaptureCaps &out) const override;
    firebolt::rialto::VideoFrameCaptureStatus
    acquireCurrentFrame(std::shared_ptr<firebolt::rialto::IVideoFrame> &out) override;
    bool createPool() override;
    firebolt::rialto::capture::ICaptureSession *getCaptureSession() const override;
    firebolt::rialto::VideoFrameCaptureStatus releaseFrame(std::uint32_t slotIndex,
                                                           std::uint64_t acquisitionToken) override;
    void retire() override;
    bool hasOutstandingFrames() const override;

private:
    firebolt::rialto::VideoFrameCaptureStatus getCapabilitiesInternal(firebolt::rialto::VideoFrameCaptureCaps &out) const;
    firebolt::rialto::VideoFrameCaptureStatus
    acquireCurrentFrameInternal(std::shared_ptr<firebolt::rialto::IVideoFrame> &out);
    bool createPoolInternal();
    firebolt::rialto::capture::ICaptureSession *getCaptureSessionInternal() const;
    firebolt::rialto::VideoFrameCaptureStatus releaseFrameInternal(std::uint32_t slotIndex,
                                                                   std::uint64_t acquisitionToken);
    void retireInternal();
    bool hasOutstandingFramesInternal() const;

    wrappers::CaptureSessionPtr m_captureSession;
    std::shared_ptr<IMainThread> m_mainThread;
    uint32_t m_mainThreadClientId{0};
    bool m_poolAdmitted{false};
    bool m_retired{false};
    std::uint32_t m_admittedSlots{0};
    firebolt::rialto::VideoFrameCaptureCaps m_capabilities;
    std::set<std::pair<std::uint32_t, std::uint64_t>> m_leases;
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_H_
