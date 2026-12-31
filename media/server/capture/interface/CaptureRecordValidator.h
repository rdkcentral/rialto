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
    POOL_TEMPLATE_OBJECT_ID
};

struct CaptureRecordValidationResult
{
    bool valid{true};
    CaptureRecordValidationRule failedRule{CaptureRecordValidationRule::NONE};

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
};
} // namespace firebolt::rialto::server::capture

#endif // FIREBOLT_RIALTO_SERVER_CAPTURE_RECORD_VALIDATOR_H_
