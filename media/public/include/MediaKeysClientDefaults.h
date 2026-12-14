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

/**
 * @file MediaKeysClientDefaults.h
 *
 * The definition of the MediaKeysClientDefaults.
 *
 * This file comprises the definition of the MediaKeysClientDefaults.
 * This is the class which adds default implementations for the IMediaKeysClient interface,
 * providing default behavior for the IMediaKeysClient methods which helps to maintain backward compatibility of Rialto
 * interface.
 */

#ifndef MEDIA_KEYS_CLIENT_DEFAULTS_H_
#define MEDIA_KEYS_CLIENT_DEFAULTS_H_

#include "IMediaKeysClient.h"

namespace firebolt::rialto
{
class MediaKeysClientDefaults : public IMediaKeysClient
{
public:
    MediaKeysClientDefaults() = default;
    ~MediaKeysClientDefaults() override = default;

    void onLicenseRequest(int32_t keySessionId, const std::vector<unsigned char> &licenseRequestMessage,
                          const std::string &url) override;
    void onLicenseRenewal(int32_t keySessionId, const std::vector<unsigned char> &licenseRenewalMessage,
                          const std::string &url) override;
    void onLicenseRenewal(int32_t keySessionId, const std::vector<unsigned char> &licenseRenewalMessage);
    void onLicenseRelease(int32_t keySessionId, const std::vector<unsigned char> &licenseReleaseMessage,
                          const std::string &url) override;
    void onKeyStatusesChanged(int32_t keySessionId, const KeyStatusVector &keyStatuses) override;
};
} // namespace firebolt::rialto

#endif // MEDIA_KEYS_CLIENT_DEFAULTS_H_
