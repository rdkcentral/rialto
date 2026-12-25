/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2022 Sky UK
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

#include "Ocdm.h"
#include "OcdmCommon.h"
#include <dlfcn.h>

namespace firebolt::rialto::wrappers
{
std::mutex OcdmFactory::m_creationMutex;

std::shared_ptr<IOcdm> OcdmFactory::getOcdm() const
{
    std::lock_guard<std::mutex> lock{m_creationMutex};

    static std::shared_ptr<IOcdm> ocdm;
    if (!ocdm)
    {
        try
        {
            ocdm = std::make_shared<Ocdm>();
        }
        catch (const std::exception &e)
        {
        }
    }
    return ocdm;
}

MediaKeyErrorStatus Ocdm::isTypeSupported(const std::string &keySystem)
{
    // mimeType is currently ignored by ocdm
    OpenCDMError status = opencdm_is_type_supported(keySystem.c_str(), "");
    return convertOpenCdmError(status);
}

bool Ocdm::isBatchDecryptionSupported()
{
    void *handle = getOcdmLibraryHandle();
    return handle && (dlsym(handle, "opencdm_gstreamer_session_decrypt_buffer_multi_once") ||
                      dlsym(handle, "opencdm_gstreamer_session_decrypt_buffer_multi"));
}

} // namespace firebolt::rialto::wrappers
