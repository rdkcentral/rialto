/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2024 Sky UK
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

#ifndef FIREBOLT_RIALTO_WRAPPERS_SQOEEE_PLUGIN_WRAPPER_H_
#define FIREBOLT_RIALTO_WRAPPERS_SQOEEE_PLUGIN_WRAPPER_H_

#ifndef MODULE_NAME
#define MODULE_NAME SqoeeeClient
#endif

#include "ISqoeePluginWrapper.h"
#include <com/com.h>
#include <core/core.h>
#ifdef RIALTO_ENABLE_SQOEEE
#include <interfaces/ISqoeee.h>
#endif // RIALTO_ENABLE_SQOEEE
#include <memory>
#include <plugins/Types.h>

namespace firebolt::rialto::wrappers
{
class SqoeePluginWrapper : public ISqoeePluginWrapper
{
public:
    SqoeePluginWrapper() = default;
    ~SqoeePluginWrapper() override;

    std::uint32_t open() override;
    bool isOperational() const override;
    std::uint32_t notifyMediaPipelineCreate(const std::string &appId, const std::string &pipelineId,
                                            const std::string &sourceId, const std::string &resolution, bool lowLatency,
                                            bool dolbyVision, const std::string &audioFormat,
                                            std::uint64_t timestampMs) override;
    std::uint32_t notifyMediaPipelineDestroy(const std::string &appId, const std::string &pipelineId,
                                             const std::string &sourceId, std::uint64_t timestampMs) override;
    std::uint32_t notifyFirstFrameReceived(const std::string &appId, const std::string &pipelineId,
                                           const std::string &sourceId, std::uint64_t timestampMs) override;

#ifdef RIALTO_ENABLE_SQOEEE
private:
    WPEFramework::RPC::SmartInterfaceType<WPEFramework::Exchange::ISqoeee> m_sqoeePlugin;
#endif // RIALTO_ENABLE_SQOEEE
};
} // namespace firebolt::rialto::wrappers

#endif // FIREBOLT_RIALTO_WRAPPERS_SQOEEE_PLUGIN_WRAPPER_H_
