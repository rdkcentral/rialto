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

#include "CaptureRecordValidator.h"

#include <fcntl.h>

#include <algorithm>
#include <limits>
#include <unordered_map>
#include <unordered_set>

namespace firebolt::rialto::server::capture
{
namespace
{
constexpr uint32_t kDrmFormatArgb8888{0x34325241};
constexpr uint32_t kDrmFormatNv12{0x3231564e};
constexpr uint32_t kDrmFormatYuv420{0x32315559};

bool planeStrideIsValid(uint32_t drmFormat, uint32_t planeIndex, uint32_t strideBytes, uint32_t width)
{
    const uint64_t lumaStride = static_cast<uint64_t>(width);
    const uint64_t rgbStride = lumaStride * 4;
    switch (drmFormat)
    {
    case kDrmFormatArgb8888:
        return planeIndex == 0 && strideBytes >= rgbStride;
    case kDrmFormatNv12:
        return planeIndex <= 1 && strideBytes >= lumaStride;
    case kDrmFormatYuv420:
        return (planeIndex == 0 && strideBytes >= lumaStride) || (planeIndex <= 2 && strideBytes >= lumaStride / 2);
    default:
        return false;
    }
}

bool isYuvFormat(uint32_t drmFormat)
{
    return drmFormat == kDrmFormatNv12 || drmFormat == kDrmFormatYuv420;
}

size_t expectedPlaneCount(uint32_t drmFormat)
{
    switch (drmFormat)
    {
    case kDrmFormatArgb8888:
        return 1;
    case kDrmFormatNv12:
        return 2;
    case kDrmFormatYuv420:
        return 3;
    default:
        return 0;
    }
}
} // namespace

CaptureRecordValidationResult
CaptureRecordValidator::validateCapabilities(const firebolt::rialto::capture::CaptureCapabilities &capabilities)
{
    using firebolt::rialto::capture::CaptureCapabilities;

    if (capabilities.size < sizeof(CaptureCapabilities))
    {
        return {false, CaptureRecordValidationRule::CAPABILITIES_RECORD_SIZE};
    }
    if (capabilities.minimumSlots == 0)
    {
        return {false, CaptureRecordValidationRule::CAPABILITIES_MINIMUM_SLOTS};
    }
    if (capabilities.minimumSlots > capabilities.maximumSlots)
    {
        return {false, CaptureRecordValidationRule::CAPABILITIES_SLOT_LIMIT_ORDER};
    }
    if (capabilities.maximumContentSize.width == 0)
    {
        return {false, CaptureRecordValidationRule::CAPABILITIES_MAXIMUM_CONTENT_WIDTH};
    }
    if (capabilities.maximumContentSize.height == 0)
    {
        return {false, CaptureRecordValidationRule::CAPABILITIES_MAXIMUM_CONTENT_HEIGHT};
    }

    return {};
}

CaptureRecordValidationResult
CaptureRecordValidator::validatePool(const firebolt::rialto::capture::CapturePool &pool, uint32_t requestedSlots,
                                     const firebolt::rialto::capture::CaptureCapabilities &capabilities)
{
    if (pool.slotLayouts.size() != requestedSlots)
    {
        return {false, CaptureRecordValidationRule::POOL_SLOT_COUNT};
    }

    for (uint32_t index = 0; index < pool.slotLayouts.size(); ++index)
    {
        if (pool.slotLayouts[index].slotIndex != index)
        {
            return {false, CaptureRecordValidationRule::POOL_SLOT_INDEX};
        }
        for (const auto &plane : pool.slotLayouts[index].planes)
        {
            if (plane.dmaBufObjectId != 0)
            {
                return {false, CaptureRecordValidationRule::POOL_TEMPLATE_OBJECT_ID};
            }
        }
    }

    if (pool.backingSize.width > capabilities.maximumContentSize.width)
    {
        return {false, CaptureRecordValidationRule::POOL_BACKING_WIDTH};
    }
    if (pool.backingSize.height > capabilities.maximumContentSize.height)
    {
        return {false, CaptureRecordValidationRule::POOL_BACKING_HEIGHT};
    }

    return {};
}

CaptureRecordValidationResult
CaptureRecordValidator::validateFrameIdentity(const firebolt::rialto::capture::CapturedFrame &frame,
                                              const firebolt::rialto::capture::CapturePool &admittedPool)
{
    if (frame.slotIndex >= admittedPool.slotLayouts.size() ||
        admittedPool.slotLayouts[frame.slotIndex].slotIndex != frame.slotIndex)
    {
        return {false, CaptureRecordValidationRule::FRAME_SLOT};
    }
    if (frame.acquisitionToken == firebolt::rialto::capture::kInvalidAcquisitionToken)
    {
        return {false, CaptureRecordValidationRule::FRAME_ACQUISITION_TOKEN};
    }

    std::unordered_set<uint64_t> listedObjects;
    for (const auto &object : frame.dmaBufObjects)
    {
        if (object.objectId == 0)
        {
            return {false, CaptureRecordValidationRule::FRAME_OBJECT_ID};
        }
        if (!listedObjects.insert(object.objectId).second)
        {
            return {false, CaptureRecordValidationRule::FRAME_OBJECT_ID_DUPLICATE};
        }
    }

    std::unordered_set<uint64_t> referencedObjects;
    for (const auto &plane : frame.planes)
    {
        if (plane.dmaBufObjectId == 0 || listedObjects.find(plane.dmaBufObjectId) == listedObjects.end())
        {
            return {false, CaptureRecordValidationRule::FRAME_PLANE_OBJECT_REFERENCE};
        }
        referencedObjects.insert(plane.dmaBufObjectId);
    }

    std::unordered_set<uint64_t> exportedObjects;
    for (const auto &exported : frame.exportedDmaBufs)
    {
        if (referencedObjects.find(exported.dmaBufObjectId) == referencedObjects.end())
        {
            return {false, CaptureRecordValidationRule::FRAME_DESCRIPTOR_UNRELATED};
        }
        if (!exportedObjects.insert(exported.dmaBufObjectId).second)
        {
            return {false, CaptureRecordValidationRule::FRAME_DESCRIPTOR_DUPLICATE};
        }
        if (exported.fd < 0 || fcntl(exported.fd, F_GETFD) == -1)
        {
            return {false, CaptureRecordValidationRule::FRAME_DESCRIPTOR_INVALID};
        }
    }

    if (exportedObjects.size() != referencedObjects.size())
    {
        return {false, CaptureRecordValidationRule::FRAME_DESCRIPTOR_MISSING};
    }

    return {};
}

CaptureRecordValidationResult
CaptureRecordValidator::validateFrameLayout(const firebolt::rialto::capture::CapturedFrame &frame)
{
    const size_t planeCount = expectedPlaneCount(frame.capabilities.drmFormat);
    if (planeCount == 0 || frame.planes.size() != planeCount)
    {
        return {false, CaptureRecordValidationRule::FRAME_PLANE_COUNT};
    }

    std::unordered_map<uint64_t, uint64_t> objectSizes;
    for (const auto &object : frame.dmaBufObjects)
    {
        objectSizes[object.objectId] = object.sizeBytes;
    }

    for (uint32_t index = 0; index < frame.planes.size(); ++index)
    {
        const auto &plane = frame.planes[index];
        if (plane.planeIndex != index)
        {
            return {false, CaptureRecordValidationRule::FRAME_PLANE_INDEX};
        }
        if (!planeStrideIsValid(frame.capabilities.drmFormat, plane.planeIndex, plane.strideBytes,
                                frame.backingSize.width))
        {
            return {false, CaptureRecordValidationRule::FRAME_PLANE_STRIDE};
        }

        const auto object = objectSizes.find(plane.dmaBufObjectId);
        if (object == objectSizes.end() || plane.offsetBytes > object->second ||
            plane.lengthBytes > object->second - plane.offsetBytes)
        {
            return {false, CaptureRecordValidationRule::FRAME_OBJECT_RANGE};
        }
    }

    if (frame.visibleRegion.x > frame.backingSize.width ||
        frame.visibleRegion.size.width > frame.backingSize.width - frame.visibleRegion.x ||
        frame.visibleRegion.y > frame.backingSize.height ||
        frame.visibleRegion.size.height > frame.backingSize.height - frame.visibleRegion.y)
    {
        return {false, CaptureRecordValidationRule::FRAME_VISIBLE_REGION};
    }

    return {};
}

CaptureRecordValidationResult
CaptureRecordValidator::validateFrameColor(const firebolt::rialto::capture::CapturedFrame &frame)
{
    if (!isYuvFormat(frame.capabilities.drmFormat))
    {
        return {};
    }

    using firebolt::rialto::capture::CaptureChromaSiting;
    using firebolt::rialto::capture::CaptureSampleRange;
    using firebolt::rialto::capture::CaptureYcbcrMatrix;

    const auto &color = frame.colorDescription;
    if (color.matrix == CaptureYcbcrMatrix::UNKNOWN)
    {
        return {false, CaptureRecordValidationRule::FRAME_COLOR_MATRIX};
    }
    if (color.range == CaptureSampleRange::UNKNOWN)
    {
        return {false, CaptureRecordValidationRule::FRAME_COLOR_RANGE};
    }
    if (color.horizontalSiting == CaptureChromaSiting::UNKNOWN)
    {
        return {false, CaptureRecordValidationRule::FRAME_COLOR_HORIZONTAL_SITING};
    }
    if (color.verticalSiting == CaptureChromaSiting::UNKNOWN)
    {
        return {false, CaptureRecordValidationRule::FRAME_COLOR_VERTICAL_SITING};
    }

    return {};
}

CaptureRecordValidationResult
CaptureRecordValidator::validateFrameVisibleOrigin(const firebolt::rialto::capture::CapturedFrame &frame)
{
    const auto result = validateFrameLayout(frame);
    if (!result)
    {
        return result;
    }

    if ((frame.visibleRegion.x != 0 || frame.visibleRegion.y != 0) && !m_nonZeroVisibleOriginWarned)
    {
        m_nonZeroVisibleOriginWarned = true;
        return {true, CaptureRecordValidationRule::NONE, CaptureRecordValidationWarning::NON_ZERO_VISIBLE_ORIGIN};
    }

    return {};
}

CaptureRecordValidationResult
CaptureRecordValidator::validateAndLockFrame(const firebolt::rialto::capture::CapturedFrame &frame)
{
    if (frame.dmaBufObjectsFlushed)
    {
        ++m_objectIdentityGeneration;
        m_lockedRanges.clear();
    }

    if (m_lockedSlots.find(frame.slotIndex) != m_lockedSlots.end())
    {
        return {false, CaptureRecordValidationRule::FRAME_SLOT_ALREADY_LOCKED};
    }

    for (const auto &plane : frame.planes)
    {
        if (plane.lengthBytes > std::numeric_limits<uint64_t>::max() - plane.offsetBytes)
        {
            return {false, CaptureRecordValidationRule::FRAME_OBJECT_RANGE};
        }
        const uint64_t end = plane.offsetBytes + plane.lengthBytes;
        for (const auto &locked : m_lockedRanges)
        {
            if (locked.slotIndex == frame.slotIndex || locked.generation != m_objectIdentityGeneration ||
                locked.objectId != plane.dmaBufObjectId)
            {
                continue;
            }
            const uint64_t lockedEnd = locked.offsetBytes + locked.lengthBytes;
            if (plane.lengthBytes != 0 && locked.lengthBytes != 0 && plane.offsetBytes < lockedEnd &&
                locked.offsetBytes < end)
            {
                return {false, CaptureRecordValidationRule::FRAME_LOCKED_RANGE_OVERLAP};
            }
        }
    }

    m_lockedSlots.emplace(frame.slotIndex, frame.acquisitionToken);
    for (const auto &plane : frame.planes)
    {
        m_lockedRanges.push_back(
            {frame.slotIndex, plane.dmaBufObjectId, plane.offsetBytes, plane.lengthBytes, m_objectIdentityGeneration});
    }
    return {};
}

bool CaptureRecordValidator::releaseFrame(uint32_t slotIndex, uint64_t acquisitionToken)
{
    const auto locked = m_lockedSlots.find(slotIndex);
    if (locked == m_lockedSlots.end() || locked->second != acquisitionToken)
    {
        return false;
    }

    m_lockedSlots.erase(locked);
    m_lockedRanges.erase(std::remove_if(m_lockedRanges.begin(), m_lockedRanges.end(),
                                        [slotIndex](const LockedRange &range) { return range.slotIndex == slotIndex; }),
                         m_lockedRanges.end());
    return true;
}
} // namespace firebolt::rialto::server::capture
