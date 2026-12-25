/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2023 Sky UK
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

#ifndef RIALTO_SERVERMANAGER_SERVICE_CONFIG_READER_H_
#define RIALTO_SERVERMANAGER_SERVICE_CONFIG_READER_H_
#include "IConfigReader.h"
#include "IJsonCppWrapper.h"
#include "SessionServerCommon.h"
#include <IFileReader.h>
#include <chrono>
#include <list>
#include <memory>
#include <optional>
#include <string>

namespace rialto::servermanager::service
{
class ConfigReader : public IConfigReader
{
public:
    ConfigReader(const std::shared_ptr<firebolt::rialto::wrappers::IJsonCppWrapper> &jsonWrapper,
                 const std::shared_ptr<IFileReader> &fileReader);
    bool read() override;

    std::list<std::string> getEnvironmentVariables() override;
    std::list<std::string> getExtraEnvVariables() override;
    std::optional<std::string> getSessionServerPath() override;
    std::optional<std::chrono::milliseconds> getSessionServerStartupTimeout() override;
    std::optional<std::chrono::seconds> getHealthcheckInterval() override;
    std::optional<firebolt::rialto::common::SocketPermissions> getSocketPermissions() override;
    std::optional<std::string> getSocketOwner() override;
    std::optional<std::string> getSocketGroup() override;
    std::optional<unsigned int> getNumOfPreloadedServers() override;
    std::optional<rialto::servermanager::service::LoggingLevels> getLoggingLevels() override;
    std::optional<unsigned int> getNumOfPingsBeforeRecovery() override;
    std::optional<std::chrono::milliseconds> getDecryptionWaitTime() override;
    std::optional<unsigned int> getDecryptionMaxRetries() override;

private:
    void parseEnvironmentVariables(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseExtraEnvVariables(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseSessionServerPath(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseSessionServerStartupTimeout(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseHealthcheckInterval(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseSocketPermissions(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseSocketOwner(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseSocketGroup(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseNumOfPreloadedServers(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseLogLevel(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseNumOfPingsBeforeRecovery(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseDecryptionWaitTime(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);
    void parseDecryptionMaxRetries(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root);

    std::list<std::string> getListOfStrings(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root,
                                            const std::string &valueName) const;
    std::optional<std::string> getString(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root,
                                         const std::string &valueName) const;
    std::optional<unsigned int> getUInt(const std::shared_ptr<firebolt::rialto::wrappers::IJsonValueWrapper> &root,
                                        const std::string &valueName) const;

    std::shared_ptr<firebolt::rialto::wrappers::IJsonCppWrapper> m_jsonWrapper;
    std::shared_ptr<IFileReader> m_fileReader;

    std::list<std::string> m_envVars;
    std::list<std::string> m_extraEnvVars;
    std::optional<std::string> m_sessionServerPath;
    std::optional<std::chrono::milliseconds> m_sessionServerStartupTimeout;
    std::optional<std::chrono::seconds> m_healthcheckInterval;
    std::optional<firebolt::rialto::common::SocketPermissions> m_socketPermissions;
    std::optional<std::string> m_socketOwner;
    std::optional<std::string> m_socketGroup;
    std::optional<unsigned int> m_numOfPreloadedServers;
    std::optional<rialto::servermanager::service::LoggingLevels> m_loggingLevels;
    std::optional<unsigned int> m_numOfPingsBeforeRecovery;
    std::optional<std::chrono::milliseconds> m_decryptionWaitTime;
    std::optional<unsigned int> m_decryptionMaxRetries;
};

} // namespace rialto::servermanager::service

#endif // RIALTO_SERVERMANAGER_SERVICE_CONFIG_READER_H_
