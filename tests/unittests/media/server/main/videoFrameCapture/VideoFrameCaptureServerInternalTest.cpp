/*
 * If not stated otherwise in this file or this component's LICENSE file the
 * following copyright and licenses apply:
 *
 * Copyright 2026 Sky UK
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

#include "VideoFrameCaptureServerInternal.h"
#include "MainThreadFactoryMock.h"
#include "MainThreadMock.h"
#include "VideoFrameCaptureServerInternalMock.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>
#include <vector>

using firebolt::rialto::capture::CaptureStatus;
using firebolt::rialto::capture::ICaptureSession;
using firebolt::rialto::server::IMainThread;
using firebolt::rialto::server::VideoFrameCaptureServerInternal;
using firebolt::rialto::server::mock::MainThreadFactoryMock;
using firebolt::rialto::server::mock::MainThreadMock;
using firebolt::rialto::wrappers::CaptureSessionPtr;
using ::testing::_;
using ::testing::Invoke;
using ::testing::Return;

TEST(VideoFrameCaptureServerInternalFactoryTest, CreatesFactoryWithoutLoadingCaptureHal)
{
    const auto factory = firebolt::rialto::server::IVideoFrameCaptureServerInternalFactory::createFactory();
    ASSERT_NE(factory, nullptr);
    EXPECT_NE(std::dynamic_pointer_cast<firebolt::rialto::server::VideoFrameCaptureServerInternalFactory>(factory),
              nullptr);

    testing::StrictMock<firebolt::rialto::server::VideoFrameCaptureServerInternalFactoryMock> mockFactory;
    const firebolt::rialto::server::IVideoFrameCaptureServerInternalFactory &injectedFactory = mockFactory;
    auto capture = std::make_shared<firebolt::rialto::server::VideoFrameCaptureServerInternalMock>();
    EXPECT_CALL(mockFactory, createVideoFrameCapture()).WillOnce(Return(capture));
    EXPECT_EQ(injectedFactory.createVideoFrameCapture(), capture);
}

namespace
{
constexpr int32_t kClientId{17};

class CaptureSessionStub : public ICaptureSession
{
public:
    explicit CaptureSessionStub(CaptureStatus capabilitiesStatus = CaptureStatus::OK,
                                firebolt::rialto::capture::CaptureCapabilities capabilities = {},
                                bool *mainThreadTask = nullptr)
        : m_capabilitiesStatus{capabilitiesStatus}, m_capabilities{capabilities}, m_mainThreadTask{mainThreadTask}
    {
    }

    CaptureStatus getCapabilities(firebolt::rialto::capture::CaptureCapabilities &out) const override
    {
        m_getCapabilitiesCalled = true;
        m_getCapabilitiesRanInMainThreadTask = m_mainThreadTask && *m_mainThreadTask;
        if (m_capabilitiesStatus == CaptureStatus::OK)
        {
            out = m_capabilities;
        }
        return m_capabilitiesStatus;
    }
    CaptureStatus createPool(uint32_t, firebolt::rialto::capture::CapturePool &) override { return CaptureStatus::OK; }
    CaptureStatus acquireCurrentFrame(firebolt::rialto::capture::CapturedFrame &) override { return CaptureStatus::OK; }
    CaptureStatus releaseFrame(firebolt::rialto::capture::CapturedFrame &) override { return CaptureStatus::OK; }

    bool &getCapabilitiesCalled() const { return m_getCapabilitiesCalled; }
    bool &getCapabilitiesRanInMainThreadTask() const { return m_getCapabilitiesRanInMainThreadTask; }

private:
    mutable bool m_getCapabilitiesCalled{false};
    mutable bool m_getCapabilitiesRanInMainThreadTask{false};
    CaptureStatus m_capabilitiesStatus;
    firebolt::rialto::capture::CaptureCapabilities m_capabilities;
    bool *m_mainThreadTask;
};

class VideoFrameStub : public firebolt::rialto::IVideoFrame
{
public:
    std::uint32_t getSlotIndex() const override { return 0; }
    std::int64_t getPresentationTimeNs() const override { return 0; }
    firebolt::rialto::Size getBackingSize() const override { return {}; }
    firebolt::rialto::Rectangle getVisibleRegion() const override { return {}; }
    std::uint32_t getDrmFormat() const override { return 0; }
    std::uint64_t getDrmModifier() const override { return 0; }
    firebolt::rialto::VideoFrameColourDescription getColourDescription() const override { return {}; }
    const std::vector<firebolt::rialto::DmaBufObject> &getObjects() const override { return m_objects; }
    const std::vector<firebolt::rialto::VideoFramePlane> &getPlanes() const override { return m_planes; }
    bool areDmaBufObjectsFlushed() const override { return false; }

private:
    std::vector<firebolt::rialto::DmaBufObject> m_objects;
    std::vector<firebolt::rialto::VideoFramePlane> m_planes;
};

CaptureSessionPtr makeCaptureSession()
{
    return CaptureSessionPtr{new CaptureSessionStub, [](ICaptureSession *session) { delete session; }};
}

CaptureSessionPtr makeCaptureSession(CaptureStatus capabilitiesStatus,
                                     firebolt::rialto::capture::CaptureCapabilities capabilities,
                                     bool *&getCapabilitiesCalled, bool *mainThreadTask = nullptr,
                                     bool **getCapabilitiesRanInMainThreadTask = nullptr)
{
    auto *session = new CaptureSessionStub{capabilitiesStatus, capabilities, mainThreadTask};
    getCapabilitiesCalled = &session->getCapabilitiesCalled();
    if (getCapabilitiesRanInMainThreadTask)
    {
        *getCapabilitiesRanInMainThreadTask = &session->getCapabilitiesRanInMainThreadTask();
    }
    return CaptureSessionPtr{session, [](ICaptureSession *toDelete) { delete toDelete; }};
}
} // namespace

TEST(VideoFrameCaptureServerInternalTest, ThrowsWhenMainThreadIsUnavailable)
{
    auto mainThreadFactory = std::make_shared<MainThreadFactoryMock>();
    EXPECT_CALL(*mainThreadFactory, getMainThread()).WillOnce(Return(std::shared_ptr<IMainThread>{}));

    EXPECT_THROW(VideoFrameCaptureServerInternal(makeCaptureSession(), mainThreadFactory), std::runtime_error);
}

TEST(VideoFrameCaptureServerInternalTest, RegistersAndUnregistersMainThreadClientInTasks)
{
    auto mainThread = std::make_shared<MainThreadMock>();
    auto mainThreadFactory = std::make_shared<MainThreadFactoryMock>();
    EXPECT_CALL(*mainThreadFactory, getMainThread()).WillOnce(Return(mainThread));
    EXPECT_CALL(*mainThread, registerClient()).WillOnce(Return(kClientId));
    EXPECT_CALL(*mainThread, enqueueTaskAndWait(kClientId, _))
        .Times(2)
        .WillRepeatedly(Invoke([](uint32_t, const IMainThread::Task &task) { task(); }));
    EXPECT_CALL(*mainThread, unregisterClient(kClientId));

    {
        VideoFrameCaptureServerInternal capture(makeCaptureSession(), mainThreadFactory);
        EXPECT_NE(capture.getCaptureSession(), nullptr);
    }
}

TEST(VideoFrameCaptureServerInternalTest, MapsEveryCaptureStatusExplicitly)
{
    using firebolt::rialto::VideoFrameCaptureStatus;
    const std::vector<std::pair<CaptureStatus, VideoFrameCaptureStatus>>
        mappings{{CaptureStatus::OK, VideoFrameCaptureStatus::OK},
                 {CaptureStatus::NO_NEW_FRAME, VideoFrameCaptureStatus::NO_NEW_FRAME},
                 {CaptureStatus::UNSUPPORTED, VideoFrameCaptureStatus::UNSUPPORTED},
                 {CaptureStatus::INVALID_ARGUMENT, VideoFrameCaptureStatus::INVALID_ARGUMENT},
                 {CaptureStatus::NO_RESOURCES, VideoFrameCaptureStatus::NO_RESOURCES},
                 {CaptureStatus::NO_FRAME, VideoFrameCaptureStatus::NO_FRAME},
                 {CaptureStatus::FATAL_ERROR, VideoFrameCaptureStatus::FATAL_ERROR},
                 {CaptureStatus::CAPABILITIES_NOT_AVAILABLE_YET, VideoFrameCaptureStatus::SESSION_NOT_READY}};

    for (const auto &[captureStatus, expected] : mappings)
    {
        EXPECT_EQ(VideoFrameCaptureServerInternal::mapCaptureStatus(captureStatus), expected);
    }
    EXPECT_EQ(VideoFrameCaptureServerInternal::mapCaptureStatus(static_cast<CaptureStatus>(0xffffffff)),
              VideoFrameCaptureStatus::FATAL_ERROR);
}

TEST(VideoFrameCaptureServerInternalTest, FailureDoesNotChangeOutputs)
{
    auto mainThread = std::make_shared<MainThreadMock>();
    auto mainThreadFactory = std::make_shared<MainThreadFactoryMock>();
    EXPECT_CALL(*mainThreadFactory, getMainThread()).WillOnce(Return(mainThread));
    EXPECT_CALL(*mainThread, registerClient()).WillOnce(Return(kClientId));
    EXPECT_CALL(*mainThread, enqueueTaskAndWait(kClientId, _))
        .Times(3)
        .WillRepeatedly(Invoke([](uint32_t, const IMainThread::Task &task) { task(); }));
    EXPECT_CALL(*mainThread, unregisterClient(kClientId));

    VideoFrameCaptureServerInternal capture(makeCaptureSession(), mainThreadFactory);
    firebolt::rialto::VideoFrameCaptureCaps capabilities{99, 100, {640, 360}, 2, 4, 3};
    const auto originalCapabilities = capabilities;
    EXPECT_NE(capture.getCapabilities(capabilities), firebolt::rialto::VideoFrameCaptureStatus::OK);
    EXPECT_EQ(capabilities.drmFormat, originalCapabilities.drmFormat);
    EXPECT_EQ(capabilities.drmModifier, originalCapabilities.drmModifier);
    EXPECT_EQ(capabilities.admittedSlots, originalCapabilities.admittedSlots);

    auto frame = std::shared_ptr<firebolt::rialto::IVideoFrame>{std::make_shared<VideoFrameStub>()};
    const auto originalFrame = frame;
    EXPECT_NE(capture.acquireCurrentFrame(frame), firebolt::rialto::VideoFrameCaptureStatus::OK);
    EXPECT_EQ(frame, originalFrame);
}

TEST(VideoFrameCaptureServerInternalTest, ReturnsSessionNotReadyBeforePoolAdmissionWithoutCallingHal)
{
    auto mainThread = std::make_shared<MainThreadMock>();
    auto mainThreadFactory = std::make_shared<MainThreadFactoryMock>();
    EXPECT_CALL(*mainThreadFactory, getMainThread()).WillOnce(Return(mainThread));
    EXPECT_CALL(*mainThread, registerClient()).WillOnce(Return(kClientId));
    EXPECT_CALL(*mainThread, enqueueTaskAndWait(kClientId, _))
        .Times(2)
        .WillRepeatedly(Invoke([](uint32_t, const IMainThread::Task &task) { task(); }));
    EXPECT_CALL(*mainThread, unregisterClient(kClientId));

    bool *halCalled{nullptr};
    firebolt::rialto::capture::CaptureCapabilities
        halCapabilities{sizeof(firebolt::rialto::capture::CaptureCapabilities), 7, 11, {3840, 2160}, 2, 4};
    VideoFrameCaptureServerInternal capture(makeCaptureSession(CaptureStatus::OK, halCapabilities, halCalled),
                                            mainThreadFactory);
    firebolt::rialto::VideoFrameCaptureCaps out{99, 100, {640, 360}, 2, 4, 3};
    const auto original = out;

    EXPECT_EQ(capture.getCapabilities(out), firebolt::rialto::VideoFrameCaptureStatus::SESSION_NOT_READY);
    EXPECT_FALSE(*halCalled);
    EXPECT_EQ(out.drmFormat, original.drmFormat);
    EXPECT_EQ(out.drmModifier, original.drmModifier);
    EXPECT_EQ(out.admittedSlots, original.admittedSlots);
}

TEST(VideoFrameCaptureServerInternalTest, ReturnsMappedCapabilitiesAfterAdmission)
{
    auto mainThread = std::make_shared<MainThreadMock>();
    auto mainThreadFactory = std::make_shared<MainThreadFactoryMock>();
    EXPECT_CALL(*mainThreadFactory, getMainThread()).WillOnce(Return(mainThread));
    EXPECT_CALL(*mainThread, registerClient()).WillOnce(Return(kClientId));
    bool inMainThreadTask{false};
    EXPECT_CALL(*mainThread, enqueueTaskAndWait(kClientId, _))
        .Times(3)
        .WillRepeatedly(Invoke(
            [&inMainThreadTask](uint32_t, const IMainThread::Task &task)
            {
                inMainThreadTask = true;
                task();
                inMainThreadTask = false;
            }));
    EXPECT_CALL(*mainThread, unregisterClient(kClientId));

    bool *halCalled{nullptr};
    bool *halRanInMainThreadTask{nullptr};
    firebolt::rialto::capture::CaptureCapabilities
        halCapabilities{sizeof(firebolt::rialto::capture::CaptureCapabilities), 7, 11, {3840, 2160}, 2, 4};
    VideoFrameCaptureServerInternal capture(makeCaptureSession(CaptureStatus::OK, halCapabilities, halCalled,
                                                               &inMainThreadTask, &halRanInMainThreadTask),
                                            mainThreadFactory);
    EXPECT_TRUE(capture.createPool());
    EXPECT_TRUE(*halCalled);
    EXPECT_TRUE(*halRanInMainThreadTask);

    firebolt::rialto::VideoFrameCaptureCaps out{};
    EXPECT_EQ(capture.getCapabilities(out), firebolt::rialto::VideoFrameCaptureStatus::OK);
    EXPECT_EQ(out.drmFormat, halCapabilities.drmFormat);
    EXPECT_EQ(out.drmModifier, halCapabilities.drmModifier);
    EXPECT_EQ(out.maximumContentSize.width, static_cast<int32_t>(halCapabilities.maximumContentSize.width));
    EXPECT_EQ(out.maximumContentSize.height, static_cast<int32_t>(halCapabilities.maximumContentSize.height));
    EXPECT_EQ(out.minimumSlots, halCapabilities.minimumSlots);
    EXPECT_EQ(out.maximumSlots, halCapabilities.maximumSlots);
    EXPECT_EQ(out.admittedSlots, halCapabilities.minimumSlots);
    EXPECT_FALSE(inMainThreadTask);
}

TEST(VideoFrameCaptureServerInternalTest, FailedAdmissionLeavesOutputsUnchanged)
{
    auto mainThread = std::make_shared<MainThreadMock>();
    auto mainThreadFactory = std::make_shared<MainThreadFactoryMock>();
    EXPECT_CALL(*mainThreadFactory, getMainThread()).WillOnce(Return(mainThread));
    EXPECT_CALL(*mainThread, registerClient()).WillOnce(Return(kClientId));
    EXPECT_CALL(*mainThread, enqueueTaskAndWait(kClientId, _))
        .Times(3)
        .WillRepeatedly(Invoke([](uint32_t, const IMainThread::Task &task) { task(); }));
    EXPECT_CALL(*mainThread, unregisterClient(kClientId));

    bool *halCalled{nullptr};
    VideoFrameCaptureServerInternal capture(makeCaptureSession(CaptureStatus::CAPABILITIES_NOT_AVAILABLE_YET, {},
                                                               halCalled),
                                            mainThreadFactory);
    firebolt::rialto::VideoFrameCaptureCaps out{99, 100, {640, 360}, 2, 4, 3};
    const auto original = out;

    EXPECT_FALSE(capture.createPool());
    EXPECT_EQ(capture.getCapabilities(out), firebolt::rialto::VideoFrameCaptureStatus::SESSION_NOT_READY);
    EXPECT_TRUE(*halCalled);
    EXPECT_EQ(out.drmFormat, original.drmFormat);
    EXPECT_EQ(out.admittedSlots, original.admittedSlots);
}
