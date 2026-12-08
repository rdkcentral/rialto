/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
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

#include "DecryptorPrivateTestBase.h"
#include "GstBatchDecryptorPrivate.h"
#include <chrono>
#include <memory>
#include <vector>

using ::testing::SetArgReferee;

namespace
{
const std::vector<bool> kNoneDropped{false, false};
const std::vector<bool> kBothDropped{true, true};
const std::vector<bool> kFirstDropped{true, false};
const std::vector<bool> kSecondDropped{false, true};
} // namespace

class RialtoServerDecryptorPrivateDecryptMultiTest
    : public RialtoServerDecryptorPrivateTestBase<GstRialtoBatchDecryptorPrivate>
{
protected:
    GstBuffer m_buffer2 = {};
    GstProtectionMeta m_protectionMeta2 = {};
    GstRialtoProtectionData m_protectionData2 = m_protectionData;
    const int32_t m_keySessionId2 = static_cast<int32_t>(m_keySessionId + 1);
    std::vector<GstBuffer *> m_bufferVec{&m_buffer, &m_buffer2};
    GstStructure m_hdcpFailureStructure{};
    GstMessage m_hdcpFailureMessage{};
    GstStructure m_hdcpRestrictedStructure{};
    GstMessage m_hdcpRestrictedMessage{};
    const unsigned int m_kNumOfRetries{3};
    const std::chrono::milliseconds m_kDecryptWaitTime{100};

    /**
     * Passes the buffers to the decryptor and decrypts them. The buffers are not marked as batch end and there are
     * less of them than the batch size, so the decryptor only accumulates them until decryptMulti is called.
     *
     * @retval for each buffer, true if it is dropped.
     */
    std::vector<bool> decryptMulti()
    {
        const GstRialtoBatchDecryptorPrivate::DecryptMultiResult result{decryptMultiResult()};
        EXPECT_FALSE(result.flushing);
        return result.dropped;
    }

    /**
     * Passes the buffers to the decryptor and decrypts them, see decryptMulti().
     *
     * @retval the full decryption result.
     */
    GstRialtoBatchDecryptorPrivate::DecryptMultiResult decryptMultiResult()
    {
        for (GstBuffer *buffer : m_bufferVec)
        {
            EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->chain(buffer));
            // The accumulated buffers are released when the decryptor is destroyed
            EXPECT_CALL(*m_gstWrapperMock, gstBufferUnref(buffer));
        }
        return m_gstRialtoDecryptorPrivate->decryptMulti(&m_caps);
    }

    void expectGetProtectionData(GstBuffer *buffer, GstRialtoProtectionData *protectionData)
    {
        EXPECT_CALL(*m_protectionMetadataWrapperMock, getProtectionMetadataData(buffer)).WillOnce(Return(protectionData));
    }

    void expectCreateProtectionMetaInfo(int times)
    {
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("kid"), GST_TYPE_BUFFER, &m_key))
            .Times(times)
            .WillRepeatedly(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("iv"), GST_TYPE_BUFFER, &m_iv))
            .Times(times)
            .WillRepeatedly(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("subsample_count"),
                                                               G_TYPE_UINT, m_subsampleCount))
            .Times(times)
            .WillRepeatedly(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("subsamples"),
                                                                 GST_TYPE_BUFFER, &m_subsamples))
            .Times(times)
            .WillRepeatedly(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("encryption_scheme"), G_TYPE_UINT, 0))
            .Times(times)
            .WillRepeatedly(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("init_with_last_15"),
                                                               G_TYPE_UINT, m_initWithLast15))
            .Times(times)
            .WillRepeatedly(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("application/x-cenc"), StrEq("cipher-mode"),
                                                                 G_TYPE_STRING, StrEq(toString(m_cipherMode))))
            .Times(times)
            .WillRepeatedly(Return(&m_structure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureSetUintStub(&m_structure, StrEq("crypt_byte_block"), G_TYPE_UINT, m_crypt))
            .Times(times);
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureSetUintStub(&m_structure, StrEq("skip_byte_block"), G_TYPE_UINT, m_skip))
            .Times(times);
    }

    void expectAddProtectionMeta(GstBuffer *buffer, GstProtectionMeta *meta)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstBufferAddProtectionMeta(buffer, &m_structure)).WillOnce(Return(meta));
    }

    void expectKeyMapping(int times)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstBufferMap(&m_key, _, GST_MAP_READ))
            .Times(times)
            .WillRepeatedly(DoAll(SetArgPointee<1>(m_keyMap), Return(TRUE)));
        EXPECT_CALL(*m_gstWrapperMock, gstBufferUnmap(&m_key, _)).Times(times);
    }

    void expectBothBuffersEncrypted()
    {
        expectGetProtectionData(&m_buffer, &m_protectionData);
        expectGetProtectionData(&m_buffer2, &m_protectionData2);
        expectCreateProtectionMetaInfo(2);
        expectAddProtectionMeta(&m_buffer, &m_protectionMeta);
        expectAddProtectionMeta(&m_buffer2, &m_protectionMeta2);
        expectKeyMapping(2);
    }

    void expectExtendedInterfaceUsed(int32_t keySessionId, bool isUsed)
    {
        EXPECT_CALL(*m_decryptionServiceMock, isExtendedInterfaceUsed(keySessionId)).WillOnce(Return(isUsed));
    }

    void expectKeyStatusSubscription(KeyStatus keyStatus = KeyStatus::USABLE)
    {
        // The subscription is cached for the key, so it is created by the first group using the key only
        EXPECT_CALL(*m_decryptionServiceMock, subscribeForKeyStatusChange(_, m_keyVector, _, _))
            .WillOnce(DoAll(SetArgReferee<3>(keyStatus), Return(std::make_unique<DecryptionServiceSubscriptionMock>())));
    }

    void expectDecryptRetryConfig()
    {
        EXPECT_CALL(*m_decryptionServiceMock, getDecryptionWaitTime()).WillRepeatedly(Return(m_kDecryptWaitTime));
        EXPECT_CALL(*m_decryptionServiceMock, getDecryptionMaxRetries()).WillRepeatedly(Return(m_kNumOfRetries));
    }

    void expectGroupDecrypt(int32_t keySessionId, const std::vector<GstBuffer *> &buffers,
                            firebolt::rialto::wrappers::DecryptionStatus status)
    {
        if (firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED == status)
        {
            // OUTPUT_RESTRICTED is retried getDecryptionMaxRetries() times before the group is dropped
            expectDecryptRetryConfig();
            EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(keySessionId, ::testing::Eq(buffers), &m_caps))
                .Times(m_kNumOfRetries)
                .WillRepeatedly(Return(status));
        }
        else
        {
            EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(keySessionId, ::testing::Eq(buffers), &m_caps))
                .WillOnce(Return(status));
        }
    }

    void expectRemoveProtectionMetadata()
    {
        EXPECT_CALL(*m_protectionMetadataWrapperMock, removeProtectionMetadata(&m_buffer));
        EXPECT_CALL(*m_protectionMetadataWrapperMock, removeProtectionMetadata(&m_buffer2));
    }

    void expectCreateProtectionMetaInfo(const GstRialtoProtectionData &protectionData)
    {
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("kid"), GST_TYPE_BUFFER, &m_key))
            .WillOnce(Return(&m_structure))
            .RetiresOnSaturation();
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("iv"), GST_TYPE_BUFFER, &m_iv))
            .WillOnce(Return(&m_structure))
            .RetiresOnSaturation();
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("subsample_count"),
                                                               G_TYPE_UINT, m_subsampleCount))
            .WillOnce(Return(&m_structure))
            .RetiresOnSaturation();
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewBufferStub(StrEq("application/x-cenc"), StrEq("subsamples"),
                                                                 GST_TYPE_BUFFER, &m_subsamples))
            .WillOnce(Return(&m_structure))
            .RetiresOnSaturation();
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("encryption_scheme"), G_TYPE_UINT, 0))
            .WillOnce(Return(&m_structure))
            .RetiresOnSaturation();
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewUintStub(StrEq("application/x-cenc"), StrEq("init_with_last_15"),
                                                               G_TYPE_UINT, m_initWithLast15))
            .WillOnce(Return(&m_structure))
            .RetiresOnSaturation();
        EXPECT_CALL(*m_gstWrapperMock,
                    gstStructureNewStringStub(StrEq("application/x-cenc"), StrEq("cipher-mode"), G_TYPE_STRING,
                                              StrEq(toString(protectionData.cipherMode))))
            .WillOnce(Return(&m_structure))
            .RetiresOnSaturation();
        if (protectionData.encryptionPatternSet)
        {
            EXPECT_CALL(*m_gstWrapperMock, gstStructureSetUintStub(&m_structure, StrEq("crypt_byte_block"), G_TYPE_UINT,
                                                                   protectionData.crypt))
                .RetiresOnSaturation();
            EXPECT_CALL(*m_gstWrapperMock, gstStructureSetUintStub(&m_structure, StrEq("skip_byte_block"), G_TYPE_UINT,
                                                                   protectionData.skip))
                .RetiresOnSaturation();
        }
    }

    void expectBuffersDecryptedSeparately()
    {
        expectGetProtectionData(&m_buffer, &m_protectionData);
        expectGetProtectionData(&m_buffer2, &m_protectionData2);
        // Newest expectations are matched first, so the first buffer's expectations are set last
        expectCreateProtectionMetaInfo(m_protectionData2);
        expectCreateProtectionMetaInfo(m_protectionData);
        expectAddProtectionMeta(&m_buffer, &m_protectionMeta);
        expectAddProtectionMeta(&m_buffer2, &m_protectionMeta2);
        expectKeyMapping(2);

        EXPECT_CALL(*m_decryptionServiceMock, isExtendedInterfaceUsed(m_keySessionId)).Times(2).WillRepeatedly(Return(false));
        expectKeyStatusSubscription();
        EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer), &m_caps))
            .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
        EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer2), &m_caps))
            .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
        expectRemoveProtectionMetadata();
    }

    void expectHdcpFailure()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPProtectionFailure"), StrEq("message"),
                                                                 G_TYPE_STRING, StrEq("HDCP Output Protection Error")))
            .WillOnce(Return(&m_hdcpFailureStructure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorElement), &m_hdcpFailureStructure))
            .WillOnce(Return(&m_hdcpFailureMessage));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorElement), &m_hdcpFailureMessage))
            .WillOnce(Return(TRUE));
    }

    void expectHdcpOutputRestricted()
    {
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPOutputRestricted"), StrEq("message"),
                                                                 G_TYPE_STRING, StrEq("HDCP Output Restricted")))
            .WillOnce(Return(&m_hdcpRestrictedStructure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorElement), &m_hdcpRestrictedStructure))
            .WillOnce(Return(&m_hdcpRestrictedMessage));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorElement), &m_hdcpRestrictedMessage))
            .WillOnce(Return(TRUE));
    }

    void expectDecryptBySessions(firebolt::rialto::wrappers::DecryptionStatus firstStatus,
                                 firebolt::rialto::wrappers::DecryptionStatus secondStatus)
    {
        m_protectionData2.keySessionId = m_keySessionId2;
        expectBothBuffersEncrypted();
        expectExtendedInterfaceUsed(m_keySessionId, false);
        expectExtendedInterfaceUsed(m_keySessionId2, false);
        expectKeyStatusSubscription();
        expectGroupDecrypt(m_keySessionId, {&m_buffer}, firstStatus);
        expectGroupDecrypt(m_keySessionId2, {&m_buffer2}, secondStatus);
        expectRemoveProtectionMetadata();
    }

    void expectDecryptMulti(firebolt::rialto::wrappers::DecryptionStatus status)
    {
        expectExtendedInterfaceUsed(m_keySessionId, false);
        expectKeyStatusSubscription();
        expectGroupDecrypt(m_keySessionId, m_bufferVec, status);
    }
};

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti returns success for clear samples without decryption.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, SuccessClear)
{
    expectGetProtectionData(&m_buffer, nullptr);
    expectGetProtectionData(&m_buffer2, nullptr);
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti returns success for encrypted samples.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, SuccessEncrypted)
{
    expectBothBuffersEncrypted();
    expectDecryptMulti(firebolt::rialto::wrappers::DecryptionStatus::OK);
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti passes only encrypted samples to decryption.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, SuccessClearAndEncrypted)
{
    expectGetProtectionData(&m_buffer, nullptr);
    expectGetProtectionData(&m_buffer2, &m_protectionData2);
    expectCreateProtectionMetaInfo(1);
    expectAddProtectionMeta(&m_buffer2, &m_protectionMeta2);
    expectKeyMapping(1);
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectKeyStatusSubscription();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer2), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti drops samples if the decryption service decryptMulti fails.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DecryptionServiceDecryptFailure)
{
    expectBothBuffersEncrypted();
    expectDecryptMulti(firebolt::rialto::wrappers::DecryptionStatus::FAIL);
    expectRemoveProtectionMetadata();
    expectDecryptWarning();

    EXPECT_EQ(kBothDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti keeps clear samples when decryption of encrypted samples fails.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, KeepClearSampleWhenDecryptionFails)
{
    expectGetProtectionData(&m_buffer, nullptr);
    expectGetProtectionData(&m_buffer2, &m_protectionData2);
    expectCreateProtectionMetaInfo(1);
    expectAddProtectionMeta(&m_buffer2, &m_protectionMeta2);
    expectKeyMapping(1);
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectKeyStatusSubscription();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer2), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::FAIL));
    expectRemoveProtectionMetadata();
    expectDecryptWarning();

    EXPECT_EQ(kSecondDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti drops samples and posts HDCP restricted message when output is
 * still restricted after all retries. The recovery is reported with the next successfully decrypted samples, as
 * GstRialtoDecryptor does.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, OutputRestricted)
{
    expectBothBuffersEncrypted();
    expectDecryptMulti(firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED);
    expectRemoveProtectionMetadata();
    expectHdcpOutputRestricted();

    EXPECT_EQ(kBothDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti posts HDCP restricted message only once, when output of several
 * groups is restricted.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, OutputRestrictedReportedOncePerRestriction)
{
    expectDecryptBySessions(firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED,
                            firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED);
    expectHdcpOutputRestricted();

    EXPECT_EQ(kBothDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti posts HDCP protection message when samples are successfully
 * decrypted after output was restricted.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, OutputRestrictedReportedOnNextSuccessfulDecryption)
{
    expectDecryptBySessions(firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED,
                            firebolt::rialto::wrappers::DecryptionStatus::OK);
    {
        ::testing::InSequence s;
        expectHdcpOutputRestricted();
        expectHdcpFailure();
    }

    EXPECT_EQ(kFirstDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti keeps the restricted state when restricted output is followed by
 * another decryption failure.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, OutputRestrictedFollowedByDecryptionFailure)
{
    expectDecryptBySessions(firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED,
                            firebolt::rialto::wrappers::DecryptionStatus::FAIL);
    expectHdcpOutputRestricted();
    expectDecryptWarning();

    EXPECT_EQ(kBothDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti posts only HDCP restricted message when samples are successfully
 * decrypted before output is restricted.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, OutputRestrictedAfterSuccessfulDecryption)
{
    expectDecryptBySessions(firebolt::rialto::wrappers::DecryptionStatus::OK,
                            firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED);
    expectHdcpOutputRestricted();

    EXPECT_EQ(kSecondDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti drops samples when no decryption service set.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, NoDecryptionService)
{
    m_gstRialtoDecryptorPrivate->setDecryptionService(nullptr);

    expectBothBuffersEncrypted();
    expectRemoveProtectionMetadata();
    expectDecryptWarning();

    EXPECT_EQ(kBothDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti drops only the sample whose protection meta cannot be added.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, AddProtectionMetaFailure)
{
    expectGetProtectionData(&m_buffer, &m_protectionData);
    expectGetProtectionData(&m_buffer2, nullptr);
    expectCreateProtectionMetaInfo(1);
    expectAddProtectionMeta(&m_buffer, nullptr);
    expectRemoveProtectionMetadata();
    expectDecryptWarning();

    EXPECT_EQ(kFirstDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti decrypts samples of different key sessions separately.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DifferentKeySessions)
{
    m_protectionData2.keySessionId = m_keySessionId2;

    expectBothBuffersEncrypted();
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectExtendedInterfaceUsed(m_keySessionId2, false);
    expectKeyStatusSubscription();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId2, ::testing::ElementsAre(&m_buffer2), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti drops only the samples of the first key session, when its
 * decryption fails, and still decrypts the samples of the second one.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DifferentKeySessionsFirstFailure)
{
    m_protectionData2.keySessionId = m_keySessionId2;

    expectBothBuffersEncrypted();
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectExtendedInterfaceUsed(m_keySessionId2, false);
    expectKeyStatusSubscription();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::FAIL));
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId2, ::testing::ElementsAre(&m_buffer2), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    expectRemoveProtectionMetadata();
    expectDecryptWarning();

    EXPECT_EQ(kFirstDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti keeps the samples of the first key session, when decryption of the
 * second one fails.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DifferentKeySessionsSecondFailure)
{
    m_protectionData2.keySessionId = m_keySessionId2;

    expectBothBuffersEncrypted();
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectExtendedInterfaceUsed(m_keySessionId2, false);
    expectKeyStatusSubscription();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId2, ::testing::ElementsAre(&m_buffer2), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::FAIL));
    expectRemoveProtectionMetadata();
    expectDecryptWarning();

    EXPECT_EQ(kSecondDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti selects the key id before decryption, when extended interface is used.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, SuccessWithKeyIdSelection)
{
    expectBothBuffersEncrypted();
    expectExtendedInterfaceUsed(m_keySessionId, true);
    EXPECT_CALL(*m_decryptionServiceMock, selectKeyId(m_keySessionId, m_keyVector))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OK));
    expectKeyStatusSubscription();
    EXPECT_CALL(*m_decryptionServiceMock,
                decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer, &m_buffer2), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti decrypts samples without key id selection, when key id cannot be mapped.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, SuccessWhenKeyMappingFails)
{
    expectGetProtectionData(&m_buffer, &m_protectionData);
    expectGetProtectionData(&m_buffer2, nullptr);
    expectCreateProtectionMetaInfo(1);
    expectAddProtectionMeta(&m_buffer, &m_protectionMeta);
    expectKeyMappingFailure();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, ::testing::ElementsAre(&m_buffer), &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti decrypts samples with different cipher modes in separate batches.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DifferentCipherModes)
{
    m_protectionData2.cipherMode = firebolt::rialto::CipherMode::CBCS;

    expectBuffersDecryptedSeparately();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti decrypts samples with different crypt byte blocks in separate batches.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DifferentCryptByteBlocks)
{
    m_protectionData2.crypt = m_crypt + 1;

    expectBuffersDecryptedSeparately();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti decrypts samples with different skip byte blocks in separate batches.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DifferentSkipByteBlocks)
{
    m_protectionData2.skip = m_skip + 1;

    expectBuffersDecryptedSeparately();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti decrypts samples with different encryption pattern presence in
 * separate batches.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, DifferentEncryptionPatternSet)
{
    m_protectionData2.encryptionPatternSet = false;

    expectBuffersDecryptedSeparately();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti keeps samples without HDCP message, when output restriction clears
 * within the retries.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, OutputRestrictedRecoversWithinRetries)
{
    expectBothBuffersEncrypted();
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectKeyStatusSubscription();
    expectDecryptRetryConfig();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, m_bufferVec, &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OUTPUT_RESTRICTED))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti retries the decryption, when the key is not usable.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, KeyNotUsableIsRetried)
{
    expectBothBuffersEncrypted();
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectKeyStatusSubscription();
    EXPECT_CALL(*m_decryptionServiceMock, decryptMulti(m_keySessionId, m_bufferVec, &m_caps))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::KEY_NOT_USABLE))
        .WillOnce(Return(firebolt::rialto::wrappers::DecryptionStatus::OK));
    expectRemoveProtectionMetadata();

    EXPECT_EQ(kNoneDropped, decryptMulti());
}

/**
 * Test GstRialtoBatchDecryptorPrivate decryptMulti stops without decryption, when flushing while the key is pending.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptMultiTest, FlushingWhileWaitingForUsableKey)
{
    expectBothBuffersEncrypted();
    expectExtendedInterfaceUsed(m_keySessionId, false);
    expectKeyStatusSubscription(KeyStatus::PENDING);
    m_gstRialtoDecryptorPrivate->onFlushStart();

    EXPECT_TRUE(decryptMultiResult().flushing);
}
