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

#include <string>
#include <utility>

#include "LoggingLevels.h"
#include "MatchersServerManager.h"
#include "SessionServerAppManager.h"
#include "SessionServerAppManagerTestsFixture.h"

using testing::_;
using testing::AtLeast;
using testing::ByMove;
using testing::Invoke;
using testing::Return;
using testing::ReturnRef;
using testing::StrictMock;

namespace rialto::servermanager::service
{
bool operator==(const LoggingLevels &lhs, const LoggingLevels &rhs)
{
    return lhs.defaultLoggingLevel == rhs.defaultLoggingLevel && lhs.clientLoggingLevel == rhs.clientLoggingLevel &&
           lhs.sessionServerLoggingLevel == rhs.sessionServerLoggingLevel &&
           lhs.ipcLoggingLevel == rhs.ipcLoggingLevel && lhs.serverManagerLoggingLevel == rhs.serverManagerLoggingLevel &&
           lhs.commonLoggingLevel == rhs.commonLoggingLevel;
}
} // namespace rialto::servermanager::service

namespace
{
const std::string kAppName{"YouTube"};
const std::string kEmptyAppName{""};
constexpr int kServerId{3};
constexpr int kSecondServerId{4};
constexpr unsigned kNumOfPreloadedServers{1};
const int kAppMgmtSocket{0};
const std::string kSessionServerSocketName{getenv("RIALTO_SOCKET_PATH")};
constexpr std::chrono::milliseconds kPlaybackInfoTimerMs{250};
constexpr int kMaxSessions{2};
constexpr int kMaxWebAudioPlayers{3};
constexpr rialto::servermanager::service::LoggingLevels
    kExampleLoggingLevels{rialto::servermanager::service::LoggingLevel::FATAL,
                          rialto::servermanager::service::LoggingLevel::ERROR,
                          rialto::servermanager::service::LoggingLevel::WARNING,
                          rialto::servermanager::service::LoggingLevel::MILESTONE,
                          rialto::servermanager::service::LoggingLevel::INFO};
const firebolt::rialto::common::AppConfig kAppConfig{kSessionServerSocketName, {}, kPlaybackInfoTimerMs};
constexpr int kPingId{125};
const std::string kClientDisplayName{"westeros-rialto"};
constexpr unsigned int kSocketPermissions{0777};
const std::string kSocketOwner;
const std::string kSocketGroup;
constexpr int kSessionServerSocketFd{342};
constexpr std::chrono::milliseconds kDecryptionWaitTime{150};
constexpr unsigned int kDecryptionMaxRetries{6};

template <typename SessionServerAppPtr> void expectPlaybackInfoTimerMs(SessionServerAppPtr &sessionServerApp)
{
    EXPECT_CALL(*sessionServerApp, getPlaybackInfoTimer())
        .Times(testing::AnyNumber())
        .WillRepeatedly(Return(kPlaybackInfoTimerMs));
}

} // namespace

MATCHER_P2(MaxResourceMatcher, maxPlaybacks, maxWebAudioPlayers, "")
{
    return ((maxPlaybacks == arg.maxPlaybacks) && (maxWebAudioPlayers == arg.maxWebAudioPlayers));
}

MATCHER_P(SmartPtrMatcher, expectedPtr, "")
{
    return expectedPtr == arg.get();
}

SessionServerAppManagerTests::SessionServerAppManagerTests()
    : m_controller{std::make_unique<StrictMock<rialto::servermanager::ipc::ControllerMock>>()},
      m_stateObserver{std::make_shared<StrictMock<rialto::servermanager::service::StateObserverMock>>()},
      m_sessionServerAppMock{std::make_shared<StrictMock<rialto::servermanager::common::SessionServerAppMock>>()},
      m_sessionServerAppFactory{
          std::make_unique<StrictMock<rialto::servermanager::common::SessionServerAppFactoryMock>>()},
      m_healthcheckServiceFactory{
          std::make_unique<StrictMock<rialto::servermanager::common::HealthcheckServiceFactoryMock>>()},
      m_healthcheckService{std::make_unique<StrictMock<rialto::servermanager::common::HealthcheckServiceMock>>()},
      m_controllerMock{dynamic_cast<StrictMock<rialto::servermanager::ipc::ControllerMock> &>(*m_controller)},
      m_sessionServerAppFactoryMock{dynamic_cast<StrictMock<rialto::servermanager::common::SessionServerAppFactoryMock> &>(
          *m_sessionServerAppFactory)},
      m_healthcheckServiceFactoryMock{
          dynamic_cast<StrictMock<rialto::servermanager::common::HealthcheckServiceFactoryMock> &>(
              *m_healthcheckServiceFactory)},
      m_healthcheckServiceMock{
          dynamic_cast<StrictMock<rialto::servermanager::common::HealthcheckServiceMock> &>(*m_healthcheckService)}
{
    expectPlaybackInfoTimerMs(m_sessionServerAppMock);
    auto eventThreadFactoryMock = std::make_shared<StrictMock<firebolt::rialto::common::EventThreadFactoryMock>>();
    auto eventThreadMock = std::make_unique<StrictMock<firebolt::rialto::common::EventThreadMock>>();
    EXPECT_CALL(*eventThreadMock, addImpl(_)).WillRepeatedly(Invoke([](std::function<void()> &&func) { func(); }));
    EXPECT_CALL(*eventThreadMock, flush());
    EXPECT_CALL(*eventThreadFactoryMock, createEventThread(_)).WillOnce(Return(ByMove(std::move(eventThreadMock))));
    EXPECT_CALL(m_healthcheckServiceFactoryMock, createHealthcheckService(_))
        .WillOnce(Return(ByMove(std::move(m_healthcheckService))));

    m_sut =
        std::make_unique<rialto::servermanager::common::SessionServerAppManager>(m_controller, m_stateObserver,
                                                                                 std::move(m_sessionServerAppFactory),
                                                                                 std::move(m_healthcheckServiceFactory),
                                                                                 eventThreadFactoryMock,
                                                                                 m_namedSocketFactoryMock, nullptr);
}

void SessionServerAppManagerTests::sessionServerLaunchWillFail(const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(m_namedSocketFactoryMock, createNamedSocket()).WillOnce(Return(ByMove(std::move(m_namedSocket))));
    EXPECT_CALL(m_sessionServerAppFactoryMock,
                create(kAppName, state, kAppConfig, _, SmartPtrMatcher(&m_namedSocketMock)))
        .WillOnce(Return(m_sessionServerAppMock));
    EXPECT_CALL(*m_sessionServerAppMock, launch()).WillOnce(Return(false));
}

void SessionServerAppManagerTests::preloadedSessionServerLaunchWillFail()
{
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(m_sessionServerAppMock));
    EXPECT_CALL(*m_sessionServerAppMock, launch()).WillOnce(Return(false));
}

void SessionServerAppManagerTests::sessionServerConnectWillFail(const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(m_namedSocketFactoryMock, createNamedSocket()).WillOnce(Return(ByMove(std::move(m_namedSocket))));
    EXPECT_CALL(m_sessionServerAppFactoryMock,
                create(kAppName, state, kAppConfig, _, SmartPtrMatcher(&m_namedSocketMock)))
        .WillOnce(Return(m_sessionServerAppMock));
    EXPECT_CALL(*m_sessionServerAppMock, launch()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillRepeatedly(ReturnRef(kAppName));
    EXPECT_CALL(*m_sessionServerAppMock, getAppManagementSocketName()).WillOnce(Return(kAppMgmtSocket));
    EXPECT_CALL(*m_sessionServerAppMock, getServerId()).WillRepeatedly(Return(kServerId));
    EXPECT_CALL(m_controllerMock, createClient(kServerId, kAppMgmtSocket)).WillOnce(Return(false));
    EXPECT_CALL(*m_sessionServerAppMock, kill());
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId));
}

void SessionServerAppManagerTests::preloadedSessionServerConnectWillFail()
{
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(m_sessionServerAppMock));
    EXPECT_CALL(*m_sessionServerAppMock, launch()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getServerId()).WillRepeatedly(Return(kServerId));
    EXPECT_CALL(*m_sessionServerAppMock, getAppManagementSocketName()).WillOnce(Return(kAppMgmtSocket));
    EXPECT_CALL(m_controllerMock, createClient(kServerId, kAppMgmtSocket)).WillOnce(Return(false));
    EXPECT_CALL(*m_sessionServerAppMock, kill());
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId));
}

void SessionServerAppManagerTests::sessionServerChangeStateWillFail(const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(*m_sessionServerAppMock, getServerId()).WillRepeatedly(Return(kServerId));
    EXPECT_CALL(*m_sessionServerAppMock, setExpectedState(state));
    if (firebolt::rialto::common::SessionServerState::NOT_RUNNING == state)
    {
        EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId));
    }
    EXPECT_CALL(m_controllerMock, performSetState(kServerId, state)).WillOnce(Return(false));
}

void SessionServerAppManagerTests::sessionServerWillLaunch(const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(m_namedSocketFactoryMock, createNamedSocket()).WillOnce(Return(ByMove(std::move(m_namedSocket))));
    EXPECT_CALL(m_sessionServerAppFactoryMock,
                create(kAppName, state, kAppConfig, _, SmartPtrMatcher(&m_namedSocketMock)))
        .WillOnce(Return(m_sessionServerAppMock));
    EXPECT_CALL(*m_sessionServerAppMock, launch()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillRepeatedly(ReturnRef(kAppName));
    EXPECT_CALL(*m_sessionServerAppMock, getAppManagementSocketName()).WillOnce(Return(kAppMgmtSocket));
    EXPECT_CALL(*m_sessionServerAppMock, getServerId()).WillRepeatedly(Return(kServerId));
    EXPECT_CALL(m_controllerMock, createClient(kServerId, kAppMgmtSocket)).WillOnce(Return(true));
}

void SessionServerAppManagerTests::preloadedSessionServerWillLaunch()
{
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(m_sessionServerAppMock));
    EXPECT_CALL(*m_sessionServerAppMock, launch()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getServerId()).WillRepeatedly(Return(kServerId));
    EXPECT_CALL(*m_sessionServerAppMock, getAppManagementSocketName()).WillOnce(Return(kAppMgmtSocket));
    EXPECT_CALL(m_controllerMock, createClient(kServerId, kAppMgmtSocket)).WillOnce(Return(true));
}

void SessionServerAppManagerTests::preloadedSessionServerWillFailToConfigure(
    const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(*m_sessionServerAppMock, configure(kAppName, state, kAppConfig, SmartPtrMatcher(&m_namedSocketMock)))
        .WillOnce(Return(false));
}

void SessionServerAppManagerTests::preloadedSessionServerWillBeConfigured(
    const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(*m_sessionServerAppMock, configure(kAppName, state, kAppConfig, SmartPtrMatcher(&m_namedSocketMock)))
        .WillOnce(Return(true));
}

void SessionServerAppManagerTests::preloadedSessionServerWillCloseWithError()
{
    m_secondSessionServerAppMock = std::make_shared<StrictMock<rialto::servermanager::common::SessionServerAppMock>>();
    expectPlaybackInfoTimerMs(m_secondSessionServerAppMock);
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillOnce(Return(true)).WillOnce(Return(false));
    EXPECT_CALL(*m_sessionServerAppMock, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillOnce(ReturnRef(kEmptyAppName)).RetiresOnSaturation();
    EXPECT_CALL(m_controllerMock, removeClient(kServerId));
    EXPECT_CALL(*m_sessionServerAppMock, kill());
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId));
    EXPECT_CALL(m_namedSocketFactoryMock, createNamedSocket()).WillOnce(Return(ByMove(std::move(m_namedSocket))));
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(m_secondSessionServerAppMock));
    EXPECT_CALL(*m_secondSessionServerAppMock, launch()).WillOnce(Return(false));
}

void SessionServerAppManagerTests::sessionServerWillChangeState(const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(*m_sessionServerAppMock, setExpectedState(state));
    EXPECT_CALL(m_controllerMock, performSetState(kServerId, state)).WillOnce(Return(true));
}

void SessionServerAppManagerTests::sessionServerWillSetExpectedState(const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(*m_sessionServerAppMock, setExpectedState(state));
}

void SessionServerAppManagerTests::sessionServerWillChangeStateToUninitialized()
{
    EXPECT_CALL(*m_sessionServerAppMock, isNamedSocketInitialized()).WillOnce(Return(false));
    EXPECT_CALL(*m_sessionServerAppMock, cancelStartupTimer());
    EXPECT_CALL(*m_sessionServerAppMock, getInitialState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillOnce(ReturnRef(kAppName)).RetiresOnSaturation();
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketPermissions()).WillOnce(Return(kSocketPermissions));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketOwner()).WillOnce(Return(kSocketOwner));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketGroup()).WillOnce(Return(kSocketGroup));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxPlaybackSessions()).WillOnce(Return(kMaxSessions));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxWebAudioPlayers()).WillOnce(Return(kMaxWebAudioPlayers));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionWaitTime()).WillOnce(Return(kDecryptionWaitTime));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionMaxRetries()).WillOnce(Return(kDecryptionMaxRetries));
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillOnce(Return(false));
    EXPECT_CALL(m_controllerMock,
                performSetConfiguration(kServerId, firebolt::rialto::common::SessionServerState::INACTIVE,
                                        kSessionServerSocketName, kClientDisplayName,
                                        MaxResourceMatcher(kMaxSessions, kMaxWebAudioPlayers), kSocketPermissions,
                                        kSocketOwner, kSocketGroup, kAppName, testing::Eq(std::nullopt),
                                        testing::Eq(std::nullopt), kDecryptionWaitTime, kDecryptionMaxRetries,
                                        kPlaybackInfoTimerMs))
        .WillOnce(Return(true));
    EXPECT_CALL(*m_stateObserver, stateChanged(kAppName, firebolt::rialto::common::SessionServerState::UNINITIALIZED));
}

void SessionServerAppManagerTests::preloadedSessionServerWillChangeStateToUninitialized()
{
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillRepeatedly(ReturnRef(kEmptyAppName));
    EXPECT_CALL(*m_sessionServerAppMock, cancelStartupTimer());
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillOnce(Return(true));
}

void SessionServerAppManagerTests::sessionServerWillChangeStateToInactive()
{
    EXPECT_CALL(*m_stateObserver, stateChanged(kAppName, firebolt::rialto::common::SessionServerState::INACTIVE));
}

void SessionServerAppManagerTests::preloadedSessionServerWillSetConfiguration()
{
    EXPECT_CALL(*m_sessionServerAppMock, isNamedSocketInitialized()).WillOnce(Return(false));
    m_secondSessionServerAppMock = std::make_shared<StrictMock<rialto::servermanager::common::SessionServerAppMock>>();
    expectPlaybackInfoTimerMs(m_secondSessionServerAppMock);
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillRepeatedly(ReturnRef(kEmptyAppName));
    EXPECT_CALL(*m_sessionServerAppMock, getInitialState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketPermissions()).WillOnce(Return(kSocketPermissions));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketOwner()).WillOnce(Return(kSocketOwner));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketGroup()).WillOnce(Return(kSocketGroup));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxPlaybackSessions()).WillOnce(Return(kMaxSessions));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxWebAudioPlayers()).WillOnce(Return(kMaxWebAudioPlayers));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionWaitTime()).WillOnce(Return(kDecryptionWaitTime));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionMaxRetries()).WillOnce(Return(kDecryptionMaxRetries));
    EXPECT_CALL(m_controllerMock,
                performSetConfiguration(kServerId, firebolt::rialto::common::SessionServerState::INACTIVE,
                                        kSessionServerSocketName, kClientDisplayName,
                                        MaxResourceMatcher(kMaxSessions, kMaxWebAudioPlayers), kSocketPermissions,
                                        kSocketOwner, kSocketGroup, kEmptyAppName, testing::Eq(std::nullopt),
                                        testing::Eq(std::nullopt), kDecryptionWaitTime, kDecryptionMaxRetries,
                                        kPlaybackInfoTimerMs))
        .WillOnce(Return(true));
    EXPECT_CALL(m_namedSocketFactoryMock, createNamedSocket()).WillOnce(Return(ByMove(std::move(m_namedSocket))));
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(m_secondSessionServerAppMock));
    EXPECT_CALL(*m_secondSessionServerAppMock, launch()).WillOnce(Return(false));
}

void SessionServerAppManagerTests::preloadedSessionServerWillSetConfigurationWithFd()
{
    EXPECT_CALL(*m_sessionServerAppMock, isNamedSocketInitialized()).WillOnce(Return(true));
    EXPECT_CALL(m_namedSocketFactoryMock, createNamedSocket()).WillOnce(Return(ByMove(std::move(m_namedSocket))));
    m_secondSessionServerAppMock = std::make_shared<StrictMock<rialto::servermanager::common::SessionServerAppMock>>();
    expectPlaybackInfoTimerMs(m_secondSessionServerAppMock);
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillRepeatedly(ReturnRef(kEmptyAppName));
    EXPECT_CALL(*m_sessionServerAppMock, getInitialState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketFd()).WillOnce(Return(kSessionServerSocketFd));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxPlaybackSessions()).WillOnce(Return(kMaxSessions));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxWebAudioPlayers()).WillOnce(Return(kMaxWebAudioPlayers));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionWaitTime()).WillOnce(Return(kDecryptionWaitTime));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionMaxRetries()).WillOnce(Return(kDecryptionMaxRetries));
    EXPECT_CALL(m_controllerMock,
                performSetConfiguration(kServerId, firebolt::rialto::common::SessionServerState::INACTIVE,
                                        kSessionServerSocketFd, kClientDisplayName,
                                        MaxResourceMatcher(kMaxSessions, kMaxWebAudioPlayers), kEmptyAppName,
                                        testing::Eq(std::nullopt), testing::Eq(std::nullopt), kDecryptionWaitTime,
                                        kDecryptionMaxRetries, kPlaybackInfoTimerMs))
        .WillOnce(Return(true));
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(m_secondSessionServerAppMock));
    EXPECT_CALL(*m_secondSessionServerAppMock, launch()).WillOnce(Return(true));
    EXPECT_CALL(*m_secondSessionServerAppMock, getAppManagementSocketName()).WillOnce(Return(kAppMgmtSocket));
    EXPECT_CALL(*m_secondSessionServerAppMock, getServerId()).WillRepeatedly(Return(kSecondServerId));
    EXPECT_CALL(*m_secondSessionServerAppMock, getAppName())
        .Times(AtLeast(0))
        .WillRepeatedly(
            Invoke([&]() -> const std::string & { return preloadedServerConfigured ? kAppName : kEmptyAppName; }));
    EXPECT_CALL(*m_secondSessionServerAppMock, kill());
    EXPECT_CALL(m_controllerMock, createClient(kSecondServerId, kAppMgmtSocket)).WillOnce(Return(true));
}

void SessionServerAppManagerTests::sessionServerWillFailToSetConfigurationWithFd()
{
    EXPECT_CALL(*m_sessionServerAppMock, isNamedSocketInitialized()).WillOnce(Return(true));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketFd()).WillOnce(Return(kSessionServerSocketFd));
    EXPECT_CALL(*m_sessionServerAppMock, cancelStartupTimer());
    EXPECT_CALL(*m_sessionServerAppMock, getInitialState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillOnce(ReturnRef(kAppName)).RetiresOnSaturation();
    EXPECT_CALL(*m_sessionServerAppMock, getMaxPlaybackSessions()).WillOnce(Return(kMaxSessions));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxWebAudioPlayers()).WillOnce(Return(kMaxWebAudioPlayers));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionWaitTime()).WillOnce(Return(kDecryptionWaitTime));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionMaxRetries()).WillOnce(Return(kDecryptionMaxRetries));
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillRepeatedly(Return(false));
    EXPECT_CALL(m_controllerMock,
                performSetConfiguration(kServerId, firebolt::rialto::common::SessionServerState::INACTIVE,
                                        kSessionServerSocketFd, kClientDisplayName,
                                        MaxResourceMatcher(kMaxSessions, kMaxWebAudioPlayers), kAppName,
                                        testing::Eq(std::nullopt), testing::Eq(std::nullopt), kDecryptionWaitTime,
                                        kDecryptionMaxRetries, kPlaybackInfoTimerMs))
        .WillOnce(Return(false));
    EXPECT_CALL(*m_stateObserver, stateChanged(kAppName, firebolt::rialto::common::SessionServerState::UNINITIALIZED));
}

void SessionServerAppManagerTests::sessionServerWillFailToSetConfiguration()
{
    EXPECT_CALL(*m_sessionServerAppMock, isNamedSocketInitialized()).WillOnce(Return(false));
    EXPECT_CALL(*m_sessionServerAppMock, cancelStartupTimer());
    EXPECT_CALL(*m_sessionServerAppMock, getInitialState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillOnce(ReturnRef(kAppName)).RetiresOnSaturation();
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketPermissions()).WillOnce(Return(kSocketPermissions));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketOwner()).WillOnce(Return(kSocketOwner));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketGroup()).WillOnce(Return(kSocketGroup));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxPlaybackSessions()).WillOnce(Return(kMaxSessions));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxWebAudioPlayers()).WillOnce(Return(kMaxWebAudioPlayers));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionWaitTime()).WillOnce(Return(kDecryptionWaitTime));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionMaxRetries()).WillOnce(Return(kDecryptionMaxRetries));
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillRepeatedly(Return(false));
    EXPECT_CALL(m_controllerMock,
                performSetConfiguration(kServerId, firebolt::rialto::common::SessionServerState::INACTIVE,
                                        kSessionServerSocketName, kClientDisplayName,
                                        MaxResourceMatcher(kMaxSessions, kMaxWebAudioPlayers), kSocketPermissions,
                                        kSocketOwner, kSocketGroup, kAppName, testing::Eq(std::nullopt),
                                        testing::Eq(std::nullopt), kDecryptionWaitTime, kDecryptionMaxRetries,
                                        kPlaybackInfoTimerMs))
        .WillOnce(Return(false));
    EXPECT_CALL(*m_stateObserver, stateChanged(kAppName, firebolt::rialto::common::SessionServerState::UNINITIALIZED));
}

void SessionServerAppManagerTests::preloadedSessionServerWillFailToSetConfiguration()
{
    EXPECT_CALL(*m_sessionServerAppMock, isNamedSocketInitialized()).WillOnce(Return(false));
    EXPECT_CALL(*m_sessionServerAppMock, getInitialState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillOnce(ReturnRef(kAppName)).RetiresOnSaturation();
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketPermissions()).WillOnce(Return(kSocketPermissions));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketOwner()).WillOnce(Return(kSocketOwner));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketGroup()).WillOnce(Return(kSocketGroup));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxPlaybackSessions()).WillOnce(Return(kMaxSessions));
    EXPECT_CALL(*m_sessionServerAppMock, getMaxWebAudioPlayers()).WillOnce(Return(kMaxWebAudioPlayers));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionWaitTime()).WillOnce(Return(kDecryptionWaitTime));
    EXPECT_CALL(*m_sessionServerAppMock, getDecryptionMaxRetries()).WillOnce(Return(kDecryptionMaxRetries));
    EXPECT_CALL(m_controllerMock,
                performSetConfiguration(kServerId, firebolt::rialto::common::SessionServerState::INACTIVE,
                                        kSessionServerSocketName, kClientDisplayName,
                                        MaxResourceMatcher(kMaxSessions, kMaxWebAudioPlayers), kSocketPermissions,
                                        kSocketOwner, kSocketGroup, kAppName, testing::Eq(std::nullopt),
                                        testing::Eq(std::nullopt), kDecryptionWaitTime, kDecryptionMaxRetries,
                                        kPlaybackInfoTimerMs))
        .WillOnce(Return(false));
}

void SessionServerAppManagerTests::sessionServerWillSuspend()
{
    m_namedSocket = std::make_unique<StrictMock<firebolt::rialto::ipc::NamedSocketMock>>();

    EXPECT_CALL(*m_sessionServerAppMock, getAppName()).WillRepeatedly(ReturnRef(kAppName));
    sessionServerWillChangeState(firebolt::rialto::common::SessionServerState::SUSPENDED);
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId)).RetiresOnSaturation();
}

void SessionServerAppManagerTests::sessionServerWillSetLogLevels()
{
    EXPECT_CALL(m_controllerMock, setLogLevels(kExampleLoggingLevels)).WillOnce(Return(true));
}

void SessionServerAppManagerTests::sessionServerWillFailToSetLogLevels()
{
    EXPECT_CALL(m_controllerMock, setLogLevels(kExampleLoggingLevels)).WillOnce(Return(false));
}

void SessionServerAppManagerTests::clientWillBeRemoved()
{
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId)).RetiresOnSaturation();
    EXPECT_CALL(m_controllerMock, removeClient(kServerId));
}

void SessionServerAppManagerTests::sessionServerWillReturnExpectedState(
    const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(*m_sessionServerAppMock, getExpectedState()).WillOnce(Return(state));
}

void SessionServerAppManagerTests::sessionServerWillIndicateStateChange(
    const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_CALL(*m_stateObserver, stateChanged(kAppName, state));
}

void SessionServerAppManagerTests::sessionServerWillKillRunningApplication()
{
    EXPECT_CALL(*m_sessionServerAppMock, kill());
}

void SessionServerAppManagerTests::sessionServerWontBePreloaded()
{
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillOnce(Return(false));
}

void SessionServerAppManagerTests::healthcheckServiceWillHandleAck(bool success)
{
    EXPECT_CALL(m_healthcheckServiceMock, onAckReceived(kServerId, kPingId, success));
}

void SessionServerAppManagerTests::pingWillBeSentToRunningApps()
{
    EXPECT_CALL(*m_sessionServerAppMock, getExpectedState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(m_controllerMock, performPing(kServerId, kPingId)).WillOnce(Return(true));
    EXPECT_CALL(m_healthcheckServiceMock, onPingSent(kServerId, kPingId));
}

void SessionServerAppManagerTests::pingSendToRunningAppsWillFail()
{
    EXPECT_CALL(*m_sessionServerAppMock, getExpectedState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::INACTIVE));
    EXPECT_CALL(m_controllerMock, performPing(kServerId, kPingId)).WillOnce(Return(false));
    EXPECT_CALL(m_healthcheckServiceMock, onPingFailed(kServerId, kPingId));
}

void SessionServerAppManagerTests::pingSendToSuspendedAppsWillBeSkipped()
{
    EXPECT_CALL(*m_sessionServerAppMock, getExpectedState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::SUSPENDED));
}

void SessionServerAppManagerTests::newSessionServerWillBeLaunched()
{
    m_secondSessionServerAppMock = std::make_shared<StrictMock<rialto::servermanager::common::SessionServerAppMock>>();
    expectPlaybackInfoTimerMs(m_secondSessionServerAppMock);
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillOnce(Return(true));
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(m_secondSessionServerAppMock));
    EXPECT_CALL(*m_secondSessionServerAppMock, launch()).WillOnce(Return(false));
}

void SessionServerAppManagerTests::sessionServerWillReturnAppSocketName(const std::string &socketName)
{
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillOnce(Return(socketName));
}

void SessionServerAppManagerTests::sessionServerWillBeRestarted(const firebolt::rialto::common::SessionServerState &state)
{
    m_namedSocket = std::make_unique<StrictMock<firebolt::rialto::ipc::NamedSocketMock>>();
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId)).RetiresOnSaturation();
    EXPECT_CALL(*m_sessionServerAppMock, getExpectedState()).WillOnce(Return(state));
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillOnce(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, releaseNamedSocketRef()).WillOnce(ReturnRef(m_namedSocket));
    sessionServerWillKillRunningApplication();
    sessionServerWillIndicateStateChange(firebolt::rialto::common::SessionServerState::NOT_RUNNING);
    clientWillBeRemoved();
    auto restartedSessionServer{std::make_unique<StrictMock<rialto::servermanager::common::SessionServerAppMock>>()};
    expectPlaybackInfoTimerMs(restartedSessionServer);
    EXPECT_CALL(*restartedSessionServer, launch()).WillOnce(Return(true));
    EXPECT_CALL(*restartedSessionServer, getAppName()).WillRepeatedly(ReturnRef(kAppName));
    EXPECT_CALL(*restartedSessionServer, getAppManagementSocketName()).WillOnce(Return(kAppMgmtSocket));
    EXPECT_CALL(*restartedSessionServer, getServerId()).WillRepeatedly(Return(kServerId));
    EXPECT_CALL(*restartedSessionServer, kill());
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(kAppName, state, kAppConfig, _, _))
        .WillOnce(Return(ByMove(std::move(restartedSessionServer))));
    EXPECT_CALL(m_controllerMock, createClient(kServerId, kAppMgmtSocket)).WillOnce(Return(true));
}

void SessionServerAppManagerTests::sessionServerWillRestartWillBeSkipped()
{
    EXPECT_CALL(*m_sessionServerAppMock, getExpectedState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::UNINITIALIZED));
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId)).RetiresOnSaturation();
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillOnce(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, releaseNamedSocketRef()).WillOnce(ReturnRef(m_namedSocket));
}

void SessionServerAppManagerTests::sessionServerWillRestartWillBeSkippedDueToSuspend()
{
    EXPECT_CALL(*m_sessionServerAppMock, getExpectedState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::SUSPENDED));
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId)).RetiresOnSaturation();
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillOnce(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, releaseNamedSocketRef()).WillOnce(ReturnRef(m_namedSocket));
}

void SessionServerAppManagerTests::sessionServerWillHandleServerStartupTimeout()
{
    sessionServerWillIndicateStateChange(firebolt::rialto::common::SessionServerState::ERROR);
    EXPECT_CALL(*m_sessionServerAppMock, isPreloaded()).WillRepeatedly(Return(false));
    EXPECT_CALL(m_healthcheckServiceMock, onServerRemoved(kServerId)).RetiresOnSaturation();
    sessionServerWillKillRunningApplication();
    sessionServerWillIndicateStateChange(firebolt::rialto::common::SessionServerState::NOT_RUNNING);
    clientWillBeRemoved();
}

void SessionServerAppManagerTests::sessionServerWillCleanupAfterReachingSuspendedState()
{
    EXPECT_CALL(*m_stateObserver, stateChanged(kAppName, firebolt::rialto::common::SessionServerState::SUSPENDED));
    EXPECT_CALL(m_controllerMock, removeClient(kServerId));
    EXPECT_CALL(*m_sessionServerAppMock, cleanup());
}

void SessionServerAppManagerTests::sessionServerWillResurrectSuspendedServer()
{
    m_namedSocket = std::make_unique<StrictMock<firebolt::rialto::ipc::NamedSocketMock>>();
    auto ressurectedSessionServer{std::make_unique<StrictMock<rialto::servermanager::common::SessionServerAppMock>>()};
    expectPlaybackInfoTimerMs(ressurectedSessionServer);
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, releaseNamedSocketRef()).WillOnce(ReturnRef(m_namedSocket));
    EXPECT_CALL(*ressurectedSessionServer, launch()).WillOnce(Return(true));
    EXPECT_CALL(*ressurectedSessionServer, getAppName()).WillRepeatedly(ReturnRef(kAppName));
    EXPECT_CALL(*ressurectedSessionServer, getAppManagementSocketName()).WillOnce(Return(kAppMgmtSocket));
    EXPECT_CALL(*ressurectedSessionServer, getServerId()).WillRepeatedly(Return(kServerId));
    EXPECT_CALL(*ressurectedSessionServer, kill());
    EXPECT_CALL(m_sessionServerAppFactoryMock,
                create(kAppName, firebolt::rialto::common::SessionServerState::ACTIVE, kAppConfig, _, _))
        .WillOnce(Return(ByMove(std::move(ressurectedSessionServer))));
    EXPECT_CALL(m_controllerMock, createClient(kServerId, kAppMgmtSocket)).WillOnce(Return(true));
}

void SessionServerAppManagerTests::sessionServerWillFailToResurrectSuspendedServer()
{
    m_namedSocket = std::make_unique<StrictMock<firebolt::rialto::ipc::NamedSocketMock>>();
    auto ressurectedSessionServer{std::make_unique<StrictMock<rialto::servermanager::common::SessionServerAppMock>>()};
    expectPlaybackInfoTimerMs(ressurectedSessionServer);
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, releaseNamedSocketRef()).WillOnce(ReturnRef(m_namedSocket));
    EXPECT_CALL(*ressurectedSessionServer, launch()).WillOnce(Return(false));
    EXPECT_CALL(m_sessionServerAppFactoryMock,
                create(kAppName, firebolt::rialto::common::SessionServerState::ACTIVE, kAppConfig, _, _))
        .WillOnce(Return(ByMove(std::move(ressurectedSessionServer))));
}

void SessionServerAppManagerTests::sessionServerWillResurrectSuspendedServerFromPreloadedList()
{
    m_namedSocket = std::make_unique<StrictMock<firebolt::rialto::ipc::NamedSocketMock>>();
    EXPECT_CALL(*m_sessionServerAppMock, getSessionManagementSocketName()).WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_sessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_sessionServerAppMock, releaseNamedSocketRef()).WillOnce(ReturnRef(m_namedSocket));
    EXPECT_CALL(*m_secondSessionServerAppMock, isPreloaded()).WillOnce(Return(true));
    EXPECT_CALL(*m_secondSessionServerAppMock, isConnected()).WillOnce(Return(true));
    EXPECT_CALL(*m_secondSessionServerAppMock,
                configure(kAppName, firebolt::rialto::common::SessionServerState::ACTIVE, kAppConfig, _))
        .WillOnce(Invoke(
            [this](const auto &, const auto &, const auto &, auto &&)
            {
                preloadedServerConfigured = true;
                return true;
            }));
    EXPECT_CALL(*m_secondSessionServerAppMock, isNamedSocketInitialized()).WillOnce(Return(false));
    EXPECT_CALL(*m_secondSessionServerAppMock, getInitialState())
        .WillOnce(Return(firebolt::rialto::common::SessionServerState::ACTIVE));
    EXPECT_CALL(*m_secondSessionServerAppMock, getSessionManagementSocketName())
        .WillRepeatedly(Return(kSessionServerSocketName));
    EXPECT_CALL(*m_secondSessionServerAppMock, getClientDisplayName()).WillOnce(Return(kClientDisplayName));
    EXPECT_CALL(*m_secondSessionServerAppMock, getSessionManagementSocketPermissions()).WillOnce(Return(kSocketPermissions));
    EXPECT_CALL(*m_secondSessionServerAppMock, getSessionManagementSocketOwner()).WillOnce(Return(kSocketOwner));
    EXPECT_CALL(*m_secondSessionServerAppMock, getSessionManagementSocketGroup()).WillOnce(Return(kSocketGroup));
    EXPECT_CALL(*m_secondSessionServerAppMock, getMaxPlaybackSessions()).WillOnce(Return(kMaxSessions));
    EXPECT_CALL(*m_secondSessionServerAppMock, getMaxWebAudioPlayers()).WillOnce(Return(kMaxWebAudioPlayers));
    EXPECT_CALL(*m_secondSessionServerAppMock, getDecryptionWaitTime()).WillOnce(Return(kDecryptionWaitTime));
    EXPECT_CALL(*m_secondSessionServerAppMock, getDecryptionMaxRetries()).WillOnce(Return(kDecryptionMaxRetries));
    EXPECT_CALL(m_controllerMock,
                performSetConfiguration(kSecondServerId, firebolt::rialto::common::SessionServerState::ACTIVE,
                                        kSessionServerSocketName, kClientDisplayName,
                                        MaxResourceMatcher(kMaxSessions, kMaxWebAudioPlayers), kSocketPermissions,
                                        kSocketOwner, kSocketGroup, kAppName, testing::Eq(std::nullopt),
                                        testing::Eq(std::nullopt), kDecryptionWaitTime, kDecryptionMaxRetries,
                                        kPlaybackInfoTimerMs))
        .WillOnce(Return(true));
    auto newPreloadedServer{std::make_shared<StrictMock<rialto::servermanager::common::SessionServerAppMock>>()};
    expectPlaybackInfoTimerMs(newPreloadedServer);
    EXPECT_CALL(*newPreloadedServer, launch()).WillOnce(Return(false));
    EXPECT_CALL(m_sessionServerAppFactoryMock, create(_)).WillOnce(Return(newPreloadedServer));
}

void SessionServerAppManagerTests::triggerPreloadSessionServers()
{
    EXPECT_TRUE(m_sut);
    return m_sut->preloadSessionServers(kNumOfPreloadedServers);
}

bool SessionServerAppManagerTests::triggerInitiateApplication(const firebolt::rialto::common::SessionServerState &state)
{
    EXPECT_TRUE(m_sut);
    return m_sut->initiateApplication(kAppName, state, kAppConfig);
}

bool SessionServerAppManagerTests::triggerSetSessionServerState(const firebolt::rialto::common::SessionServerState &newState)
{
    EXPECT_TRUE(m_sut);
    return m_sut->setSessionServerState(kAppName, newState);
}

void SessionServerAppManagerTests::triggerOnSessionServerStateChanged(
    const firebolt::rialto::common::SessionServerState &newState)
{
    EXPECT_TRUE(m_sut);
    return m_sut->onSessionServerStateChanged(kServerId, newState);
}

void SessionServerAppManagerTests::triggerOnAck(bool success)
{
    EXPECT_TRUE(m_sut);
    return m_sut->onAck(kServerId, kPingId, success);
}

std::string SessionServerAppManagerTests::triggerGetAppConnectionInfo()
{
    EXPECT_TRUE(m_sut);
    return m_sut->getAppConnectionInfo(kAppName);
}

bool SessionServerAppManagerTests::triggerSetLogLevel()
{
    EXPECT_TRUE(m_sut);
    return m_sut->setLogLevels(kExampleLoggingLevels);
}

void SessionServerAppManagerTests::triggerSendPingEvents()
{
    EXPECT_TRUE(m_sut);
    m_sut->sendPingEvents(kPingId);
}

void SessionServerAppManagerTests::triggerRestartServer()
{
    m_sut->restartServer(kServerId);
}

void SessionServerAppManagerTests::triggerOnServerStartupTimeout()
{
    m_sut->onServerStartupTimeout(kServerId);
}

void SessionServerAppManagerTests::triggerSetShuttingDown()
{
    m_sut->setShuttingDown();
}
