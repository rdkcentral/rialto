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

#ifndef FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_MOCK_H_
#define FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_MOCK_H_

#include "IVideoFrameCaptureServerInternal.h"
#include <gmock/gmock.h>

#include <memory>

namespace firebolt::rialto::server
{
class VideoFrameCaptureServerInternalFactoryMock : public IVideoFrameCaptureServerInternalFactory
{
public:
    MOCK_METHOD(std::shared_ptr<IVideoFrameCaptureServerInternal>, createVideoFrameCapture, (), (const, override));
};

class VideoFrameCaptureServerInternalMock : public IVideoFrameCaptureServerInternal
{
public:
    MOCK_METHOD(firebolt::rialto::VideoFrameCaptureStatus, getCapabilities,
                (firebolt::rialto::VideoFrameCaptureCaps & out), (const, override));
    MOCK_METHOD(firebolt::rialto::VideoFrameCaptureStatus, acquireCurrentFrame,
                (std::shared_ptr<firebolt::rialto::IVideoFrame> & out), (override));
    MOCK_METHOD(bool, createPool, (), (override));
    MOCK_METHOD(firebolt::rialto::capture::ICaptureSession *, getCaptureSession, (), (const, override));
    MOCK_METHOD(firebolt::rialto::VideoFrameCaptureStatus, releaseFrame,
                (std::uint32_t slotIndex, std::uint64_t acquisitionToken), (override));
    MOCK_METHOD(void, retire, (), (override));
    MOCK_METHOD(bool, hasOutstandingFrames, (), (const, override));
};
} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_MOCK_H_
