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

#ifndef FIREBOLT_RIALTO_WRAPPERS_I_SQOEEE_PLUGIN_WRAPPER_H_
#define FIREBOLT_RIALTO_WRAPPERS_I_SQOEEE_PLUGIN_WRAPPER_H_

#include <cstdint>
#include <memory>
#include <string>

namespace firebolt::rialto::wrappers
{
/**
 * @brief Wrapper around the Thunder org.rdk.Sqoeee plugin.
 */
class ISqoeePluginWrapper
{
public:
    /**
     * @brief Default virtual destructor
     */
    virtual ~ISqoeePluginWrapper() = default;

    /**
     * @brief Open the connection to the Sqoeee plugin.
     *
     * @retval Thunder error code, 0 on success
     */
    virtual std::uint32_t open() = 0;

    /**
     * @brief Check whether the connection to the Sqoeee plugin is operational.
     */
    virtual bool isOperational() const = 0;

    /**
     * @brief Notify the Sqoeee plugin that a media pipeline was created.
     *
     * @retval Thunder error code, 0 on success
     */
    virtual std::uint32_t notifyMediaPipelineCreate(const std::string &appId, const std::string &pipelineId,
                                                    const std::string &sourceId, const std::string &resolution,
                                                    bool lowLatency, bool dolbyVision, const std::string &audioFormat,
                                                    std::uint64_t timestampMs) = 0;

    /**
     * @brief Notify the Sqoeee plugin that a media pipeline was destroyed.
     *
     * @retval Thunder error code, 0 on success
     */
    virtual std::uint32_t notifyMediaPipelineDestroy(const std::string &appId, const std::string &pipelineId,
                                                     const std::string &sourceId, std::uint64_t timestampMs) = 0;

    /**
     * @brief Notify the Sqoeee plugin that the first frame was received.
     *
     * @retval Thunder error code, 0 on success
     */
    virtual std::uint32_t notifyFirstFrameReceived(const std::string &appId, const std::string &pipelineId,
                                                   const std::string &sourceId, std::uint64_t timestampMs) = 0;
};

class ISqoeePluginWrapperFactory
{
public:
    /**
     * @brief Default virtual destructor
     */
    virtual ~ISqoeePluginWrapperFactory() = default;

    /**
     * @brief Get the ISqoeePluginWrapperFactory instance.
     *
     * @retval the factory
     */
    static std::shared_ptr<ISqoeePluginWrapperFactory> getFactory();

    /**
     * @brief Create a new ISqoeePluginWrapper.
     *
     * @retval the wrapper
     */
    virtual std::shared_ptr<ISqoeePluginWrapper> getSqoeePluginWrapper() = 0;
};
} // namespace firebolt::rialto::wrappers

#endif // FIREBOLT_RIALTO_WRAPPERS_I_SQOEEE_PLUGIN_WRAPPER_H_
