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

#include "MediaCommon.h"
#include <cstdint>
#include <memory>
#include <unistd.h>
#include <utility>
#include <vector>

namespace firebolt::rialto
{

/**
 * @brief Result of a video frame capture operation.
 */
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

/**
 * @brief Capture capabilities and slot limits reported by Rialto.
 */
struct VideoFrameCaptureCaps
{
    std::uint32_t drmFormat{0};   /**< DRM format of captured frames. */
    std::uint64_t drmModifier{0}; /**< DRM modifier of captured frames. */
    Size maximumContentSize;      /**< Maximum supported content dimensions. */
    uint32_t minimumSlots;        /**< Minimum number of capture slots required. */
    uint32_t maximumSlots;        /**< Maximum number of capture slots supported. */
    uint32_t admittedSlots;       /**< Number of slots chosen by Rialto for this capture. */
};

/**
 * @brief Identifies a DMA-BUF allocation referenced by a video frame.
 */
struct DmaBufObject
{
    uint64_t objectId{0};  /**< Opaque allocation identity, stable until dmaBufObjectsFlushed. */
    uint64_t sizeBytes{0}; /**< Size available for range validation. */
    int fd{-1};            /**< Owned descriptor; valid while this object/frame is retained. */
};

/**
 * @brief Describes one plane of a DRM-format video frame.
 */
struct VideoFramePlane
{
    uint32_t planeIndex;     /**< Plane index in the order defined by the DRM format. */
    uint64_t dmaBufObjectId; /**< The object that holds this plane. */
    uint64_t offsetBytes;    /**< Byte offset of the plane in its object. */
    uint64_t lengthBytes;    /**< Byte length of the plane. */
    uint32_t strideBytes;    /**< Byte stride of the plane. */
};

/**
 * @brief The YCbCr to RGB conversion matrix of a video frame.
 */
enum class VideoFrameColourMatrix : std::uint32_t
{
    UNKNOWN = 0, /**< Not reported. */
    BT601 = 1,   /**< ITU-R BT.601. */
    BT709 = 2,   /**< ITU-R BT.709. */
    BT2020 = 3   /**< ITU-R BT.2020. */
};

/**
 * @brief The sample range of a video frame.
 */
enum class VideoFrameColourRange : std::uint32_t
{
    UNKNOWN = 0, /**< Not reported. */
    FULL = 1,    /**< Full range. */
    NARROW = 2   /**< Narrow (limited) range. */
};

/**
 * @brief The chroma siting of a video frame along one axis.
 */
enum class VideoFrameChromaSiting : std::uint32_t
{
    UNKNOWN = 0, /**< Not reported. */
    COSITED = 1, /**< Chroma sample at offset 0. */
    MIDPOINT = 2 /**< Chroma sample at offset 0.5. */
};

/**
 * @brief Colour interpretation metadata for a video frame.
 *
 * UNKNOWN is valid only for RGB formats; a YUV frame carries a value other than UNKNOWN in every field.
 */
struct VideoFrameColourDescription
{
    VideoFrameColourMatrix matrix{VideoFrameColourMatrix::UNKNOWN};           /**< Colour conversion matrix. */
    VideoFrameColourRange range{VideoFrameColourRange::UNKNOWN};              /**< Colour range. */
    VideoFrameChromaSiting horizontalSiting{VideoFrameChromaSiting::UNKNOWN}; /**< Horizontal chroma siting. */
    VideoFrameChromaSiting verticalSiting{VideoFrameChromaSiting::UNKNOWN};   /**< Vertical chroma siting. */
};

/**
 * A captured video frame. Releasing the last reference returns the capture slot to Rialto.
 */
class IVideoFrame
{
public:
    virtual ~IVideoFrame() = default;

    virtual std::uint32_t getSlotIndex() const = 0;         /**< Capture slot containing the frame. */
    virtual std::int64_t getPresentationTimeNs() const = 0; /**< Presentation timestamp in ns. */
    virtual Size getBackingSize() const = 0;                /**< Backing allocation size in pixels. */
    virtual Rectangle getVisibleRegion() const = 0;         /**< Visible region within the backing frame. */
    virtual std::uint32_t getDrmFormat() const = 0;         /**< DRM format of the frame. */
    virtual std::uint64_t getDrmModifier() const = 0;       /**< DRM modifier of the frame. */
    virtual VideoFrameColourDescription getColourDescription() const = 0; /**< Colour interpretation metadata. */
    virtual const std::vector<DmaBufObject> &getObjects() const = 0;   /**< DMA-BUF allocations used by the planes. */
    virtual const std::vector<VideoFramePlane> &getPlanes() const = 0; /**< Plane layout in DRM format order. */
    virtual bool areDmaBufObjectsFlushed() const = 0;                  /**< Whether the DMA-BUF objects were flushed. */
};

/**
 * @brief Provides capabilities and access to the currently selected video frame.
 */
class IVideoFrameCapture
{
public:
    virtual ~IVideoFrameCapture() = default;

    /**
     * @brief Gets the capture capabilities and slot limits.
     *
     * @param[out] out Receives the reported capabilities.
     *
     * @return The result of the capability query.
     */
    virtual VideoFrameCaptureStatus getCapabilities(VideoFrameCaptureCaps &out) const = 0;

    /**
     * @brief Acquires the currently selected frame.
     *
     * @param[out] out Receives the frame on success.
     * @return The result of the acquisition.
     */
    virtual VideoFrameCaptureStatus acquireCurrentFrame(std::shared_ptr<IVideoFrame> &out) = 0;
};

/**
 * @brief Provides the factory interface for creating video frame capture instances.
 */
class IVideoFrameCaptureFactory
{
public:
    virtual ~IVideoFrameCaptureFactory() = default;

    /**
     * @brief Gets the video frame capture factory instance.
     *
     * @return The video frame capture factory instance.
     */
    static std::shared_ptr<IVideoFrameCaptureFactory> getFactory();

    /**
     * @brief Creates a video frame capture instance.
     *
     * @return The VideoFrameCapture instance.
     */
    virtual std::shared_ptr<IVideoFrameCapture> createVideoFrameCapture() = 0;
};

} // namespace firebolt::rialto

#endif // FIREBOLT_RIALTO_I_VIDEO_FRAME_CAPTURE_H_
