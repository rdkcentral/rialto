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

#include "MediaKeysClientDefaults.h"
#include <gtest/gtest.h>

using namespace firebolt::rialto;

TEST(MediaKeysClientDefaultsTest, OnLicenseRequest)
{
    MediaKeysClientDefaults defaults;
    defaults.onLicenseRequest(0, {}, "");
}

TEST(MediaKeysClientDefaultsTest, OnLicenseRenewal)
{
    MediaKeysClientDefaults defaults;
    defaults.onLicenseRenewal(0, {}, "");
}

TEST(MediaKeysClientDefaultsTest, OnLicenseRenewalWithoutUrl)
{
    MediaKeysClientDefaults defaults;
    defaults.onLicenseRenewal(0, {});
}

TEST(MediaKeysClientDefaultsTest, OnLicenseRelease)
{
    MediaKeysClientDefaults defaults;
    defaults.onLicenseRelease(0, {}, "");
}

TEST(MediaKeysClientDefaultsTest, OnKeyStatusesChanged)
{
    MediaKeysClientDefaults defaults;
    defaults.onKeyStatusesChanged(0, {});
}
