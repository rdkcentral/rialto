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

#include "SqoeePluginWrapper.h"
#include "SqoeePluginWrapperFactory.h"

namespace firebolt::rialto::wrappers
{
std::shared_ptr<ISqoeePluginWrapper> SqoeePluginWrapperFactory::getSqoeePluginWrapper()
{
    return std::make_shared<SqoeePluginWrapper>();
}

SqoeePluginWrapper::~SqoeePluginWrapper()
{
#ifdef RIALTO_ENABLE_SQOEEE
    m_sqoeePlugin.Close(WPEFramework::RPC::CommunicationTimeOut);
#endif // RIALTO_ENABLE_SQOEEE
}

std::uint32_t SqoeePluginWrapper::open()
{
#ifdef RIALTO_ENABLE_SQOEEE
    return m_sqoeePlugin.Open(WPEFramework::RPC::CommunicationTimeOut, m_sqoeePlugin.Connector(), "org.rdk.Sqoeee");
#else
    return WPEFramework::Core::ERROR_UNAVAILABLE;
#endif // RIALTO_ENABLE_SQOEEE
}

bool SqoeePluginWrapper::isOperational() const
{
#ifdef RIALTO_ENABLE_SQOEEE
    return m_sqoeePlugin.IsOperational();
#else
    return false;
#endif // RIALTO_ENABLE_SQOEEE
}

std::uint32_t SqoeePluginWrapper::notifyMediaPipelineCreate(const std::string &appId, const std::string &pipelineId,
                                                            const std::string &sourceId, const std::string &resolution,
                                                            bool lowLatency, bool dolbyVision,
                                                            const std::string &audioFormat, std::uint64_t timestampMs)
{
#ifdef RIALTO_ENABLE_SQOEEE
    WPEFramework::Exchange::ISqoeee *sqoeee = m_sqoeePlugin.Interface();
    if (!sqoeee)
    {
        return WPEFramework::Core::ERROR_UNAVAILABLE;
    }
    // playbackSessionId is not available yet, so it is left unset
    return sqoeee->NotifyMediaPipelineCreate(appId, WPEFramework::Core::OptionalType<std::string>(), pipelineId,
                                             sourceId, resolution, lowLatency, dolbyVision, audioFormat, timestampMs);
#else
    return WPEFramework::Core::ERROR_UNAVAILABLE;
#endif // RIALTO_ENABLE_SQOEEE
}

std::uint32_t SqoeePluginWrapper::notifyMediaPipelineDestroy(const std::string &appId, const std::string &pipelineId,
                                                             const std::string &sourceId, std::uint64_t timestampMs)
{
#ifdef RIALTO_ENABLE_SQOEEE
    WPEFramework::Exchange::ISqoeee *sqoeee = m_sqoeePlugin.Interface();
    if (!sqoeee)
    {
        return WPEFramework::Core::ERROR_UNAVAILABLE;
    }
    return sqoeee->NotifyMediaPipelineDestroy(appId, WPEFramework::Core::OptionalType<std::string>(), pipelineId,
                                              sourceId, timestampMs);
#else
    return WPEFramework::Core::ERROR_UNAVAILABLE;
#endif // RIALTO_ENABLE_SQOEEE
}

std::uint32_t SqoeePluginWrapper::notifyFirstFrameReceived(const std::string &appId, const std::string &pipelineId,
                                                           const std::string &sourceId, std::uint64_t timestampMs)
{
#ifdef RIALTO_ENABLE_SQOEEE
    WPEFramework::Exchange::ISqoeee *sqoeee = m_sqoeePlugin.Interface();
    if (!sqoeee)
    {
        return WPEFramework::Core::ERROR_UNAVAILABLE;
    }
    return sqoeee->NotifyFirstFrameReceived(appId, WPEFramework::Core::OptionalType<std::string>(), pipelineId,
                                            sourceId, timestampMs);
#else
    return WPEFramework::Core::ERROR_UNAVAILABLE;
#endif // RIALTO_ENABLE_SQOEEE
}
} // namespace firebolt::rialto::wrappers
