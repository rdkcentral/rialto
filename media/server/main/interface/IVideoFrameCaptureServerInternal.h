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

#ifndef FIREBOLT_RIALTO_SERVER_I_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_H_
#define FIREBOLT_RIALTO_SERVER_I_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_H_

/**
 * @file IVideoFrameCaptureServerInternal.h
 *
 * Server-only extension of the public IVideoFrameCapture interface. It adds only the operations Rialto needs
 * beyond the public contract: pool admission, token-matched frame release and retirement. It is not installed
 * as public client API.
 */

#include "ICaptureSession.h"
#include "IVideoFrameCapture.h"
#include <cstdint>
#include <memory>

namespace firebolt::rialto::server
{
class IVideoFrameCaptureServerInternal;

/**
 * @brief IVideoFrameCaptureServerInternal factory class, returns a concrete implementation.
 */
class IVideoFrameCaptureServerInternalFactory
{
public:
    virtual ~IVideoFrameCaptureServerInternalFactory() = default;

    /**
     * @brief Gets the factory instance.
     *
     * @retval the factory instance or null on error.
     */
    static std::shared_ptr<IVideoFrameCaptureServerInternalFactory> createFactory();

    /**
     * @brief Creates a server capture backed by a new HAL capture session.
     *
     * @retval the capture instance or null if the HAL session could not be created.
     */
    virtual std::shared_ptr<IVideoFrameCaptureServerInternal> createVideoFrameCapture() const = 0;
};

class IVideoFrameCaptureServerInternal : public firebolt::rialto::IVideoFrameCapture
{
public:
    ~IVideoFrameCaptureServerInternal() override = default;

    /**
     * @brief Admits the capture pool once the sink has reached the configured READY state.
     *
     * Queries the HAL capabilities (retrying a retryable "not available yet" result within the READY budget),
     * requests the slot count chosen by Rialto and creates the pool exactly once. Until it succeeds,
     * getCapabilities() returns SESSION_NOT_READY.
     *
     * @retval true if the pool was admitted.
     */
    virtual bool createPool() = 0;

    /**
     * @brief Returns the borrowed HAL session used to configure the platform video sink.
     *
     * The pointer remains owned by the capture and is valid for sink setup while the capture is alive.
     */
    virtual firebolt::rialto::capture::ICaptureSession *getCaptureSession() const = 0;

    /**
     * @brief Releases the frame lock identified by the slot and the acquisition token.
     *
     * Remains valid after retire(), for frames acquired before retirement.
     *
     * @param[in] slotIndex         The slot of the acquired frame.
     * @param[in] acquisitionToken  The token returned with the acquired frame.
     *
     * @retval the result of the release; INVALID_ARGUMENT if the slot is not locked or the token does not match.
     */
    virtual firebolt::rialto::VideoFrameCaptureStatus releaseFrame(std::uint32_t slotIndex,
                                                                   std::uint64_t acquisitionToken) = 0;

    /**
     * @brief Stops further acquisition, e.g. on source removal or pipeline stop.
     *
     * Already acquired frames remain valid until released.
     */
    virtual void retire() = 0;

    /**
     * @brief Checks whether any acquired frame has not been released yet.
     *
     * @retval true if at least one frame lease is outstanding.
     */
    virtual bool hasOutstandingFrames() const = 0;
};

} // namespace firebolt::rialto::server

#endif // FIREBOLT_RIALTO_SERVER_I_VIDEO_FRAME_CAPTURE_SERVER_INTERNAL_H_
