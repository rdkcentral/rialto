/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2022 Sky UK
 * Copyright 2026 Liberty Global Service B.V.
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

#include <functional>
#include <memory>
#include <stdexcept>
#include <utility>

#include "MediaKeysServerInternal.h"
#include "RialtoServerLogging.h"

namespace firebolt::rialto
{
const char *mediaKeyErrorStatusToString(const MediaKeyErrorStatus &status)
{
    switch (status)
    {
    case firebolt::rialto::MediaKeyErrorStatus::OK:
        return "OK";
    case firebolt::rialto::MediaKeyErrorStatus::BAD_SESSION_ID:
        return "BAD_SESSION_ID";
    case firebolt::rialto::MediaKeyErrorStatus::INTERFACE_NOT_IMPLEMENTED:
        return "INTERFACE_NOT_IMPLEMENTED";
    case firebolt::rialto::MediaKeyErrorStatus::BUFFER_TOO_SMALL:
        return "BUFFER_TOO_SMALL";
    case firebolt::rialto::MediaKeyErrorStatus::NOT_SUPPORTED:
        return "NOT_SUPPORTED";
    case firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED:
        return "OUTPUT_RESTRICTED";
    default:
        return "FAIL";
    }
}

std::shared_ptr<IMediaKeysFactory> IMediaKeysFactory::createFactory()
{
    return server::IMediaKeysServerInternalFactory::createFactory();
}
} // namespace firebolt::rialto

namespace firebolt::rialto::server
{
int32_t generateSessionId()
{
    static int32_t keySessionId{0};
    return keySessionId++;
}

std::shared_ptr<IMediaKeysServerInternalFactory> IMediaKeysServerInternalFactory::createFactory()
{
    std::shared_ptr<IMediaKeysServerInternalFactory> factory;

    try
    {
        factory = std::make_shared<MediaKeysServerInternalFactory>();
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the media keys factory, reason: %s", e.what());
    }

    return factory;
}

std::unique_ptr<IMediaKeys> MediaKeysServerInternalFactory::createMediaKeys(const std::string &keySystem) const
{
    RIALTO_SERVER_LOG_ERROR("This function can't be used by rialto server. Please use createMediaKeysServerInternal");
    return nullptr;
}

std::unique_ptr<IMediaKeysServerInternal>
MediaKeysServerInternalFactory::createMediaKeysServerInternal(const std::string &keySystem,
                                                              const std::shared_ptr<IMainThread> &mainThread) const
{
    std::unique_ptr<IMediaKeysServerInternal> mediaKeys;
    try
    {
        mediaKeys = std::make_unique<server::MediaKeysServerInternal>(keySystem, mainThread,
                                                                      wrappers::IOcdmSystemFactory::createFactory(),
                                                                      server::IMediaKeySessionFactory::createFactory());
    }
    catch (const std::exception &e)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create the media keys, reason: %s", e.what());
    }

    return mediaKeys;
}
}; // namespace firebolt::rialto::server

namespace firebolt::rialto::server
{
namespace
{
/**
 * @brief Calls the generateRequest completion callback exactly once.
 *
 * The main thread copies queued tasks and may drop a task without running it (e.g. when the client is not
 * registered). If that happens, the callback is called with FAIL when the last copy is released, so the IPC
 * reply is always sent.
 */
class GenerateRequestDoneGuard
{
public:
    explicit GenerateRequestDoneGuard(std::function<void(MediaKeyErrorStatus)> &&onDone) : m_onDone{std::move(onDone)}
    {
    }
    ~GenerateRequestDoneGuard()
    {
        if (m_onDone)
        {
            RIALTO_SERVER_LOG_ERROR("generateRequest task dropped without being executed");
            m_onDone(MediaKeyErrorStatus::FAIL);
        }
    }
    GenerateRequestDoneGuard(const GenerateRequestDoneGuard &) = delete;
    GenerateRequestDoneGuard(GenerateRequestDoneGuard &&) = delete;
    GenerateRequestDoneGuard &operator=(const GenerateRequestDoneGuard &) = delete;
    GenerateRequestDoneGuard &operator=(GenerateRequestDoneGuard &&) = delete;

    void complete(MediaKeyErrorStatus status)
    {
        std::function<void(MediaKeyErrorStatus)> onDone{std::move(m_onDone)};
        m_onDone = nullptr;
        if (onDone)
        {
            onDone(status);
        }
    }

private:
    std::function<void(MediaKeyErrorStatus)> m_onDone;
};
} // namespace

MediaKeysServerInternal::MediaKeysServerInternal(
    const std::string &keySystem, const std::shared_ptr<IMainThread> &mainThread,
    const std::shared_ptr<firebolt::rialto::wrappers::IOcdmSystemFactory> &ocdmSystemFactory,
    const std::shared_ptr<IMediaKeySessionFactory> &mediaKeySessionFactory)
    : m_mainThread{mainThread}, m_mediaKeySessionFactory(mediaKeySessionFactory), m_kKeySystem(keySystem)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    if (!m_mainThread)
    {
        throw std::runtime_error("Failed to get the main thread");
    }
    m_mainThreadClientId = m_mainThread->registerClient();

    if (!ocdmSystemFactory)
    {
        throw std::runtime_error("No ocdmSystemFactory");
    }

    bool result = false;
    auto task = [&]()
    {
        m_ocdmSystem = ocdmSystemFactory->createOcdmSystem(keySystem);
        if (!m_ocdmSystem)
        {
            RIALTO_SERVER_LOG_ERROR("Ocdm system could not be created");
        }
        else
        {
            result = true;
        }
    };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    if (!result)
    {
        throw std::runtime_error("MediaKeys construction failed");
    }
}

MediaKeysServerInternal::~MediaKeysServerInternal()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&]()
    {
        m_ocdmSystem.reset();

        m_mainThread->unregisterClient(m_mainThreadClientId);
    };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
}

MediaKeyErrorStatus MediaKeysServerInternal::selectKeyId(int32_t keySessionId, const std::vector<uint8_t> &keyId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = selectKeyIdInternal(keySessionId, keyId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::selectKeyIdInternal(int32_t keySessionId, const std::vector<uint8_t> &keyId)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->selectKeyId(keyId);
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to select key id");
        return status;
    }

    return status;
}

bool MediaKeysServerInternal::containsKey(int32_t keySessionId, const std::vector<uint8_t> &keyId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    bool result{false};
    auto task = [&]() { result = containsKeyInternal(keySessionId, keyId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return result;
}

bool MediaKeysServerInternal::containsKeyInternal(int32_t keySessionId, const std::vector<uint8_t> &keyId)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return false;
    }

    return sessionIter->second->containsKey(keyId);
}

MediaKeyErrorStatus MediaKeysServerInternal::createKeySession(KeySessionType sessionType,
                                                              std::weak_ptr<IMediaKeysClient> client,
                                                              int32_t &keySessionId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = createKeySessionInternal(sessionType, client, keySessionId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::createKeySessionInternal(KeySessionType sessionType,
                                                                      std::weak_ptr<IMediaKeysClient> client,
                                                                      int32_t &keySessionId)
{
    int32_t keySessionIdTemp = generateSessionId();
    std::unique_ptr<IMediaKeySession> mediaKeySession =
        m_mediaKeySessionFactory->createMediaKeySession(m_kKeySystem, keySessionIdTemp, *m_ocdmSystem, sessionType,
                                                        client, m_mainThread);
    if (!mediaKeySession)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to create a new media key session");
        return MediaKeyErrorStatus::FAIL;
    }
    keySessionId = keySessionIdTemp;
    m_mediaKeySessions.emplace(std::make_pair(keySessionId, std::move(mediaKeySession)));

    return MediaKeyErrorStatus::OK;
}

MediaKeyErrorStatus MediaKeysServerInternal::generateRequest(int32_t keySessionId, InitDataType initDataType,
                                                             const std::vector<uint8_t> &initData,
                                                             const LimitedDurationLicense &ldlState)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = generateRequestInternal(keySessionId, initDataType, initData, ldlState); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

void MediaKeysServerInternal::generateRequestAsync(int32_t keySessionId, InitDataType initDataType,
                                                   const std::vector<uint8_t> &initData,
                                                   const LimitedDurationLicense &ldlState,
                                                   std::function<void(MediaKeyErrorStatus)> onDone)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto doneGuard = std::make_shared<GenerateRequestDoneGuard>(std::move(onDone));
    auto task = [this, keySessionId, initDataType, initData, ldlState, doneGuard]()
    { doneGuard->complete(generateRequestInternal(keySessionId, initDataType, initData, ldlState)); };

    m_mainThread->enqueueTask(m_mainThreadClientId, task);
}

MediaKeyErrorStatus MediaKeysServerInternal::generateRequestInternal(int32_t keySessionId, InitDataType initDataType,
                                                                     const std::vector<uint8_t> &initData,
                                                                     const LimitedDurationLicense &ldlState)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->generateRequest(initDataType, initData, ldlState);
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to generate request for the key session %d", keySessionId);
        return status;
    }
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::loadSession(int32_t keySessionId, const std::string &cdmKeySessionId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = loadSessionInternal(keySessionId, cdmKeySessionId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::loadSessionInternal(int32_t keySessionId, const std::string &cdmKeySessionId)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->loadSession(cdmKeySessionId);
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to load the session %d", keySessionId);
        return status;
    }
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::updateSession(int32_t keySessionId, const std::vector<uint8_t> &responseData)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = updateSessionInternal(keySessionId, responseData); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::updateSessionInternal(int32_t keySessionId,
                                                                   const std::vector<uint8_t> &responseData)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->updateSession(responseData);
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to update the session %d", keySessionId);
        return status;
    }
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::setDrmHeader(int32_t keySessionId, const std::vector<uint8_t> &requestData)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = setDrmHeaderInternal(keySessionId, requestData); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::setDrmHeaderInternal(int32_t keySessionId,
                                                                  const std::vector<uint8_t> &requestData)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->setDrmHeader(requestData);
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to set drm header");
        return status;
    }

    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::closeKeySession(int32_t keySessionId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = closeKeySessionInternal(keySessionId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::closeKeySessionInternal(int32_t keySessionId)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->closeKeySession();
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to close the key session %d", keySessionId);
        return status;
    }
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::removeKeySession(int32_t keySessionId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = removeKeySessionInternal(keySessionId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::removeKeySessionInternal(int32_t keySessionId)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->removeKeySession();
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to remove the key session %d", keySessionId);
        return status;
    }
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::deleteDrmStore()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = m_ocdmSystem->deleteSecureStore(); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::deleteKeyStore()
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = m_ocdmSystem->deleteKeyStore(); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::getDrmStoreHash(std::vector<unsigned char> &drmStoreHash)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    constexpr size_t kHashSize{256};
    drmStoreHash.resize(kHashSize);
    MediaKeyErrorStatus status;
    auto task = [&]() { status = m_ocdmSystem->getSecureStoreHash(&drmStoreHash[0], kHashSize); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::getKeyStoreHash(std::vector<unsigned char> &keyStoreHash)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    constexpr size_t kHashSize{256};
    keyStoreHash.resize(kHashSize);
    MediaKeyErrorStatus status;
    auto task = [&]() { status = m_ocdmSystem->getKeyStoreHash(&keyStoreHash[0], kHashSize); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::getLdlSessionsLimit(uint32_t &ldlLimit)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = m_ocdmSystem->getLdlSessionsLimit(&ldlLimit); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::getLastDrmError(int32_t keySessionId, uint32_t &errorCode)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = getLastDrmErrorInternal(keySessionId, errorCode); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::getLastDrmErrorInternal(int32_t keySessionId, uint32_t &errorCode)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->getLastDrmError(errorCode);
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get last drm error");
    }

    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::getDrmTime(uint64_t &drmTime)
{
    MediaKeyErrorStatus status;
    auto task = [&]() { status = m_ocdmSystem->getDrmTime(&drmTime); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::getCdmKeySessionId(int32_t keySessionId, std::string &cdmKeySessionId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = getCdmKeySessionIdInternal(keySessionId, cdmKeySessionId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::releaseKeySession(int32_t keySessionId)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    MediaKeyErrorStatus status;
    auto task = [&]() { status = releaseKeySessionInternal(keySessionId); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
    return status;
}

MediaKeyErrorStatus MediaKeysServerInternal::releaseKeySessionInternal(int32_t keySessionId)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    m_mediaKeySessions.erase(sessionIter);
    return MediaKeyErrorStatus::OK;
}

MediaKeyErrorStatus MediaKeysServerInternal::getCdmKeySessionIdInternal(int32_t keySessionId, std::string &cdmKeySessionId)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return MediaKeyErrorStatus::BAD_SESSION_ID;
    }

    MediaKeyErrorStatus status = sessionIter->second->getCdmKeySessionId(cdmKeySessionId);
    if (MediaKeyErrorStatus::OK != status)
    {
        RIALTO_SERVER_LOG_ERROR("Failed to get cdm key session id");
        return status;
    }

    return status;
}

wrappers::DecryptionStatus MediaKeysServerInternal::decrypt(int32_t keySessionId, GstBuffer *encrypted, GstCaps *caps)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    wrappers::DecryptionStatus status{wrappers::DecryptionStatus::FAIL};

    auto task = [&]() { status = decryptInternal(keySessionId, encrypted, caps); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);

    return status;
}

wrappers::DecryptionStatus MediaKeysServerInternal::decryptInternal(int32_t keySessionId, GstBuffer *encrypted,
                                                                    GstCaps *caps)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return wrappers::DecryptionStatus::INVALID_SESSION;
    }

    wrappers::DecryptionStatus status = sessionIter->second->decrypt(encrypted, caps);
    if (wrappers::DecryptionStatus::OK != status)
    {
        RIALTO_SERVER_LOG_DEBUG("Failed to decrypt buffer.");
        return status;
    }
    RIALTO_SERVER_LOG_INFO("Successfully decrypted buffer.");

    return status;
}

wrappers::DecryptionStatus MediaKeysServerInternal::decryptMulti(int32_t keySessionId,
                                                                 std::vector<GstBuffer *> &bufferVec, GstCaps *caps)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    wrappers::DecryptionStatus status{wrappers::DecryptionStatus::FAIL};

    auto task = [&]() { status = decryptMultiInternal(keySessionId, bufferVec, caps); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);

    return status;
}

wrappers::DecryptionStatus
MediaKeysServerInternal::decryptMultiInternal(int32_t keySessionId, std::vector<GstBuffer *> &bufferVec, GstCaps *caps)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return wrappers::DecryptionStatus::INVALID_SESSION;
    }

    wrappers::DecryptionStatus status = sessionIter->second->decryptMulti(bufferVec, caps);
    if (wrappers::DecryptionStatus::OK != status)
    {
        RIALTO_SERVER_LOG_DEBUG("Failed to decrypt vector of buffers.");
        return status;
    }
    RIALTO_SERVER_LOG_INFO("Successfully decrypted vector of buffers.");

    return status;
}

void MediaKeysServerInternal::subscribeForKeyStatusChange(int32_t keySessionId, const std::vector<uint8_t> &key,
                                                          IDecryptionServiceClient *client, KeyStatus &currentState)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&]() { subscribeForKeyStatusChangeInternal(keySessionId, key, client, currentState); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
}

void MediaKeysServerInternal::subscribeForKeyStatusChangeInternal(int32_t keySessionId, const std::vector<uint8_t> &key,
                                                                  IDecryptionServiceClient *client,
                                                                  KeyStatus &currentState)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return;
    }
    sessionIter->second->subscribeForKeyStatusChange(key, client, currentState);
}

void MediaKeysServerInternal::unsubscribeFromKeyStatusChange(int32_t keySessionId, const std::vector<uint8_t> &key,
                                                             IDecryptionServiceClient *client)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    auto task = [&]() { unsubscribeFromKeyStatusChangeInternal(keySessionId, key, client); };
    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
}

void MediaKeysServerInternal::unsubscribeFromKeyStatusChangeInternal(int32_t keySessionId,
                                                                     const std::vector<uint8_t> &key,
                                                                     IDecryptionServiceClient *client)
{
    auto sessionIter = m_mediaKeySessions.find(keySessionId);
    if (sessionIter == m_mediaKeySessions.end())
    {
        RIALTO_SERVER_LOG_ERROR("Failed to find the session %d", keySessionId);
        return;
    }
    sessionIter->second->unsubscribeFromKeyStatusChange(key, client);
}

void MediaKeysServerInternal::ping(std::unique_ptr<IHeartbeatHandler> &&heartbeatHandler)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");
    auto task = [&]() { heartbeatHandler.reset(); };

    m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);
}

MediaKeyErrorStatus MediaKeysServerInternal::getMetricSystemData(std::vector<uint8_t> &buffer)
{
    RIALTO_SERVER_LOG_DEBUG("entry:");

    uint32_t bufferLength{1024};
    const uint32_t kMaxBufferLength{65536};
    MediaKeyErrorStatus status;
    buffer.resize(bufferLength);

    for (int attempts = 0; bufferLength <= kMaxBufferLength; ++attempts)
    {
        auto task = [&]() { status = m_ocdmSystem->getMetricSystemData(bufferLength, buffer); };
        m_mainThread->enqueueTaskAndWait(m_mainThreadClientId, task);

        if (status != MediaKeyErrorStatus::BUFFER_TOO_SMALL)
        {
            break;
        }

        if (bufferLength >= kMaxBufferLength)
        {
            RIALTO_SERVER_LOG_ERROR("Buffer size %u exceeds the maximum allowed size %u", bufferLength, kMaxBufferLength);
            return MediaKeyErrorStatus::BUFFER_TOO_SMALL;
        }

        RIALTO_SERVER_LOG_WARN("Buffer is too small, resizing from %u to %u", bufferLength, bufferLength * 2);
        bufferLength *= 2;
        buffer.resize(bufferLength);
    }

    if (status == MediaKeyErrorStatus::OK)
    {
        // If the buffer remains larger than bufferLength (due to a previous resize),
        // the client may have values in the extra space. So this resize would ensure the buffer is trimmed to the correct size.
        buffer.resize(bufferLength);
        RIALTO_SERVER_LOG_DEBUG("Successfully retrieved metric system data, final buffer length: %u", bufferLength);
    }
    else
    {
        RIALTO_SERVER_LOG_ERROR("Failed to retrieve metric system data, status: %s, last buffer length tried: %u",
                                firebolt::rialto::mediaKeyErrorStatusToString(status), bufferLength);
    }
    return status;
}

}; // namespace firebolt::rialto::server
