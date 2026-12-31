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

namespace firebolt::rialto::server::capture
{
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
} // namespace firebolt::rialto::server::capture
