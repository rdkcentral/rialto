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
#include "DecryptorPrivateTestBase.h"
#include "GstDecryptorPrivate.h"

using ::testing::InSequence;

class RialtoServerDecryptorPrivateDecryptTest : public RialtoServerDecryptorPrivateTestBase<GstRialtoDecryptorPrivate>
{
protected:
    void expectPostOutputRestrictedMessage(gboolean postResult = TRUE)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPOutputRestricted"), StrEq("message"),
                                                                 G_TYPE_STRING, StrEq("HDCP Output Restricted")))
            .WillOnce(Return(&m_restrictedStructure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorElement), &m_restrictedStructure))
            .WillOnce(Return(&m_restrictedMessage));
        EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorElement), &m_restrictedMessage))
            .WillOnce(Return(postResult));
    }

    void expectPostOutputRestoredMessage(gboolean postResult = TRUE)
    {
        EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPProtectionFailure"), StrEq("message"),
                                                                 G_TYPE_STRING, StrEq("HDCP Output Protection Error")))
            .WillOnce(Return(&m_restoredStructure));
        EXPECT_CALL(*m_gstWrapperMock,
                    gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorElement), &m_restoredStructure))
            .WillOnce(Return(&m_restoredMessage));
        EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorElement), &m_restoredMessage))
            .WillOnce(Return(postResult));
    }

    void decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus status, GstFlowReturn expectedResult)
    {
        expectGetInfoFromProtectionMeta();
        expectWidevineKeySystem();
        expectAddGstProtectionMeta(true);
        EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps)).WillOnce(Return(status));

        EXPECT_EQ(expectedResult, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
    }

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

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OK));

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

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OK));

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
    expectDecryptWarning();

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::FAIL));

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
        expectGetInfoFromProtectionMeta();
        expectWidevineKeySystem();
        expectAddGstProtectionMeta(true);
        EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
            .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED));

        EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
    }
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

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED));
    expectPostOutputRestrictedMessage();

    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));

    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OK));
    EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPProtectionFailure"), StrEq("message"),
                                                             G_TYPE_STRING, StrEq("HDCP Output Protection Error")))
        .WillOnce(Return(&hdcpFailureStructure));
    EXPECT_CALL(*m_gstWrapperMock, gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorElement), &hdcpFailureStructure))
        .WillOnce(Return(&hdcpFailureMessage));
    EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorElement), &hdcpFailureMessage))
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
    decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);

    expectPostOutputRestoredMessage(FALSE);
    for (int i = 0; i < kSuccessfulFrames; ++i)
    {
        decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OK, GST_FLOW_OK);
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
        decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    }
}

/**
 * Test the restricted state is kept when the restricted message post fails, so the recovery is still reported.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldPostOutputProtectionMessageAfterFailedRestrictedPost)
{
    expectPostOutputRestrictedMessage(FALSE);
    decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);

    expectPostOutputRestoredMessage();
    decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OK, GST_FLOW_OK);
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
    decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OK, GST_FLOW_OK);
    decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
    decryptWithStatus(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED, GST_BASE_TRANSFORM_FLOW_DROPPED);
}

/**
 * Test a decrypt failure inside a restriction episode does not produce a second restricted message.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldNotRepostOutputRestrictedAfterDecryptFailure)
{
    expectPostOutputRestrictedMessage();
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED));
    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectDecryptWarning();
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::FAIL));
    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED));
    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test a decrypt failure inside a restriction episode does not lose the recovery message.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, ShouldPostOutputProtectionAfterRestrictedFailureAndRecovery)
{
    GstStructure hdcpFailureStructure{};
    GstMessage hdcpFailureMessage{};
    expectPostOutputRestrictedMessage();
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OUTPUT_RESTRICTED));
    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    expectDecryptWarning();
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::FAIL));
    EXPECT_EQ(GST_BASE_TRANSFORM_FLOW_DROPPED, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
    EXPECT_CALL(*m_gstWrapperMock, gstStructureNewStringStub(StrEq("HDCPProtectionFailure"), StrEq("message"),
                                                             G_TYPE_STRING, StrEq("HDCP Output Protection Error")))
        .WillOnce(Return(&hdcpFailureStructure));
    EXPECT_CALL(*m_gstWrapperMock, gstMessageNewApplication(GST_OBJECT_CAST(&m_decryptorElement), &hdcpFailureStructure))
        .WillOnce(Return(&hdcpFailureMessage));
    EXPECT_CALL(*m_gstWrapperMock, gstElementPostMessage(GST_ELEMENT_CAST(&m_decryptorElement), &hdcpFailureMessage))
        .WillOnce(Return(TRUE));
    expectGetInfoFromProtectionMeta();
    expectWidevineKeySystem();
    expectAddGstProtectionMeta(true);
    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OK));
    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns success for a playready encrypted sample with mapping problem.
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, PlayreadySuccessEncrypted)
{
    expectGetInfoFromProtectionMeta();
    expectPlayreadyKeySystem();
    expectKeyMappingFailure();
    expectAddGstProtectionMeta(true);

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OK));

    EXPECT_EQ(GST_FLOW_OK, m_gstRialtoDecryptorPrivate->decrypt(&m_buffer, &m_caps));
}

/**
 * Test GstRialtoDecryptorPrivate decrypt returns success for a playready encrypted sample
 */
TEST_F(RialtoServerDecryptorPrivateDecryptTest, PlayreadySuccessEncryptedMappingFail)
{
    expectGetInfoFromProtectionMeta();
    expectPlayreadyKeySystem();
    expectSuccessfulKeyIdSelection();
    expectAddGstProtectionMeta(true);

    EXPECT_CALL(*m_decryptionServiceMock, decrypt(m_keySessionId, &m_buffer, &m_caps))
        .WillOnce(Return(firebolt::rialto::MediaKeyErrorStatus::OK));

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
