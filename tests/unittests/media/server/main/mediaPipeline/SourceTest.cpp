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

#include "MediaPipelineTestBase.h"
#include "VideoFrameCaptureServerInternalMock.h"

using ::testing::Ref;

class RialtoServerMediaPipelineSourceTest : public MediaPipelineTestBase
{
protected:
    int32_t m_id = 456;
    MediaSourceType m_type = MediaSourceType::AUDIO;
    const char *m_kMimeType = "video/mpeg";

    RialtoServerMediaPipelineSourceTest() { createMediaPipeline(); }

    ~RialtoServerMediaPipelineSourceTest() { destroyMediaPipeline(); }
};

/**
 * Test that AttachSource returns success if the gstreamer player API succeeds and sets the source id.
 */
TEST_F(RialtoServerMediaPipelineSourceTest, AttachSourceSuccess)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);

    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));

    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), true);
    EXPECT_NE(mediaSource->getId(), -1);
}

TEST_F(RialtoServerMediaPipelineSourceTest, DoesNotCreateCaptureForVideoSourceWithoutCaptureOptIn)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);

    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));

    ASSERT_TRUE(m_mediaPipeline->attachSource(mediaSource));
    EXPECT_EQ(m_mediaPipeline->getCapture(mediaSource->getId()), nullptr);
}

TEST_F(RialtoServerMediaPipelineSourceTest, PublishesCaptureOnlyAfterSynchronousVideoAttach)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> source =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    auto capture = std::make_shared<VideoFrameCaptureServerInternalMock>();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(source), testing::Eq(capture)))
        .WillOnce(Invoke(
            [&](const std::unique_ptr<IMediaPipeline::MediaSource> &attached,
                const std::shared_ptr<IVideoFrameCaptureServerInternal> &sidecar)
            {
                EXPECT_EQ(sidecar, capture);
                EXPECT_NE(attached->getId(), -1);
                EXPECT_EQ(m_mediaPipeline->getCapture(attached->getId()), nullptr);
            }));

    ASSERT_TRUE(m_mediaPipeline->attachSource(source, capture));
    EXPECT_EQ(m_mediaPipeline->getCapture(source->getId()), capture);
    EXPECT_EQ(m_mediaPipeline->getCapture(source->getId() + 1), nullptr);
}

TEST_F(RialtoServerMediaPipelineSourceTest, RejectsEnabledDuplicateWithoutChangingPlayerOrCapture)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> original =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    auto originalCapture = std::make_shared<VideoFrameCaptureServerInternalMock>();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(original), testing::Eq(originalCapture)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(original, originalCapture));
    const auto originalId = original->getId();

    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> duplicate =
        std::make_unique<IMediaPipeline::MediaSourceVideo>("video/h265");
    duplicate->setId(originalId);
    auto rejectedCapture = std::make_shared<StrictMock<VideoFrameCaptureServerInternalMock>>();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(duplicate))).Times(0);
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(duplicate), _)).Times(0);
    EXPECT_FALSE(m_mediaPipeline->attachSource(duplicate, rejectedCapture));
    EXPECT_EQ(duplicate->getId(), -1);
    EXPECT_EQ(original->getId(), originalId);
    EXPECT_EQ(m_mediaPipeline->getCapture(originalId), originalCapture);
}

TEST_F(RialtoServerMediaPipelineSourceTest, NewAttachmentDoesNotReuseRetiredCaptureAssociation)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> source =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    auto retiredCapture = std::make_shared<StrictMock<VideoFrameCaptureServerInternalMock>>();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(source), testing::Eq(retiredCapture)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(source, retiredCapture));
    const auto retiredId = source->getId();

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, removeSource(MediaSourceType::VIDEO));
    EXPECT_CALL(*retiredCapture, retire()).Times(1);
    ASSERT_TRUE(m_mediaPipeline->removeSource(retiredId));

    mainThreadWillEnqueueTaskAndWait();
    auto newCapture = std::make_shared<VideoFrameCaptureServerInternalMock>();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(source), testing::Eq(newCapture)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(source, newCapture));
    EXPECT_NE(source->getId(), retiredId);
    EXPECT_EQ(m_mediaPipeline->getCapture(retiredId), nullptr);
    EXPECT_EQ(m_mediaPipeline->getCapture(source->getId()), newCapture);
}

TEST_F(RialtoServerMediaPipelineSourceTest, FailedCaptureAttachDoesNotPublishAssociation)
{
    std::unique_ptr<IMediaPipeline::MediaSource> source =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    auto capture = std::make_shared<StrictMock<VideoFrameCaptureServerInternalMock>>();
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_FALSE(m_mediaPipeline->attachSource(source, capture));
    EXPECT_EQ(source->getId(), -1);
    EXPECT_EQ(m_mediaPipeline->getCapture(source->getId()), nullptr);

    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    source = std::make_unique<IMediaPipeline::MediaSourceAudio>("audio/mp4");
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(source))).Times(0);
    EXPECT_FALSE(m_mediaPipeline->attachSource(source, capture));
    EXPECT_EQ(source->getId(), -1);
    EXPECT_EQ(m_mediaPipeline->getCapture(source->getId()), nullptr);
}

TEST_F(RialtoServerMediaPipelineSourceTest, FailedCaptureAttachCanRetryWithoutProvisionalAssociation)
{
    std::unique_ptr<IMediaPipeline::MediaSource> source =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    auto capture = std::make_shared<VideoFrameCaptureServerInternalMock>();
    source->setId(42);
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_FALSE(m_mediaPipeline->attachSource(source, capture));
    EXPECT_EQ(source->getId(), -1);
    EXPECT_EQ(m_mediaPipeline->getCapture(42), nullptr);

    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(source), testing::Eq(capture)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(source, capture));
    EXPECT_NE(source->getId(), -1);
    EXPECT_EQ(m_mediaPipeline->getCapture(source->getId()), capture);
}

/**
 * Test attach audio source with a specific configuration.
 */
TEST_F(RialtoServerMediaPipelineSourceTest, AttachAudioSourceWitSpecificConfiguration)
{
    AudioConfig audioConfig{6, 48000, {1, 2, 3}};
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType, true, audioConfig);

    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));

    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), true);
    EXPECT_NE(mediaSource->getId(), -1);
}

/**
 * Test that AttachSource fails if load has not been called (no gstreamer player).
 */
TEST_F(RialtoServerMediaPipelineSourceTest, NoGstPlayerFailure)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), false);
    EXPECT_EQ(mediaSource->getId(), -1);
}

/**
 * Test that RemoveSource returns success if the gstreamer player API succeeds.
 */
TEST_F(RialtoServerMediaPipelineSourceTest, RemoveSourceSuccess)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);

    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), true);
    std::int32_t sourceId{mediaSource->getId()};

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, removeSource(MediaSourceType::AUDIO));
    EXPECT_EQ(m_mediaPipeline->removeSource(sourceId), true);
}

/**
 * Test that RemoveSource fails if load has not been called (no gstreamer player).
 */
TEST_F(RialtoServerMediaPipelineSourceTest, RemoveSourceNoGstPlayerFailure)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_EQ(m_mediaPipeline->removeSource(m_id), false);
}

/**
 * Test that RemoveSource fails if source is not present.
 */
TEST_F(RialtoServerMediaPipelineSourceTest, RemoveSourceNoSourcePresent)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_FALSE(m_mediaPipeline->removeSource(m_id));
}

TEST_F(RialtoServerMediaPipelineSourceTest, RegistersAndLooksUpCaptureOnlyForAttachedVideoSource)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(mediaSource));

    auto capture = std::make_shared<VideoFrameCaptureServerInternalMock>();
    EXPECT_TRUE(m_mediaPipeline->registerCapture(mediaSource->getId(), capture));
    EXPECT_EQ(m_mediaPipeline->getCapture(mediaSource->getId()), capture);
    EXPECT_EQ(m_mediaPipeline->getCapture(mediaSource->getId() + 1), nullptr);
    EXPECT_FALSE(m_mediaPipeline->registerCapture(-1, capture));
}

TEST_F(RialtoServerMediaPipelineSourceTest, DoesNotRegisterCaptureForAudioSource)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(mediaSource));

    auto capture = std::make_shared<VideoFrameCaptureServerInternalMock>();
    EXPECT_FALSE(m_mediaPipeline->registerCapture(mediaSource->getId(), capture));
    EXPECT_EQ(m_mediaPipeline->getCapture(mediaSource->getId()), nullptr);
}

TEST_F(RialtoServerMediaPipelineSourceTest, RemovesAndRetiresCaptureWithSource)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(mediaSource));

    auto capture = std::make_shared<::testing::StrictMock<VideoFrameCaptureServerInternalMock>>();
    ASSERT_TRUE(m_mediaPipeline->registerCapture(mediaSource->getId(), capture));

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, removeSource(MediaSourceType::VIDEO));
    EXPECT_CALL(*capture, retire());
    EXPECT_TRUE(m_mediaPipeline->removeSource(mediaSource->getId()));
    EXPECT_EQ(m_mediaPipeline->getCapture(mediaSource->getId()), nullptr);
}

TEST_F(RialtoServerMediaPipelineSourceTest, CapturesAreIsolatedBetweenPipelines)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceVideo>(m_kMimeType);
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    ASSERT_TRUE(m_mediaPipeline->attachSource(mediaSource));

    auto firstCapture = std::make_shared<VideoFrameCaptureServerInternalMock>();
    ASSERT_TRUE(m_mediaPipeline->registerCapture(mediaSource->getId(), firstCapture));

    auto secondClient = std::make_shared<StrictMock<MediaPipelineClientMock>>();
    auto secondGstFactory = std::make_shared<StrictMock<GstGenericPlayerFactoryMock>>();
    auto secondShm = std::make_shared<StrictMock<SharedMemoryBufferMock>>();
    auto secondMainThreadFactory = std::make_shared<StrictMock<MainThreadFactoryMock>>();
    auto secondMainThread = std::make_shared<StrictMock<MainThreadMock>>();
    auto secondTimerFactory = std::make_shared<StrictMock<TimerFactoryMock>>();
    auto secondDataReaderFactory = std::make_unique<StrictMock<DataReaderFactoryMock>>();
    auto secondActiveRequests = std::make_unique<StrictMock<ActiveRequestsMock>>();
    StrictMock<DecryptionServiceMock> secondDecryptionService;
    constexpr int kSecondClientId{6};

    EXPECT_CALL(*secondMainThreadFactory, getMainThread()).WillOnce(Return(secondMainThread));
    EXPECT_CALL(*secondMainThread, registerClient()).WillOnce(Return(kSecondClientId));
    EXPECT_CALL(*secondMainThread, enqueueTaskAndWait(kSecondClientId, _))
        .Times(2)
        .WillRepeatedly(Invoke([](uint32_t, IMainThread::Task task) { task(); }));
    EXPECT_CALL(*secondShm, mapPartition(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, 2)).WillOnce(Return(true));
    EXPECT_CALL(*secondShm, unmapPartition(ISharedMemoryBuffer::MediaPlaybackType::GENERIC, 2)).WillOnce(Return(true));
    EXPECT_CALL(*secondMainThread, unregisterClient(kSecondClientId));

    {
        MediaPipelineServerInternal secondPipeline(secondClient, m_videoReq, secondGstFactory, 2, secondShm,
                                                   secondMainThreadFactory, secondTimerFactory,
                                                   std::move(secondDataReaderFactory), std::move(secondActiveRequests),
                                                   secondDecryptionService);
        EXPECT_EQ(secondPipeline.getCapture(mediaSource->getId()), nullptr);
        EXPECT_EQ(m_mediaPipeline->getCapture(mediaSource->getId()), firstCapture);
    }
}

/**
 * Test that after attaching, removing and attaching the same MediaSourceType, new sourceId is generated
 */
TEST_F(RialtoServerMediaPipelineSourceTest, AttachRemoveAttachSourceDifferentId)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);

    loadGstPlayer();

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), true);
    std::int32_t firstSourceId{mediaSource->getId()};

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, removeSource(MediaSourceType::AUDIO));
    EXPECT_EQ(m_mediaPipeline->removeSource(firstSourceId), true);

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), true);

    EXPECT_NE(mediaSource->getId(), firstSourceId);
}

/**
 * Test that attachSource fails when the same source type is attached for a second time
 */
TEST_F(RialtoServerMediaPipelineSourceTest, UpdateSourceIdNotChanged)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);

    loadGstPlayer();

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), true);

    mediaSource->setId(-1);

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_CALL(*m_gstPlayerMock, attachSource(Ref(mediaSource)));
    EXPECT_EQ(m_mediaPipeline->attachSource(mediaSource), false);
}

/**
 * Test that AllSourcesAttached returns success if the gstreamer player API succeeds.
 */
TEST_F(RialtoServerMediaPipelineSourceTest, AllSourcesAttachedSuccess)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_CALL(*m_gstPlayerMock, allSourcesAttached());
    EXPECT_EQ(m_mediaPipeline->allSourcesAttached(), true);
}

/**
 * Test that AllSourcesAttached fails if there is no gstreamer player.
 */
TEST_F(RialtoServerMediaPipelineSourceTest, AllSourcesAttachedNoGstPlayerFailure)
{
    mainThreadWillEnqueueTaskAndWait();
    EXPECT_EQ(m_mediaPipeline->allSourcesAttached(), false);
}

/**
 * Test that AllSourcesAttached fails if called for a second time
 */
TEST_F(RialtoServerMediaPipelineSourceTest, AllSourcesAttachedCalledTwiceFailure)
{
    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_CALL(*m_gstPlayerMock, allSourcesAttached());
    EXPECT_EQ(m_mediaPipeline->allSourcesAttached(), true);

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_EQ(m_mediaPipeline->allSourcesAttached(), false);
}

/**
 * Test that SwitchSource returns success if the gstreamer player API succeeds and sets the source id.
 */
TEST_F(RialtoServerMediaPipelineSourceTest, SwitchSourceSuccess)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);

    loadGstPlayer();
    mainThreadWillEnqueueTaskAndWait();

    EXPECT_CALL(*m_gstPlayerMock, switchSource(Ref(mediaSource)));

    EXPECT_EQ(m_mediaPipeline->switchSource(mediaSource), true);
}

/**
 * Test that SwitchSource fails if load has not been called (no gstreamer player).
 */
TEST_F(RialtoServerMediaPipelineSourceTest, SwitchSourceNoGstPlayerFailure)
{
    std::unique_ptr<IMediaPipeline::MediaSource> mediaSource =
        std::make_unique<IMediaPipeline::MediaSourceAudio>(m_kMimeType);

    mainThreadWillEnqueueTaskAndWait();
    EXPECT_EQ(m_mediaPipeline->switchSource(mediaSource), false);
}
