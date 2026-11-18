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

#ifndef RIALTO_SERVERMANAGER_IPC_CLIENT_H_
#define RIALTO_SERVERMANAGER_IPC_CLIENT_H_

#include "IIpcChannel.h"
#include "ISessionServerAppManager.h"
#include "IpcLoop.h"
#include "LoggingLevels.h"
#include <AudioDecoderCapabilities.h>
#include <VideoDecoderCapabilities.h>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace rialto
{
class ServerManagerModule_Stub;
class StateChangedEvent;
class AckEvent;
} // namespace rialto

namespace rialto::servermanager::ipc
{
class Client
{
public:
    Client(std::unique_ptr<common::ISessionServerAppManager> &sessionServerAppManager, int serverId, int socket);
    ~Client();
    Client(const Client &) = delete;
    Client(Client &&) = delete;
    Client &operator=(const Client &) = delete;
    Client &operator=(Client &&) = delete;

    bool connect();
    bool performSetState(const firebolt::rialto::common::SessionServerState &state);
    bool performSetConfiguration(const firebolt::rialto::common::SessionServerState &initialState,
                                 const std::string &socketName, const std::string &clientDisplayName,
                                 const firebolt::rialto::common::MaxResourceCapabilitites &maxResource,
                                 const unsigned int socketPermissions, const std::string &socketOwner,
                                 const std::string &socketGroup, const std::string &appName,
                                 const std::optional<firebolt::rialto::common::AudioDecoderCapabilities> &audioCaps,
                                 const std::optional<firebolt::rialto::common::VideoDecoderCapabilities> &videoCaps,
                                 std::chrono::milliseconds decryptionWaitTime, unsigned int decryptionMaxRetries,
                                 std::chrono::milliseconds playbackInfoTimer = std::chrono::milliseconds{
                                     RIALTO_DEFAULT_PLAYBACK_INFO_TIMER_MS}) const;
    bool performSetConfiguration(const firebolt::rialto::common::SessionServerState &initialState, int socketFd,
                                 const std::string &clientDisplayName,
                                 const firebolt::rialto::common::MaxResourceCapabilitites &maxResource,
                                 const std::string &appName,
                                 const std::optional<firebolt::rialto::common::AudioDecoderCapabilities> &audioCaps,
                                 const std::optional<firebolt::rialto::common::VideoDecoderCapabilities> &videoCaps,
                                 std::chrono::milliseconds decryptionWaitTime, unsigned int decryptionMaxRetries,
                                 std::chrono::milliseconds playbackInfoTimer = std::chrono::milliseconds{
                                     RIALTO_DEFAULT_PLAYBACK_INFO_TIMER_MS}) const;
    bool performPing(int pingId) const;
    bool setLogLevels(const service::LoggingLevels &logLevels) const;
    void onDisconnected() const;

private:
    void onStateChangedEvent(const std::shared_ptr<rialto::StateChangedEvent> &event) const;
    void onAckEvent(const std::shared_ptr<rialto::AckEvent> &event) const;

private:
    int m_serverId;
    std::unique_ptr<common::ISessionServerAppManager> &m_sessionServerAppManager;
    int m_socket;
    bool m_isServerShuttingDown{false};
    bool m_isServerManagerShuttingDown{false};
    std::shared_ptr<::firebolt::rialto::ipc::IChannel> m_channel;
    std::shared_ptr<IpcLoop> m_ipcLoop;
    std::unique_ptr<::rialto::ServerManagerModule_Stub> m_serviceStub;
    std::vector<int> m_eventTags;
};
} // namespace rialto::servermanager::ipc

#endif // RIALTO_SERVERMANAGER_IPC_CLIENT_H_
