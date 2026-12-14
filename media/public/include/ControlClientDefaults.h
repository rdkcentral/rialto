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

#ifndef CONTROL_CLIENT_DEFAULTS_H_
#define CONTROL_CLIENT_DEFAULTS_H_

/**
 * @file ControlClientDefaults.h
 *
 * The definition of the ControlClientDefaults.
 *
 * This file comprises the definition of the ControlClientDefaults.
 * This is the class which adds default implementations for the ControlClient interface,
 * providing default behavior for the ControlClient methods which helps to maintain backward compatibility of Rialto interface.
 */

#include "IControlClient.h"

namespace firebolt::rialto
{
class ControlClientDefaults : public IControlClient
{
public:
    ControlClientDefaults() = default;
    virtual ~ControlClientDefaults() = default;

    void notifyApplicationState(ApplicationState) override;
};
} // namespace firebolt::rialto
#endif // CONTROL_CLIENT_DEFAULTS_H_
