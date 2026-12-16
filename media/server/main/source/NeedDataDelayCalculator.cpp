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

#include "NeedDataDelayCalculator.h"

namespace
{
constexpr std::chrono::milliseconds kDefaultNeedMediaDataResendTimeMs{15};
constexpr std::chrono::milliseconds kMaxDelayMs{500};
} // namespace

namespace firebolt::rialto::server
{
NeedDataDelayCalculator::NeedDataDelayCalculator()
{
    m_delays.fill(kDefaultNeedMediaDataResendTimeMs);
}

std::chrono::milliseconds NeedDataDelayCalculator::getNeedMediaDataDelay(MediaSourceType mediaSourceType)
{
    return m_delays[static_cast<std::size_t>(mediaSourceType)];
}

void NeedDataDelayCalculator::increaseNeedMediaDataDelay(MediaSourceType mediaSourceType)
{
    auto &delay = m_delays[static_cast<std::size_t>(mediaSourceType)];

    if (delay * 2 < kMaxDelayMs)
    {
        delay *= 2;
    }
}

void NeedDataDelayCalculator::decreaseNeedMediaDataDelay(MediaSourceType mediaSourceType)
{
    auto &delay = m_delays[static_cast<std::size_t>(mediaSourceType)];

    if (delay / 2 >= kDefaultNeedMediaDataResendTimeMs)
    {
        delay /= 2;
    }
}

void NeedDataDelayCalculator::resetMediaDataDelay(MediaSourceType mediaSourceType)
{
    m_delays[static_cast<std::size_t>(mediaSourceType)] = kDefaultNeedMediaDataResendTimeMs;
}

void NeedDataDelayCalculator::resetMediaDataDelay()
{

    m_delays.fill(kDefaultNeedMediaDataResendTimeMs);

}
} // namespace firebolt::rialto::server
