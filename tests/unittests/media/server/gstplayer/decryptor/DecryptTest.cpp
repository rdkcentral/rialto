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
#include "DecryptionServiceMock.h"
#include "GlibWrapperFactoryMock.h"
#include "GlibWrapperMock.h"
#include "GstDecryptorPrivate.h"
#include "GstProtectionMetadataHelperMock.h"
#include "GstWrapperFactoryMock.h"
#include "GstWrapperMock.h"
#include <condition_variable>
#include <gtest/gtest.h>
#include <mutex>
#include <thread>

using namespace firebolt::rialto;
using namespace firebolt::rialto::server;
using namespace firebolt::rialto::wrappers;

using ::testing::_;
using ::testing::DoAll;
using ::testing::InSequence;
using ::testing::Invoke;
using ::testing::Return;
using ::testing::SetArgPointee;
using ::testing::SetArgReferee;
using ::testing::StrEq;
using ::testing::StrictMock;

static const char *toString(const firebolt::rialto::CipherMode &cipherMode)
{
    switch (cipherMode)
    {
    case firebolt::rialto::CipherMode::CBCS:
    {
        return "cbcs";
    }
    case firebolt::rialto::CipherMode::CENC:
    {
        return "cenc";
    }
    case firebolt::rialto::CipherMode::CBC1:
    {
        return "cbc1";
    }
    case firebolt::rialto::CipherMode::CENS:
    {
        return "cens";
    }
    case firebolt::rialto::CipherMode::UNKNOWN:
    default:
    {
        return "unknown";
    }
    }
}

class RialtoServerDecryptorPrivateDecryptTest : public ::testing::Test
{
protected:
    std::shared_ptr<StrictMock<GstWrapperFactoryMock>> m_gstWrapperFactoryMock;
    std::shared_ptr<StrictMock<GlibWrapperFactoryMock>> m_glibWrapperFactoryMock;
    std::shared_ptr<StrictMock<GstWrapperMock>> m_gstWrapperMock;
    std::shared_ptr<StrictMock<GlibWrapperMock>> m_glibWrapperMock;
    std::unique_ptr<GstRialtoDecryptorPrivate> m_gstRialtoDecryptorPrivate;
    std::shared_ptr<StrictMock<DecryptionServiceMock>> m_decryptionServiceMock;
    StrictMock<GstProtectionMetadataHelperMock> *m_protectionMetadataWrapperMock;
    std::unique_ptr<StrictMock<GstProtectionMetadataHelperMock>> protectionMetadataWrapperMock;

    GstBaseTransform m_decryptorBase = {};
    GstBuffer m_buffer = {};
    GstProtectionMeta m_protectionMeta = {};
    uint32_t m_keySessionId = 1u;
    uint32_t m_subsampleCount = 2u;
    uint32_t m_initWithLast15 = 3u;
    uint32_t m_crypt = 4u;
    uint32_t m_skip = 5u;
    firebolt::rialto::CipherMode m_cipherMode = firebolt::rialto::CipherMode::CENC;
    const GValue m_keyValue = {};
    const GValue m_ivValue = {};
    const GValue m_subsamplesValue = {};
    GstBuffer m_key = {};
    GstBuffer m_iv = {};
    GstBuffer m_subsamples = {};
    GstCaps m_caps{};
    GstStructure m_structure{};
    std::vector<uint8_t> m_keyVector{1, 2, 3, 4};
    GstMapInfo m_keyMap{nullptr, GST_MAP_READ, m_keyVector.data(), m_keyVector.size(), m_keyVector.size(), nullptr};
    GstRialtoProtectionData m_protectionData = {static_cast<int32_t>(m_keySessionId),
                                                m_subsampleCount,
                                                m_initWithLast15,
                                                &m_key,
                                                &m_iv,
                                                &m_subsamples,
                                                m_cipherMode,
                                                m_crypt,
                                                m_skip,
                                                true};
    GError m_gError = {};
    GstMessage m_message = {};
    const unsigned int m_kNumOfRetries{3};
    const std::chrono::milliseconds m_kDecryptWaitTime{100};
    bool m_subscribedForKeyStatusChange{false};
    std::mutex m_mutex;
    std::condition_variable m_cv;

    RialtoServerDecryptorPrivateDecryptTest()
        : m_gstWrapperFactoryMock(std::make_shared<StrictMock<GstWrapperFactoryMock>>()),
          m_glibWrapperFactoryMock(std::make_shared<StrictMock<GlibWrapperFactoryMock>>()),
          m_gstWrapperMock(std::make_shared<StrictMock<GstWrapperMock>>()),
          m_glibWrapperMock(std::make_shared<StrictMock<GlibWrapperMock>>()),
          m_decryptionServiceMock(std::make_shared<StrictMock<DecryptionServiceMock>>())
    {
        createDecryptorPrivate();

        m_gstRialtoDecryptorPrivate->setDecryptionService(m_decryptionServiceMock.get());

        protectionMetadataWrapperMock = std::make_unique<StrictMock<GstProtectionMetadataHelperMock>>();
        m_protectionMetadataWrapperMock = protectionMetadataWrapperMock.get();
        m_gstRialtoDecryptorPrivate->setProtectionMetadataWrapper(std::move(protectionMetadataWrapperMock));
    }

    void createDecryptorPrivate()
    {
        EXPECT_CALL(*m_gstWrapperFactoryMock, getGstWrapper()).WillOnce(Return(m_gstWrapperMock));
        EXPECT_CALL(*m_glibWrapperFactoryMock, getGlibWrapper()).WillOnce(Return(m_glibWrapperMock));

        EXPECT_NO_THROW(m_gstRialtoDecryptorPrivate =
                            std::make_unique<GstRialtoDecryptorPrivate>(&m_decryptorBase, m_gstWrapperFactoryMock,
                                                                        m_glibWrapperFactoryMock));
        EXPECT_NE(m_gstRialtoDecryptorPrivate, nullptr);
    }

    void expectGetInfoFromProtectionMeta()
    {
        EXPECT_CALL(*m_protectionMetadataWrapperMock, getProtectionMetadataData(&m_buffer))
            .WillOnce(Return(&m_protectionData));
        EXPECT_CALL(*m_protectionMetadataWrapperMock, removeProtectionMetadata(&m_buffer));
    }

    void expectWidevineKeySystem()
    {
        EXPECT_CALL(*m_decryptionServiceMock, isExtendedInterfaceUsed(m_keySessionId)).WillOnce(Return(false));
    }

    void expectPlayreadyKeySystem()
    {
        EXPECT_CALL(*m_decryptionServiceMock, isExtendedInterfaceUsed(m_keySessionId)).WillOnce(Return(true));
    }

    void expectKeyMappingFailure()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstBufferMap(&m_key, _, GST_MAP_READ)).WillOnce(Return(FALSE));
    }

    void expectKeyUsable()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstBufferMap(&m_key, _, GST_MAP_READ))
            .WillOnce(DoAll(SetArgPointee<1>(m_keyMap), Return(TRUE)));
        EXPECT_CALL(*m_gstWrapperMock, gstBufferUnmap(&m_key, _));
        EXPECT_CALL(*m_decryptionServiceMock, subscribeForKeyStatusChange(m_keySessionId, m_keyVector, _, _))
            .WillOnce(DoAll(SetArgReferee<3>(KeyStatus::USABLE),
                            Return(std::make_unique<DecryptionServiceSubscriptionMock>())));
    }

    void expectKeyCheckWithoutSubscription()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstBufferMap(&m_key, _, GST_MAP_READ))
            .WillOnce(DoAll(SetArgPointee<1>(m_keyMap), Return(TRUE)));
        EXPECT_CALL(*m_gstWrapperMock, gstBufferUnmap(&m_key, _));
    }

    void expectKeyPending()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstBufferMap(&m_key, _, GST_MAP_READ))
            .WillOnce(DoAll(SetArgPointee<1>(m_keyMap), Return(TRUE)));
        EXPECT_CALL(*m_gstWrapperMock, gstBufferUnmap(&m_key, _));
        EXPECT_CALL(*m_decryptionServiceMock, subscribeForKeyStatusChange(m_keySessionId, m_keyVector, _, _))
            .WillOnce(Invoke(
                [&](int32_t, const std::vector<uint8_t> &, IDecryptionServiceClient *, KeyStatus &currentState)
                {
                    currentState = KeyStatus::PENDING;
                    {
                        std::unique_lock<std::mutex> lock{m_mutex};
                        m_subscribedForKeyStatusChange = true;
                    }
                    m_cv.notify_one();
                    return std::make_unique<DecryptionServiceSubscriptionMock>();
                }));
    }

    void expectSuccessfulKeyIdSelection()
    {
        EXPECT_CALL(*m_decryptionServiceMock, selectKeyId(m_keySessionId, m_keyVector));
        EXPECT_CALL(*m_gstWrapperMock, gstBufferUnref(&m_key));
        EXPECT_CALL(*m_gstWrapperMock, gstBufferNew()).WillOnce(Return(&m_key));
    }

    void expectAddGstProtectionMeta(bool encryptionPatternSet)
    {
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("kid"), GST_TYPE_BUFFER, &m_key))
            .WillOnce(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("iv"), GST_TYPE_BUFFER, &m_iv))
            .WillOnce(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("subsample_count"),
                                                               G_TYPE_UINT, m_subsampleCount))
            .WillOnce(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("subsamples"),
                                                                 GST_TYPE_BUFFER, &m_subsamples))
            .WillOnce(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("encryption_scheme"), G_TYPE_UINT, 0))
            .WillOnce(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("init_with_last_15"),
                                                               G_TYPE_UINT, m_initWithLast15))
            .WillOnce(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("application/x-cenc"), StrEq("cipher-mode"),
                                                                 G_TYPE_STRING, StrEq(toString(m_cipherMode))))
            .WillOnce(Return(&m_structure));

        if (encryptionPatternSet)
        {
            EXPECT_CALL(*m_gstWrapperMock,
                        gstStructureSetUintStub(&m_structure, StrEq("crypt_byte_block"), G_TYPE_UINT, m_crypt));
            EXPECT_CALL(*m_gstWrapperMock,
                        gstStructureSetUintStub(&m_structure, StrEq("skip_byte_block"), G_TYPE_UINT, m_skip));
        }

        EXPECT_CALL(*m_gstWrapperMock, gstBufferAddProtectionMeta(&m_buffer, &m_structure))
            .WillOnce(Return(&m_protectionMeta));
    }

    void expectDecryptWarning()
    {
        EXPECT_CALL(*m_glibWrapperMock, gErrorNewLiteral(GST_STREAM_ERROR, GST_STREAM_ERROR_DECRYPT, _))
            .WillOnce(Return(&m_gError));
        EXPECT_CALL(*m_gstWrapperMock, gstMessageNewWarning(GST_OBJECT_CAST(&m_decryptorBase), &m_gError, _))
            .WillOnce(Return(&m_message));
        EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorBase), &m_message))
            .WillOnce(Return(TRUE));
        EXPECT_CALL(*m_glibWrapperMock, gErrorFree(&m_gError));
    }

    void expectPostOutputRestrictedMessage(gboolean postResult = TRUE)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPOutputRestricted"), StrEq("message"),
                                                                 G_TYPE_STRING, StrEq("HDCP Output Restricted")))
            .WillOnce(Return(&m_restrictedStructure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorBase), &m_restrictedStructure))
            .WillOnce(Return(&m_restrictedMessage));
        EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorBase), &m_restrictedMessage))
            .WillOnce(Return(postResult));
    }

    void expectPostOutputRestoredMessage(gboolean postResult = TRUE)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPProtectionFailure"), StrEq("message"),
                                                                 G_TYPE_STRING, StrEq("HDCP Output Protection Error")))
            .WillOnce(Return(&m_restoredStructure));
        EXPECT_CALL(*m_gstWrapperMock, gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorBase), &m_restoredStructure))
            .WillOnce(Return(&m_restoredMessage));
        EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorBase), &m_restoredMessage))
            .WillOnce(Return(postResult));
    }

    void expectKeyCheck()
    {
        // The key status subscription is created on the first decrypt only and cached afterwards
        if (m_keyStatusSubscribed)
        {
            expectKeyCheckWithoutSubscription();
        }
        else
        {
            expectKeyUsable();
            m_keyStatusSubscribed = true;
        }
    }

    void expectDecryptRetryConfig()
    {
        EXPECT_CALL(*m_decryptionServiceMock, getDecryptionWaitTime()).WillRepeatedly(Return(m_kDecryptWaitTime));
        EXPECT_CALL(*m_decryptionServiceMock, getDecryptionMaxRetries()).WillRepeatedly(Return(m_kNumOfRetries));
    }

    void decryptWithStatus(wrappers::DecryptionStatus status, GstFlowReturn expectedResult)
    {
        expectGetInfoFromProtectionMeta();
        expectWidevineKeySystem();
        expectAddGstProtectionMeta(true);
        expectKeyCheck();
        if (wrappers::DecryptionStatus::OUTPUT_RESTRICTED == status)
        {
            // OUTPUT_RESTRICTED is retried getDecryptionMaxRetries() times before the frame is dropped
            expectDecryptRetryConfig();
            EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
                .Times(m_kNumOfRetries)
                .WillRepeatedly(Return(status));
        }
        else
        {
            if (wrappers::DecryptionStatus::FAIL == status)
            {
                expectDecryptWarning();
            }
            EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps)).WillOnce(Return(status));
        }

        EXPECT_EQ(expectedResult, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
    }

    bool m_keyStatusSubscribed{false};

    GstStructure m_restrictedStructure{};
    GstMessage m_restrictedMessage{};
    GstStructure m_restoredStructure{};
    GstMessage m_restoredMessage{};
};

/**
 * Test GstRialtoDecryptorPrivate decrypt returns success for an encrypted sample.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, SuccessEncrypted)
{
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyUsable();

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns success for an encrypted sample with no encryption pattern.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, SuccessEncryptedNoEncryptionPattern)
{
    m_protectionData.encryptionPatternSet = false;

    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(false);
    expectKeyUsable();

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns OK if the decryption service decrypt fails.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, DecryptionServiceDecryptFailure)
{
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyUsable();
    expectDecryptWarning();

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::FAIL));

    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate posts one HDCP restricted message per restriction episode, however many protected
 * frames are dropped, and none while the restriction lasts.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldPostOutputRestrictedMessageOncePerRestriction)
{
    constexpr int kRestrictedFrames{5};
    expectPostOutputRestrictedMessage();
    for (int i = 0; i < kRestrictedFrames; ++i)
    {
        decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    }
}

/**
 * Test no HDCP restricted message is posted when OUTPUT_RESTRICTED clears within the retry budget, as no frame is
 * dropped.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldNotPostOutputRestrictedMessageWhenRetrySucceeds)
{
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyUsable();
    expectDecryptRetryConfig();
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OUTPUT_RESTRICTED))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate posts an HDCP protection message after decryption recovers.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldPostOutputProtectionMessageAfterRestrictedDecryptRecovers)
{
    GstStructure hdcpFailureStructure{};
    GstMessage hdcpFailureMessage{};

    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyUsable();

    EXPECT_CALL(*m_decryptionServiceMock, getDecryptionWaitTime()).WillRepeatedly(Return(m_kDecryptWaitTime));
    EXPECT_CALL(*m_decryptionServiceMock, getDecryptionMaxRetries()).WillRepeatedly(Return(m_kNumOfRetries));
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .Times(m_kNumOfRetries)
        .WillRepeatedly(Return(wrappers::DecryptionStatus::OUTPUT_RESTRICTED));
    expectPostOutputRestrictedMessage();

    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));

    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyCheckWithoutSubscription();
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));
    EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPProtectionFailure"), StrEq("message"),
                                                             G_TYPE_STRING, StrEq("HDCP Output Protection Error")))
        .WillOnce(Return(&hdcpFailureStructure));
    EXPECT_CALL(*m_gstWrapperMock, gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorBase), &hdcpFailureStructure))
        .WillOnce(Return(&hdcpFailureMessage));
    EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorBase), &hdcpFailureMessage))
        .WillOnce(Return(TRUE));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test a failed HDCP recovery message post is not retried: posting fails only without a bus (teardown).
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldNotRetryOutputProtectionMessageAfterFailedPost)
{
    constexpr int kSuccessfulFrames{3};

    expectPostOutputRestrictedMessage();
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);

    expectPostOutputRestoredMessage(FALSE);
    for (int i = 0; i < kSuccessfulFrames; ++i)
    {
        decryptWithStatus(wrappers::DecryptionStatus::OK, GST_FLOW_OK);
    }
}

/**
 * Test a failed HDCP restricted message post is not retried on the following restricted frames.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldNotRetryOutputRestrictedMessageAfterFailedPost)
{
    constexpr int kRestrictedFrames{3};

    expectPostOutputRestrictedMessage(FALSE);
    for (int i = 0; i < kRestrictedFrames; ++i)
    {
        decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    }
}

/**
 * Test the restricted state is kept when the restricted message post fails, so the recovery is still reported.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldPostOutputProtectionMessageAfterFailedRestrictedPost)
{
    expectPostOutputRestrictedMessage(FALSE);
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);

    expectPostOutputRestoredMessage();
    decryptWithStatus(wrappers::DecryptionStatus::OK, GST_FLOW_OK);
}

/**
 * Test a new restriction after recovery is reported again, once.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldPostOutputRestrictedMessageAgainAfterRecovery)
{
    {
        InSequence seq;
        expectPostOutputRestrictedMessage();
        expectPostOutputRestoredMessage();
        expectPostOutputRestrictedMessage();
    }
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    decryptWithStatus(wrappers::DecryptionStatus::OK, GST_FLOW_OK);
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
}

/**
 * Test a decrypt failure inside a restriction episode does not produce a second restricted message.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldNotRepostOutputRestrictedAfterDecryptFailure)
{
    expectPostOutputRestrictedMessage();
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    decryptWithStatus(wrappers::DecryptionStatus::FAIL, GST_BASE_TRANSFORM_FLOW_DROPPED);
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
}

/**
 * Test a decrypt failure inside a restriction episode does not lose the recovery message.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldPostOutputProtectionAfterRestrictedFailureAndRecovery)
{
    expectPostOutputRestrictedMessage();
    decryptWithStatus(wrappers::DecryptionStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    decryptWithStatus(wrappers::DecryptionStatus::FAIL, GST_BASE_TRANSFORM_FLOW_DROPPED);

    expectPostOutputRestoredMessage();
    decryptWithStatus(wrappers::DecryptionStatus::OK, GST_FLOW_OK);
}

/**
 * Test GstRialtoDecryptorPrivate tries to retry decrypt when the license is expired
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldRetryDecryptWhenKeyNotUsable)
{
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyUsable();

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::KEY_NOT_USABLE))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate waits for the usable key before the decrypt
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldWaitForKeyStatusChangeWhenKeyNotUsable)
{
    std::thread notifyThread{[&]()
                             {
                                 std::unique_lock<std::mutex> lock{m_mutex};
                                 m_cv.wait(lock, [&]() { return m_subscribedForKeyStatusChange; });
                                 std::this_thread::sleep_for(std::chrono::milliseconds{200});
                                 m_gstRialtoDecryptorPrivate->onKeyStatusChanged(m_keyVector, KeyStatus::USABLE);
                             }};

    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyPending();

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));

    notifyThread.join();
}

/**
 * Test GstRialtoDecryptorPrivate waits for the state change to NULL before the decrypt if key not usable
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldWaitForStateChangeToNullWhenKeyNotUsable)
{
    std::thread notifyThread{[&]()
                             {
                                 std::unique_lock<std::mutex> lock{m_mutex};
                                 m_cv.wait(lock, [&]() { return m_subscribedForKeyStatusChange; });
                                 std::this_thread::sleep_for(std::chrono::milliseconds{200});
                                 m_gstRialtoDecryptorPrivate->onStateChangeToNull();
                             }};

    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyPending();
    m_gstRialtoDecryptorPrivate->onStateChangeToPaused();

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));

    notifyThread.join();
}

/**
 * Test GstRialtoDecryptorPrivate waits for the flushing state before the decrypt if key not usable
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldWaitForFlushingWhenKeyNotUsable)
{
    std::thread notifyThread{[&]()
                             {
                                 std::unique_lock<std::mutex> lock{m_mutex};
                                 m_cv.wait(lock, [&]() { return m_subscribedForKeyStatusChange; });
                                 std::this_thread::sleep_for(std::chrono::milliseconds{200});
                                 m_gstRialtoDecryptorPrivate->onFlushStart();
                             }};

    EXPECT_CALL(*m_protectionMetadataWrapperMock, getProtectionMetadataData(&m_buffer)).WillOnce(Return(&m_protectionData));
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectKeyPending();
    m_gstRialtoDecryptorPrivate->onStateChangeToPaused();

    EXPECT_EQ(GST_FLOW_FLUSHING, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));

    m_gstRialtoDecryptorPrivate->onFlushStop();

    notifyThread.join();
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns success for a playready encrypted sample with mapping problem.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, PlayreadySuccessEncryptedMappingFail)
{
    expectGetInfoFromProtectionMeta();
    expectKeyMappingFailure();
    expectAddGstProtectionMeta(true);

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns success for a playready encrypted sample
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, PlayreadySuccessEncrypted)
{
    expectGetInfoFromProtectionMeta();
    expectPlayreadyKeySystem();
    expectKeyUsable();
    expectSuccessfulKeyIdSelection();
    expectAddGstProtectionMeta(true);

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(wrappers::DecryptionStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns success for a clear sample.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, SuccessClear)
{
    EXPECT_CALL(*m_protectionMetadataWrapperMock, getProtectionMetadataData(&m_buffer)).WillOnce(Return(nullptr));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns OK when no decryption service set.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, NoDecryptionService)
{
    m_gstRialtoDecryptorPrivate->setDecryptionService(nullptr);

    expectGetInfoFromProtectionMeta();
    expectDecryptWarning();

    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}
