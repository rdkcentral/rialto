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

#ifndef FIREBOLT_RIALTO_I_VIDEO_FRAME_CAPTURE_H_
#define FIREBOLT_RIALTO_I_VIDEO_FRAME_CAPTURE_H_

#include <stdint.h>

#include "Rectangle.h"
#include "Size.h"
#include <memory>
#include <vector>

namespace firebolt::rialto
{

enum class VideoFrameCaptureStatus
{
    OK,               /**< Success. */
    NO_NEW_FRAME,     /**< The current selection was already returned. */
    NO_FRAME,         /**< No valid selection exists. */
    UNSUPPORTED,      /**< The operation is not supported. */
    INVALID_ARGUMENT, /**< An argument or the call order is invalid. */
    NO_RESOURCES,     /**< A transient resource failure; the call may be retried. */
    FATAL_ERROR,      /**< Capture is unavailable for the rest of the session, or the server cannot be reached. */
    SESSION_NOT_READY /**< The capture has no admitted session: it is not attached, not committed, or stopped. */
};

struct VideoFrameCaptureCaps
{
    std::uint32_t drmFormat{0};
    std::uint64_t drmModifier{0};
    Size maximumContentSize;
    uint32_t minimumSlots;
    uint32_t maximumSlots;
    uint32_t admittedSlots; // chosen by Rialto for this capture
};

struct DmaBufObject
{
    uint64_t objectId;  /**< Opaque allocation identity, stable until dmaBufObjectsFlushed. */
    uint64_t sizeBytes; /**< Size available for range validation. */
};

struct VideoFramePlane
{
    uint32_t planeIndex;     /**< Plane index in the order defined by the DRM format. */
    uint64_t dmaBufObjectId; /**< The object that holds this plane. */
    uint64_t offsetBytes;    /**< Byte offset of the plane in its object. */
    uint64_t lengthBytes;    /**< Byte length of the plane. */
    uint32_t strideBytes;    /**< Byte stride of the plane. */
};

struct VideoFrameColourDescription
{
    std::uint32_t matrix{0};
    std::uint32_t range{0};
    std::uint32_t horizontalSiting{0};
    std::uint32_t verticalSiting{0};
};

class VideoFrame
{
public:
    virtual ~VideoFrame() = default;

    virtual std::uint32_t slotIndex() const = 0;
    virtual std::int64_t presentationTimeNs() const = 0;
    virtual Size backingSize() const = 0;
    virtual Rectangle visibleRegion() const = 0;
    virtual std::uint32_t drmFormat() const = 0;
    virtual std::uint64_t drmModifier() const = 0;
    virtual const VideoFrameColourDescription &colourDescription() const = 0;
    virtual const std::vector<DmaBufObject> &objects() const = 0;
    virtual const std::vector<VideoFramePlane> &planes() const = 0;
    virtual bool dmaBufObjectsFlushed() const = 0;
};

class IVideoFrameCapture
{
public:
    virtual ~IVideoFrameCapture() = default;

    virtual VideoFrameCaptureStatus getCapabilities(VideoFrameCaptureCaps &out) const = 0;
    virtual VideoFrameCaptureStatus acquireCurrentFrame(std::shared_ptr<VideoFrame> &out) = 0;
};

} // namespace firebolt::rialto

#endif // FIREBOLT_RIALTO_I_VIDEO_FRAME_CAPTURE_H_
