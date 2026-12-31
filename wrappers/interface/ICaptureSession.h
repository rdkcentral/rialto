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

#ifndef FIREBOLT_RIALTO_CAPTURE_I_CAPTURE_SESSION_H_
#define FIREBOLT_RIALTO_CAPTURE_I_CAPTURE_SESSION_H_

/**
 * @file ICaptureSession.h
 *
 * Rialto-owned SoC capture contract shared with the vendor implementation.
 * Rialto and the vendor library must use the same header revision and compatible
 * C++ runtimes. No exception may escape a HAL call.
 */

#include <cstdint>
#include <limits>
#include <vector>

namespace firebolt::rialto::capture
{
enum class CaptureStatus : uint32_t
{
    OK,
    NO_NEW_FRAME,
    UNSUPPORTED,
    INVALID_ARGUMENT,
    NO_RESOURCES,
    NO_FRAME,
    FATAL_ERROR,
    CAPABILITIES_NOT_AVAILABLE_YET /**< Capabilities are unavailable before configured READY. */
};

constexpr uint32_t kInvalidCaptureSlotIndex = std::numeric_limits<uint32_t>::max();
constexpr uint64_t kInvalidAcquisitionToken = 0;

struct Size
{
    uint32_t width;
    uint32_t height;
};

struct Rectangle
{
    uint32_t x;
    uint32_t y;
    Size size;
};

/**
 * @brief Configured format and inclusive pool limits.
 *
 * Limits satisfy 1 <= minimumSlots <= maximumSlots and count retained frames,
 * not DMA-BUF objects. maximumSlots preserves resources for normal playback.
 */
struct CaptureCapabilities
{
    uint32_t size{sizeof(CaptureCapabilities)};
    uint32_t drmFormat;
    uint64_t drmModifier;
    Size maximumContentSize;
    uint32_t minimumSlots;
    uint32_t maximumSlots;
};

enum class CaptureYcbcrMatrix : uint32_t
{
    UNKNOWN = 0,
    BT601 = 1,
    BT709 = 2,
    BT2020 = 3,
};

enum class CaptureSampleRange : uint32_t
{
    UNKNOWN = 0,
    FULL = 1,
    NARROW = 2,
};

enum class CaptureChromaSiting : uint32_t
{
    UNKNOWN = 0,
    COSITED = 1,
    MIDPOINT = 2,
};

/**
 * @brief Effective colour interpretation.
 *
 * UNKNOWN is valid only for an empty record or fields not applicable to RGB.
 */
struct CaptureColorDescription
{
    CaptureYcbcrMatrix matrix{CaptureYcbcrMatrix::UNKNOWN};
    CaptureSampleRange range{CaptureSampleRange::UNKNOWN};
    CaptureChromaSiting horizontalSiting{CaptureChromaSiting::UNKNOWN};
    CaptureChromaSiting verticalSiting{CaptureChromaSiting::UNKNOWN};
};

/**
 * @brief DMA-BUF allocation identity and available size.
 *
 * IDs are opaque and non-zero in acquired frames; zero denotes an unbound pool template.
 */
struct DmaBufObject
{
    uint64_t objectId;
    uint64_t sizeBytes;
};

struct FramePlane
{
    uint32_t planeIndex;
    uint64_t dmaBufObjectId;
    uint64_t offsetBytes;
    uint64_t lengthBytes;
    uint32_t strideBytes;
};

struct CaptureSlotLayout
{
    uint32_t slotIndex;             /**< Position in CapturePool::slotLayouts. */
    std::vector<FramePlane> planes; /**< Template planes with zero object IDs. */
};

/**
 * @brief Middleware-owned exported descriptor.
 *
 * Middleware sets fd to -1 after closing it or transferring it to a consuming import.
 */
struct ExportedDmaBuf
{
    uint64_t dmaBufObjectId;
    int fd{-1};
};

struct CapturePool
{
    Size backingSize;
    std::vector<CaptureSlotLayout> slotLayouts;
};

/**
 * @brief Acquired description, lock identity and exported descriptors.
 *
 * A valid slot and matching token represent one release obligation. Destruction
 * neither closes descriptors nor releases the lock. Records cannot be copied or moved.
 */
struct CapturedFrame
{
    uint32_t slotIndex{kInvalidCaptureSlotIndex};
    uint64_t acquisitionToken{kInvalidAcquisitionToken};
    int64_t presentationTimeNs;
    Rectangle visibleRegion;
    bool dmaBufObjectsFlushed{false};
    CaptureCapabilities capabilities{};
    CaptureColorDescription colorDescription{};
    Size backingSize{};
    std::vector<DmaBufObject> dmaBufObjects;
    std::vector<FramePlane> planes;
    std::vector<ExportedDmaBuf> exportedDmaBufs;

    CapturedFrame() : presentationTimeNs{0}, visibleRegion{} {}
    CapturedFrame(const CapturedFrame &) = delete;
    CapturedFrame &operator=(const CapturedFrame &) = delete;
    CapturedFrame(CapturedFrame &&) = delete;
    CapturedFrame &operator=(CapturedFrame &&) = delete;
    ~CapturedFrame() = default;
};

/**
 * @brief Session owned by middleware; calls within a session are serialized.
 */
class ICaptureSession
{
public:
    virtual ~ICaptureSession() = default;

    /**
     * @brief Reports configured capabilities without allocating or exporting FDs.
     *
     * Returns CAPABILITIES_NOT_AVAILABLE_YET before configured READY.
     * Every non-OK result leaves out unchanged.
     */
    virtual CaptureStatus getCapabilities(CaptureCapabilities &out) const = 0;

    /**
     * @brief Admits capacity once after configured NULL-to-READY and returns FD-free layout.
     *
     * slotCount must be within the configured inclusive limits.
     * Every non-OK result leaves outPool unchanged.
     */
    virtual CaptureStatus createPool(uint32_t slotCount, CapturePool &outPool) = 0;

    /**
     * @brief Locks the selected frame into an empty record.
     *
     * Every non-OK result leaves outFrame unchanged and creates no release obligation.
     */
    virtual CaptureStatus acquireCurrentFrame(CapturedFrame &outFrame) = 0;

    /**
     * @brief Releases the matching acquired lock after downstream use ends.
     *
     * Does not inspect or close descriptors. On OK, invalidates the slot and token.
     */
    virtual CaptureStatus releaseFrame(CapturedFrame &frame) = 0;
};

using CreateCaptureSessionFunction = ICaptureSession *(*)();
} // namespace firebolt::rialto::capture

/**
 * @brief Vendor factory returning an owned session or nullptr.
 *
 * Middleware deletes the result through ICaptureSession's virtual destructor.
 */
extern "C" firebolt::rialto::capture::ICaptureSession *createCaptureSession();

#endif // FIREBOLT_RIALTO_CAPTURE_I_CAPTURE_SESSION_H_
