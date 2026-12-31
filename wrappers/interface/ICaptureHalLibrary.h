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

#ifndef FIREBOLT_RIALTO_WRAPPERS_I_CAPTURE_HAL_LIBRARY_H_
#define FIREBOLT_RIALTO_WRAPPERS_I_CAPTURE_HAL_LIBRARY_H_

#include "ICaptureSession.h"
#include <functional>
#include <memory>

namespace firebolt::rialto::wrappers
{
class ICaptureHalLibrary;

/**
 * @brief Owns a session with a deleter that retains its loaded library state.
 *
 * The deleter destroys the vendor session before releasing library ownership.
 */
using CaptureSessionPtr = std::unique_ptr<capture::ICaptureSession, std::function<void(capture::ICaptureSession *)>>;

class ICaptureHalLibraryFactory
{
public:
    ICaptureHalLibraryFactory() = default;
    virtual ~ICaptureHalLibraryFactory() = default;

    static std::shared_ptr<ICaptureHalLibraryFactory> createFactory();

    /**
     * @brief Gets the wrapper without loading the vendor library.
     * @return The wrapper, or nullptr on error.
     */
    virtual std::shared_ptr<ICaptureHalLibrary> getCaptureHalLibrary() const = 0;
};

class ICaptureHalLibrary
{
public:
    ICaptureHalLibrary() = default;
    virtual ~ICaptureHalLibrary() = default;

    ICaptureHalLibrary(const ICaptureHalLibrary &) = delete;
    ICaptureHalLibrary &operator=(const ICaptureHalLibrary &) = delete;
    ICaptureHalLibrary(ICaptureHalLibrary &&) = delete;
    ICaptureHalLibrary &operator=(ICaptureHalLibrary &&) = delete;

    /**
     * @brief Loads the HAL on demand and creates a session.
     *
     * Returns no usable session and reports load/factory/creation failures explicitly.
     * Every live session retains the library until after vendor-session destruction.
     */
    virtual CaptureSessionPtr createSession() = 0;
};
} // namespace firebolt::rialto::wrappers

#endif // FIREBOLT_RIALTO_WRAPPERS_I_CAPTURE_HAL_LIBRARY_H_
