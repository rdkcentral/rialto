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

#include "MediaPipelineCapabilitiesIpc.h"
#include "IpcModuleBase.h"
#include <gtest/gtest.h>

using ::testing::Return;
using ::testing::WithArgs;

namespace
{
const std::vector<std::string> kDefaultVideoMimeTypes{"video/h264", "video/h265", "video/x-av1", "video/x-vp9"};
const std::vector<std::string> kDefaultAudioMimeTypes{"audio/mp4", "audio/aac", "audio/mp3", "audio/x-eac3",
                                                      "audio/x-opus"};
const std::vector<std::string> kDefaultSubtitleMimeTypes{"text/vtt", "text/ttml"};
const char *kPropertyName = "immediate-output";
} // namespace
class MediaPipelineCapabilitiesIpcTest : public IpcModuleBase, public ::testing::Test
{
protected:
    std::unique_ptr<IMediaPipelineCapabilities> m_sut;

    void createMediaPipelineCapabilitiesIpc()
    {
        expectInitIpc();

        EXPECT_NO_THROW(m_sut = std::make_unique<MediaPipelineCapabilitiesIpc>(*m_ipcClientMock));
    }

    std::vector<std::string> m_mimeTypes = {"video/h264", "video/h265"};

public:
    void setGetSupportedMimeTypesResponse(google::protobuf::Message *response)
    {
        firebolt::rialto::GetSupportedMimeTypesResponse *getSupportedMimeTypesResponse =
            dynamic_cast<firebolt::rialto::GetSupportedMimeTypesResponse *>(response);
        for (const std::string &mimeType : m_mimeTypes)
        {
            getSupportedMimeTypesResponse->add_mime_types(mimeType);
        }
    }

    void setIsMimeTypeSupportedResponse(google::protobuf::Message *response)
    {
        firebolt::rialto::IsMimeTypeSupportedResponse *isMimeTypeSupportedResponse =
            dynamic_cast<firebolt::rialto::IsMimeTypeSupportedResponse *>(response);
        isMimeTypeSupportedResponse->set_is_supported(true);
    }

    void setGetSupportedPropertiesResponse(google::protobuf::Message *response)
    {
        firebolt::rialto::GetSupportedPropertiesResponse *getSupportedPropertiesResponse =
            dynamic_cast<firebolt::rialto::GetSupportedPropertiesResponse *>(response);
        getSupportedPropertiesResponse->add_supported_properties(kPropertyName);
    }

    void setIsVideoMasterResponse(google::protobuf::Message *response)
    {
        firebolt::rialto::IsVideoMasterResponse *isVideoMasterResponse =
            dynamic_cast<firebolt::rialto::IsVideoMasterResponse *>(response);
        isVideoMasterResponse->set_is_video_master(true);
    }

    // After a failed reattach the module holds no channel, so the next attempt goes straight to attachChannel()
    void expectRetryAttachFailure()
    {
        EXPECT_CALL(*m_ipcClientMock, getChannel()).WillOnce(Return(m_channelMock)).RetiresOnSaturation();
        EXPECT_CALL(*m_channelMock, isConnected()).InSequence(m_isConnectedSeq).WillOnce(Return(false)).RetiresOnSaturation();
        EXPECT_CALL(*m_ipcClientMock, reconnect()).WillOnce(Return(false)).RetiresOnSaturation();
    }

    void expectRetryAttachSuccess()
    {
        expectAttachChannel();
        EXPECT_CALL(*m_ipcClientMock, createRpcController()).WillOnce(Return(m_controllerMock)).RetiresOnSaturation();
        EXPECT_CALL(*m_ipcClientMock, createBlockingClosure()).WillOnce(Return(m_blockingClosureMock)).RetiresOnSaturation();
        EXPECT_CALL(*m_blockingClosureMock, wait()).RetiresOnSaturation();
        EXPECT_CALL(*m_controllerMock, Failed()).WillOnce(Return(false)).RetiresOnSaturation();
    }
};

TEST_F(MediaPipelineCapabilitiesIpcTest, createMediaPipelineCapabilitiesIpc)
{
    createMediaPipelineCapabilitiesIpc();
}

TEST_F(MediaPipelineCapabilitiesIpcTest, createMediaPipelineCapabilitiesTestAttachChannelFailure)
{
    expectInitIpcButAttachChannelFailure();
    EXPECT_NO_THROW(m_sut = std::make_unique<MediaPipelineCapabilitiesIpc>(*m_ipcClientMock));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesAttachesChannelOnFirstUseAfterAttachFailure)
{
    expectInitIpcButAttachChannelFailure();
    EXPECT_NO_THROW(m_sut = std::make_unique<MediaPipelineCapabilitiesIpc>(*m_ipcClientMock));

    expectAttachChannel();
    EXPECT_CALL(*m_ipcClientMock, createRpcController()).WillOnce(Return(m_controllerMock));
    EXPECT_CALL(*m_ipcClientMock, createBlockingClosure()).WillOnce(Return(m_blockingClosureMock));
    EXPECT_CALL(*m_blockingClosureMock, wait());
    EXPECT_CALL(*m_controllerMock, Failed()).WillOnce(Return(false));
    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedMimeTypesResponse)));

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::VIDEO), m_mimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesSuccess)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallSuccess();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedMimeTypesResponse)));

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::VIDEO), m_mimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesDisconnected)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallDisconnected();
    expectRetryAttachFailure();

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::VIDEO), kDefaultVideoMimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesDisconnectedReconnectChannel)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallReconnected();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedMimeTypesResponse)));

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::VIDEO), m_mimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesFailure)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallFailure();
    expectIpcApiCallFailure();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), _, _, _, _)).Times(2);

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::VIDEO), kDefaultVideoMimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesFailureReturnsDefaultAudioMimeTypes)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallFailure();
    expectIpcApiCallFailure();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), _, _, _, _)).Times(2);

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::AUDIO), kDefaultAudioMimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesFailureReturnsDefaultSubtitleMimeTypes)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallFailure();
    expectIpcApiCallFailure();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), _, _, _, _)).Times(2);

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::SUBTITLE), kDefaultSubtitleMimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesFailureReturnsEmptyListForUnknownSource)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallFailure();
    expectIpcApiCallFailure();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), _, _, _, _)).Times(2);

    EXPECT_TRUE(m_sut->getSupportedMimeTypes(MediaSourceType::UNKNOWN).empty());
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesFailureThenRetrySucceeds)
{
    createMediaPipelineCapabilitiesIpc();

    EXPECT_CALL(*m_channelMock, isConnected()).WillRepeatedly(Return(true));
    EXPECT_CALL(*m_ipcClientMock, createRpcController()).Times(2).WillRepeatedly(Return(m_controllerMock));
    EXPECT_CALL(*m_ipcClientMock, createBlockingClosure()).Times(2).WillRepeatedly(Return(m_blockingClosureMock));
    EXPECT_CALL(*m_blockingClosureMock, wait()).Times(2);
    EXPECT_CALL(*m_controllerMock, Failed()).WillOnce(Return(true)).WillOnce(Return(false));
    EXPECT_CALL(*m_controllerMock, ErrorText()).WillOnce(Return("Failed for some reason..."));
    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(Return())
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedMimeTypesResponse)));

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::VIDEO), m_mimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedMimeTypesDisconnectedThenReconnectsOnRetry)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallDisconnected();
    expectRetryAttachSuccess();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedMimeTypesResponse)));

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::VIDEO), m_mimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsMimeTypeSupportedSuccess)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallSuccess();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("isMimeTypeSupported"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setIsMimeTypeSupportedResponse)));

    EXPECT_TRUE(m_sut->isMimeTypeSupported("video/h264"));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedPropertiesDisconnectedReconnectChannel)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallReconnected();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedProperties"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedPropertiesResponse)));

    std::vector<std::string> propertiesToLookFor{kPropertyName};
    std::vector<std::string> propertiesSupported{
        m_sut->getSupportedProperties(MediaSourceType::VIDEO, propertiesToLookFor)};
    EXPECT_EQ(propertiesToLookFor, propertiesSupported);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedPropertiesFailure)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallFailure();
    expectIpcApiCallFailure();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedProperties"), _, _, _, _)).Times(2);

    std::vector<std::string> propertiesToLookFor{kPropertyName};
    std::vector<std::string> propertiesSupported{
        m_sut->getSupportedProperties(MediaSourceType::VIDEO, propertiesToLookFor)};
    EXPECT_TRUE(propertiesSupported.empty());
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedPropertiesFailureThenRetrySucceeds)
{
    createMediaPipelineCapabilitiesIpc();

    EXPECT_CALL(*m_channelMock, isConnected()).WillRepeatedly(Return(true));
    EXPECT_CALL(*m_ipcClientMock, createRpcController()).Times(2).WillRepeatedly(Return(m_controllerMock));
    EXPECT_CALL(*m_ipcClientMock, createBlockingClosure()).Times(2).WillRepeatedly(Return(m_blockingClosureMock));
    EXPECT_CALL(*m_blockingClosureMock, wait()).Times(2);
    EXPECT_CALL(*m_controllerMock, Failed()).WillOnce(Return(true)).WillOnce(Return(false));
    EXPECT_CALL(*m_controllerMock, ErrorText()).WillOnce(Return("Failed for some reason..."));
    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedProperties"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(Return())
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedPropertiesResponse)));

    std::vector<std::string> propertiesToLookFor{kPropertyName};
    EXPECT_EQ(m_sut->getSupportedProperties(MediaSourceType::VIDEO, propertiesToLookFor), propertiesToLookFor);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedPropertiesSuccess)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallSuccess();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedProperties"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedPropertiesResponse)));

    std::vector<std::string> propertiesToLookFor{kPropertyName};
    std::vector<std::string> propertiesSupported{
        m_sut->getSupportedProperties(MediaSourceType::VIDEO, propertiesToLookFor)};
    EXPECT_EQ(propertiesToLookFor, propertiesSupported);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsMimeTypeSupportedsDisconnected)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallDisconnected();

    EXPECT_FALSE(m_sut->isMimeTypeSupported("video/h264"));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsMimeTypeSupportedDisconnectedReconnectChannel)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallReconnected();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("isMimeTypeSupported"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setIsMimeTypeSupportedResponse)));

    EXPECT_TRUE(m_sut->isMimeTypeSupported("video/h264"));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsMimeTypeSupportedFailure)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallFailure();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("isMimeTypeSupported"), _, _, _, _));

    EXPECT_FALSE(m_sut->isMimeTypeSupported("video/h264"));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, GetSupportedSubtitlesMimeTypesSuccess)
{
    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallSuccess();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("getSupportedMimeTypes"), m_controllerMock.get(), _, _,
                                           m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setGetSupportedMimeTypesResponse)));

    EXPECT_EQ(m_sut->getSupportedMimeTypes(MediaSourceType::SUBTITLE), m_mimeTypes);
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsVideoMasterSuccess)
{
    bool isMaster{false};

    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallSuccess();

    EXPECT_CALL(*m_channelMock,
                CallMethod(methodMatcher("isVideoMaster"), m_controllerMock.get(), _, _, m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setIsVideoMasterResponse)));

    EXPECT_TRUE(m_sut->isVideoMaster(isMaster));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsVideoMastersDisconnected)
{
    bool isMaster{false};

    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallDisconnected();

    EXPECT_FALSE(m_sut->isVideoMaster(isMaster));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsVideoMasterDisconnectedReconnectChannel)
{
    bool isMaster{false};

    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallReconnected();

    EXPECT_CALL(*m_channelMock,
                CallMethod(methodMatcher("isVideoMaster"), m_controllerMock.get(), _, _, m_blockingClosureMock.get()))
        .WillOnce(WithArgs<3>(Invoke(this, &MediaPipelineCapabilitiesIpcTest::setIsVideoMasterResponse)));

    EXPECT_TRUE(m_sut->isVideoMaster(isMaster));
}

TEST_F(MediaPipelineCapabilitiesIpcTest, IsVideoMasterFailure)
{
    bool isMaster{false};

    createMediaPipelineCapabilitiesIpc();
    expectIpcApiCallFailure();

    EXPECT_CALL(*m_channelMock, CallMethod(methodMatcher("isVideoMaster"), _, _, _, _));

    EXPECT_FALSE(m_sut->isVideoMaster(isMaster));
}
