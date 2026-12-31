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

#ifndef FIREBOLT_RIALTO_SERVER_CAPTURE_RECORD_VALIDATOR_H_
#define FIREBOLT_RIALTO_SERVER_CAPTURE_RECORD_VALIDATOR_H_

#include "ICaptureSession.h"

#include <unordered_map>
#include <vector>

namespace firebolt::rialto::server::capture
{
enum class CaptureRecordValidationRule
{
    NONE,
    CAPABILITIES_RECORD_SIZE,
    CAPABILITIES_MINIMUM_SLOTS,
    CAPABILITIES_SLOT_LIMIT_ORDER,
    CAPABILITIES_MAXIMUM_CONTENT_WIDTH,
    CAPABILITIES_MAXIMUM_CONTENT_HEIGHT,
    POOL_SLOT_COUNT,
    POOL_SLOT_INDEX,
    POOL_BACKING_WIDTH,
    POOL_BACKING_HEIGHT,
    POOL_TEMPLATE_OBJECT_ID,
    FRAME_SLOT,
    FRAME_ACQUISITION_TOKEN,
    FRAME_OBJECT_ID,
    FRAME_OBJECT_ID_DUPLICATE,
    FRAME_PLANE_OBJECT_REFERENCE,
    FRAME_DESCRIPTOR_MISSING,
    FRAME_DESCRIPTOR_DUPLICATE,
    FRAME_DESCRIPTOR_INVALID,
    FRAME_DESCRIPTOR_UNRELATED,
    FRAME_PLANE_COUNT,
    FRAME_PLANE_INDEX,
    FRAME_PLANE_STRIDE,
    FRAME_OBJECT_RANGE,
    FRAME_VISIBLE_REGION,
    FRAME_SLOT_ALREADY_LOCKED,
    FRAME_LOCKED_RANGE_OVERLAP,
    FRAME_COLOR_MATRIX,
    FRAME_COLOR_RANGE,
    FRAME_COLOR_HORIZONTAL_SITING,
    FRAME_COLOR_VERTICAL_SITING
};

enum class CaptureRecordValidationWarning
{
    NONE,
    NON_ZERO_VISIBLE_ORIGIN
};

struct CaptureRecordValidationResult
{
    bool valid{true};
    CaptureRecordValidationRule failedRule{CaptureRecordValidationRule::NONE};
    CaptureRecordValidationWarning warning{CaptureRecordValidationWarning::NONE};

    explicit operator bool() const { return valid; }
};

class CaptureRecordValidator
{
public:
    static CaptureRecordValidationResult
    validateCapabilities(const firebolt::rialto::capture::CaptureCapabilities &capabilities);
    static CaptureRecordValidationResult validatePool(const firebolt::rialto::capture::CapturePool &pool,
                                                      uint32_t requestedSlots,
                                                      const firebolt::rialto::capture::CaptureCapabilities &capabilities);
    static CaptureRecordValidationResult validateFrameIdentity(const firebolt::rialto::capture::CapturedFrame &frame,
                                                               const firebolt::rialto::capture::CapturePool &admittedPool);
    static CaptureRecordValidationResult validateFrameLayout(const firebolt::rialto::capture::CapturedFrame &frame);
    static CaptureRecordValidationResult validateFrameColor(const firebolt::rialto::capture::CapturedFrame &frame);
    CaptureRecordValidationResult validateFrameVisibleOrigin(const firebolt::rialto::capture::CapturedFrame &frame);
    CaptureRecordValidationResult validateAndLockFrame(const firebolt::rialto::capture::CapturedFrame &frame);
    bool releaseFrame(uint32_t slotIndex, uint64_t acquisitionToken);

private:
    struct LockedRange
    {
        uint32_t slotIndex;
        uint64_t objectId;
        uint64_t offsetBytes;
        uint64_t lengthBytes;
        uint64_t generation;
    };

    uint64_t m_objectIdentityGeneration{0};
    bool m_nonZeroVisibleOriginWarned{false};
    std::unordered_map<uint32_t, uint64_t> m_lockedSlots;
    std::vector<LockedRange> m_lockedRanges;
};
} // namespace firebolt::rialto::server::capture

#endif // FIREBOLT_RIALTO_SERVER_CAPTURE_RECORD_VALIDATOR_H_
