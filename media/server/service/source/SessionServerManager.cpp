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

#include "SessionServerManager.h"
#include "IApplicationManagementServer.h"
#include "IIpcFactory.h"
#include "ISessionManagementServer.h"
#include "RialtoServerLogging.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace
{
inline bool isNumber(const std::string &text)
{
    return std::find_if(text.begin(), text.end(), [](const auto &letter) { return !std::isdigit(letter); }) == text.end();
}
} // namespace

namespace firebolt::rialto::server::service
{
SessionServerManager::SessionServerManager(const ipc::IIpcFactory &ipcFactory, IPlaybackService &playbackService,
                                           ICdmService &cdmService, IControlService &controlService,
                                           std::unique_ptr<IHeartbeatProcedureFactory> &&heartbeatProcedureFactory)
    : m_playbackService{playbackService}, m_cdmService{cdmService}, m_controlService{controlService},
      m_heartbeatProcedureFactory{std::move(heartbeatProcedureFactory)},
      m_applicationManagementServer{ipcFactory.createApplicationManagementServer(*this)},
      m_sessionManagementServer{ipcFactory.createSessionManagementServer(playbackService, cdmService, controlService)},
      m_isServiceRunning{true}, m_currentState{common::SessionServerState::UNINITIALIZED}
{
    RIALTO_SERVER_LOG_INFO("Starting Rialto Server Service");
}

SessionServerManager::~SessionServerManager()
{
    RIALTO_SERVER_LOG_INFO("Stopping Rialto Server Service");

    // The following reset() will ensure that the thread ApplicationManagementServer::m_ipcServerThread
    // isn't currently calling any methods within this class (while it is being destructed)
    // Particularly, the mentioned thread is responsible for calling the method
    // SessionServerManager::teardownService() which then triggers a call to this destuctor
    // after it calls stopService()
    m_applicationManagementServer.reset();

    stopService();
}

bool SessionServerManager::initialize(int argc, char *argv[])
try
{
    if (argc != 2)
    {
        RIALTO_SERVER_LOG_ERROR("Wrong number of arguments. Rialto Server Service will close now.");
        return false;
    }
    std::string socketStr{argv[1]};
    if (!isNumber(socketStr))
    {
        RIALTO_SERVER_LOG_ERROR("Rialto App Management socket is not a number.");
        return false;
    }
    if (!m_applicationManagementServer->initialize(std::stoi(socketStr)))
    {
        RIALTO_SERVER_LOG_ERROR("Initialization of Application Management server failed.");
        return false;
    }
    m_applicationManagementServer->start();
    return m_applicationManagementServer->sendStateChangedEvent(common::SessionServerState::UNINITIALIZED);
}
catch (const std::exception &e)
{
    RIALTO_SERVER_LOG_ERROR("Exception caught during service initialization: %s", e.what());
    return false;
}

void SessionServerManager::startService()
{
    std::unique_lock<std::mutex> lock{m_serviceMutex};
    m_serviceCv.wait(lock, [this]() { return !m_isServiceRunning; });
}

void SessionServerManager::stopService()
{
    std::unique_lock<std::mutex> lock{m_serviceMutex};
    if (m_isServiceRunning)
    {
        m_isServiceRunning = false;
        m_serviceCv.notify_one();
    }
}

bool SessionServerManager::configureIpc(const std::string &socketName, unsigned int socketPermissions,
                                        const std::string &socketOwner, const std::string &socketGroup)
{
    if (!m_sessionManagementServer->initialize(socketName, socketPermissions, socketOwner, socketGroup))
    {
        RIALTO_SERVER_LOG_ERROR("configureIpc failed - SessionManagementServer failed to initialize");
        return false;
    }
    return true;
}

bool SessionServerManager::configureIpc(int32_t socketFd)
{
    if (!m_sessionManagementServer->initialize(socketFd))
    {
        RIALTO_SERVER_LOG_ERROR("configureIpc failed - SessionManagementServer failed to initialize");
        return false;
    }
    return true;
}

bool SessionServerManager::configureServices(const common::SessionServerState &state,
                                             const common::MaxResourceCapabilitites &maxResource,
                                             const std::string &clientDisplayName, const std::string &appName,
                                             std::chrono::milliseconds decryptionWaitTime,
                                             unsigned int decryptionMaxRetries,
                                             std::chrono::milliseconds playbackInfoTimer)
{
    firebolt::rialto::logging::setApplicationName(appName.c_str());
    m_sessionManagementServer->start();
    m_playbackService.setMaxPlaybacks(maxResource.maxPlaybacks);
    m_playbackService.setMaxWebAudioPlayers(maxResource.maxWebAudioPlayers);
    m_playbackService.setClientDisplayName(clientDisplayName);
    m_playbackService.setResourceManagerAppName(appName);
    m_cdmService.setDecryptionWaitTime(decryptionWaitTime);
    m_cdmService.setDecryptionMaxRetries(decryptionMaxRetries);
    m_playbackService.setPlaybackInfoTimer(playbackInfoTimer);
    return setState(state);
}

bool SessionServerManager::setState(const common::SessionServerState &state)
{
    switch (state)
    {
    case common::SessionServerState::ACTIVE:
    {
        return switchToActive();
    }
    case common::SessionServerState::INACTIVE:
    {
        return switchToInactive();
    }
    case common::SessionServerState::NOT_RUNNING:
    case common::SessionServerState::SUSPENDED:
    {
        return teardownService(state);
    }
    default:
    {
        RIALTO_SERVER_LOG_ERROR("SetState failed - unsupported state");
        m_applicationManagementServer->sendStateChangedEvent(common::SessionServerState::ERROR);
    }
    }
    return false;
}

void SessionServerManager::setLogLevels(RIALTO_DEBUG_LEVEL defaultLogLevels, RIALTO_DEBUG_LEVEL clientLogLevels,
                                        RIALTO_DEBUG_LEVEL sessionServerLogLevels, RIALTO_DEBUG_LEVEL ipcLogLevels,
                                        RIALTO_DEBUG_LEVEL serverManagerLogLevels, RIALTO_DEBUG_LEVEL commonLogLevels)
{
    firebolt::rialto::logging::setLogLevels(RIALTO_COMPONENT_DEFAULT, defaultLogLevels);
    firebolt::rialto::logging::setLogLevels(RIALTO_COMPONENT_CLIENT, clientLogLevels);
    firebolt::rialto::logging::setLogLevels(RIALTO_COMPONENT_SERVER, sessionServerLogLevels);
    firebolt::rialto::logging::setLogLevels(RIALTO_COMPONENT_IPC, ipcLogLevels);
    firebolt::rialto::logging::setLogLevels(RIALTO_COMPONENT_SERVER_MANAGER, serverManagerLogLevels);
    firebolt::rialto::logging::setLogLevels(RIALTO_COMPONENT_COMMON, commonLogLevels);
    m_sessionManagementServer->setLogLevels(defaultLogLevels, clientLogLevels, ipcLogLevels, commonLogLevels);
}

bool SessionServerManager::ping(std::int32_t id, const std::shared_ptr<IAckSender> &ackSender)
{
    auto heartbeatProcedure{m_heartbeatProcedureFactory->createHeartbeatProcedure(ackSender, id)};

    // Check all rialto server internal threads
    m_cdmService.ping(heartbeatProcedure);
    m_playbackService.ping(heartbeatProcedure);

    // Check all Rialto Clients
    return m_controlService.ping(heartbeatProcedure);
}

void SessionServerManager::setPreloadedCapabilities(const std::optional<common::AudioDecoderCapabilities> &audioCaps,
                                                    const std::optional<common::VideoDecoderCapabilities> &videoCaps)
{
    RIALTO_SERVER_LOG_DEBUG("setPreloadedCapabilities called with audio: %s, video: %s",
                            audioCaps.has_value() ? "yes" : "no", videoCaps.has_value() ? "yes" : "no");

    // Forward preloaded capabilities to MediaPipelineService
    // (Capabilities are stored in MediaCapabilities, not in this service layer)
    m_playbackService.getMediaPipelineService().setPreloadedCapabilities(audioCaps, videoCaps);
}

bool SessionServerManager::switchToActive()
{
    const auto currentState{m_currentState.load()};
    if (currentState == common::SessionServerState::ACTIVE)
    {
        RIALTO_SERVER_LOG_DEBUG("Session server already in Active state.");
        return true;
    }
    if (!m_playbackService.switchToActive())
    {
        RIALTO_SERVER_LOG_ERROR("Player service failed to switch to active state");
        return false;
    }
    if (!m_cdmService.switchToActive())
    {
        RIALTO_SERVER_LOG_ERROR("Cdm service failed to switch to active state");
        m_playbackService.switchToInactive();
        return false;
    }
    if (m_applicationManagementServer->sendStateChangedEvent(common::SessionServerState::ACTIVE))
    {
        m_controlService.setApplicationState(ApplicationState::RUNNING);
        m_sessionManagementServer->notifyApplicationStateChanged(ApplicationState::RUNNING);
        m_currentState.store(common::SessionServerState::ACTIVE);
        RIALTO_SERVER_LOG_MIL("RialtoServer state is ACTIVE now");
        return true;
    }
    m_playbackService.switchToInactive();
    m_cdmService.switchToInactive();
    return false;
}

bool SessionServerManager::switchToInactive()
{
    const auto currentState{m_currentState.load()};
    if (currentState == common::SessionServerState::INACTIVE)
    {
        RIALTO_SERVER_LOG_DEBUG("Session server already in Inactive state.");
        return true;
    }
    m_playbackService.switchToInactive();
    m_cdmService.switchToInactive();
    // Record INACTIVE memory snapshot immediately after resource teardown,
    // before the manager ACK — ensures we capture it even if the socket breaks.
    m_sessionManagementServer->notifyApplicationStateChanged(ApplicationState::INACTIVE);
    if (m_applicationManagementServer->sendStateChangedEvent(common::SessionServerState::INACTIVE))
    {
        m_controlService.setApplicationState(ApplicationState::INACTIVE);
        m_currentState.store(common::SessionServerState::INACTIVE);
        RIALTO_SERVER_LOG_MIL("RialtoServer state is INACTIVE now");
        return true;
    }
    if (currentState == common::SessionServerState::ACTIVE)
    {
        if (!m_playbackService.switchToActive())
        {
            RIALTO_SERVER_LOG_WARN("Player service failed to switch to active state");
        }
        if (!m_cdmService.switchToActive())
        {
            RIALTO_SERVER_LOG_WARN("Cdm service failed to switch to active state");
        }
    }
    return false;
}

bool SessionServerManager::teardownService(const common::SessionServerState &state)
{
    RIALTO_SERVER_LOG_MIL("RialtoServer tear down requested");
    if (m_currentState.load() == common::SessionServerState::NOT_RUNNING ||
        m_currentState.load() == common::SessionServerState::SUSPENDED)
    {
        RIALTO_SERVER_LOG_DEBUG("Session server already in NotRunning or Suspended state.");
        return true;
    }
    // Free resources before sending notification to ServerManager
    m_playbackService.switchToInactive();
    m_cdmService.switchToInactive();
    m_controlService.setApplicationState(ApplicationState::UNKNOWN);

    bool result{true};
    if (m_applicationManagementServer->sendStateChangedEvent(state))
    {
        m_currentState.store(state);
    }
    else
    {
        result = false;
    }

    // stopService() needs to be the last command of this method.
    // It triggers destruction of SessionServerManager and therefore
    // some member variables may not be valid after this command
    stopService(); // This HAS TO BE LAST (see above)
    return result;
}
} // namespace firebolt::rialto::server::service
