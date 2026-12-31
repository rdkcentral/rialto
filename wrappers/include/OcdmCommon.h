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

#ifndef FIREBOLT_RIALTO_WRAPPERS_OCDM_COMMON_H_
#define FIREBOLT_RIALTO_WRAPPERS_OCDM_COMMON_H_

#include "IOcdmSession.h"
#include "opencdm/open_cdm.h"
#include <MediaCommon.h>

namespace firebolt::rialto::wrappers
{
/**
 * @brief Convers the OpenCdmError status to a MediaKeyErrorStatus.
 *
 * @param[in] status    : The open cdm error status.
 *
 * @retval the media key error status.
 */
firebolt::rialto::MediaKeyErrorStatus convertOpenCdmError(const OpenCDMError &status);

/**
 * @brief Converts the OpenCDM error status to a DecryptionStatus.
 *
 * @param[in] status    : The open cdm error status.
 *
 * @retval the decryption status.
 */
DecryptionStatus convertDecryptionStatus(const OpenCDMError &status);

/**
 * @brief Gets the handle of the ocdm library, used to look up the optional symbols.
 *
 * @retval the library handle or null if the library could not be opened.
 */
void *getOcdmLibraryHandle();
} // namespace firebolt::rialto::wrappers

#endif // FIREBOLT_RIALTO_WRAPPERS_OCDM_COMMON_H_
