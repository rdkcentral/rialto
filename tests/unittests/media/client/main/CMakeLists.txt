#
# If not stated otherwise in this file or this component's LICENSE file the
# following copyright and licenses apply:
#
# Copyright 2022 Sky UK
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
# http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

add_gtests (
        RialtoClientUnitTests

        # MediaCapabilities tests
        ${CMAKE_CURRENT_SOURCE_DIR}/../ipc/ipcModuleBase/IpcModuleBase.cpp
        mediaCapabilities/MediaCapabilitiesTests.cpp

        # MediaPipeline tests
        mediaPipeline/base/MediaPipelineTestBase.cpp
        mediaPipeline/CreateTest.cpp
        mediaPipeline/VideoFrameCaptureTest.cpp
        mediaPipeline/AttachVideoFrameCaptureTest.cpp
        videoFrameCapture/CaptureCoreAcquireTest.cpp
        videoFrameCapture/CaptureCoreCacheTest.cpp
        videoFrameCapture/CaptureCoreLeaseTest.cpp
        videoFrameCapture/FrameLeaseTest.cpp
        videoFrameCapture/VideoFrameTest.cpp
        videoFrameCapture/EglLibraryTest.cpp
        videoFrameCapture/GlCaptureCapabilitiesTest.cpp
        videoFrameCapture/GlFrameImporterSupportTest.cpp
        videoFrameCapture/BuildEglAttributesTest.cpp
        videoFrameCapture/GlFrameImporterImportTest.cpp
        videoFrameCapture/GlFrameImporterCleanupTest.cpp
        mediaPipeline/SourceTest.cpp
        mediaPipeline/LoadTest.cpp
        mediaPipeline/CallbackTest.cpp
        mediaPipeline/SetVideoWindowTest.cpp
        mediaPipeline/DataTest.cpp
        mediaPipeline/PlayPauseTest.cpp
        mediaPipeline/SetPositionTest.cpp
        mediaPipeline/SetPlaybackRateTest.cpp
        mediaPipeline/GetPositionTest.cpp
        mediaPipeline/GetDurationTest.cpp
        mediaPipeline/SetImmediateOutputTest.cpp
        mediaPipeline/GetImmediateOutputTest.cpp
        mediaPipeline/SetReportDecodeErrorsTest.cpp
        mediaPipeline/GetQueuedFramesTest.cpp
        mediaPipeline/GetStatsTest.cpp
        mediaPipeline/SetMetricSubscriptionTest.cpp
        mediaPipeline/RenderFrameTest.cpp
        mediaPipeline/SetVolumeTest.cpp
        mediaPipeline/GetVolumeTest.cpp
        mediaPipeline/SetMuteTest.cpp
        mediaPipeline/GetMuteTest.cpp
        mediaPipeline/SetLowLatencyTest.cpp
        mediaPipeline/SetSyncTest.cpp
        mediaPipeline/GetSyncTest.cpp
        mediaPipeline/SetSyncOffTest.cpp
        mediaPipeline/SetStreamSyncModeTest.cpp
        mediaPipeline/GetStreamSyncModeTest.cpp
        mediaPipeline/FlushTest.cpp
        mediaPipeline/SetSourcePositionTest.cpp
        mediaPipeline/SetSubtitleOffsetTest.cpp
        mediaPipeline/MediaPipelineProxyTest.cpp
        mediaPipeline/ProcessAudioGapTest.cpp
        mediaPipeline/TextTrackIdentifierTest.cpp
        mediaPipeline/BufferingLimitTest.cpp
        mediaPipeline/UseBufferingTest.cpp

        # MediaPipelineCapabilities tests
        mediaPipelineCapabilities/MediaPipelineCapabilitiesTest.cpp

        # Control tests
        control/ControlTest.cpp
        control/ControlRegisterLogHandlerTest.cpp

        # MediaKeys tests
        mediaKeys/CreateTest.cpp
        mediaKeys/KeySessionTest.cpp
        mediaKeys/NetflixKeySessionTest.cpp

        # MediaKeysCapabilities tests
        mediaKeysCapabilities/CreateTest.cpp
        mediaKeysCapabilities/KeySystemsTest.cpp
        mediaKeysCapabilities/CertificateTest.cpp
        mediaKeysCapabilities/RobustnessTest.cpp

        # ClientController tests
        clientController/CreateTest.cpp
        clientController/MemoryManagementTest.cpp

        # WebAudioPlayer tests
        webAudioPlayer/base/WebAudioPlayerTestBase.cpp
        webAudioPlayer/CreateTest.cpp
        webAudioPlayer/CallbackTest.cpp
        webAudioPlayer/PlayPauseTest.cpp
        webAudioPlayer/SetVolumeTest.cpp
        webAudioPlayer/GetVolumeTest.cpp
        webAudioPlayer/SetEosTest.cpp
        webAudioPlayer/GetBufferDelayTest.cpp
        webAudioPlayer/GetDeviceInfoTest.cpp
        webAudioPlayer/GetBufferAvailableTest.cpp
        webAudioPlayer/WriteBufferTest.cpp
        webAudioPlayer/WebAudioPlayerProxyTest.cpp
        )

target_include_directories(
        RialtoClientUnitTests

        PRIVATE
        $<TARGET_PROPERTY:RialtoPlayerPublic,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoPlayerCommon,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoClientIpcImpl,INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoClientIpcImpl,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoClientCommon,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoCommon,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoClientMocks,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoUnittestCommonMocks,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoIpcMocks,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoPlayerCommonMocks,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoPlayerPublicMocks,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoPlayerPublicClientMocks,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoCommonMisc,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoTestCommonMatchers,INTERFACE_INCLUDE_DIRECTORIES>
        $<TARGET_PROPERTY:RialtoLogging,INTERFACE_INCLUDE_DIRECTORIES>

        mocks

        # Test Bases
        ${CMAKE_CURRENT_SOURCE_DIR}/../ipc/ipcModuleBase
        mediaPipeline/base
        webAudioPlayer/base
        )

target_link_libraries(
        RialtoClientUnitTests

        RialtoCommonMisc
        # # Link application source
        RialtoClient
        RialtoClientIpcImpl
        )

# EglLibraryTest loads the fake libEGL, and the fake capture HAL as a library without EGL entry points
target_link_libraries( RialtoClientUnitTests FakeEglControl )
add_dependencies( RialtoClientUnitTests fake_egl fake_capture_hal )
target_compile_definitions(
        RialtoClientUnitTests

        PRIVATE
        FAKE_EGL_PATH="$<TARGET_FILE:fake_egl>"
        FAKE_NOT_EGL_PATH="$<TARGET_FILE:fake_capture_hal>"
        )

# A Vulkan consumer compiles against IVideoFrameCapture.h whichever header comes first (needs Vulkan headers)
find_path(RIALTO_TEST_VULKAN_INCLUDE_DIR vulkan/vulkan.h)
if(RIALTO_TEST_VULKAN_INCLUDE_DIR)
    target_sources(
            RialtoClientUnitTests
            PRIVATE
            videoFrameCapture/VulkanApiBeforeTest.cpp
            videoFrameCapture/VulkanApiAfterTest.cpp
            videoFrameCapture/VulkanCaptureCapabilitiesTest.cpp
            videoFrameCapture/VulkanCaptureCreationTest.cpp
            videoFrameCapture/VulkanLibraryTest.cpp
            videoFrameCapture/VulkanFrameImporterTest.cpp
            videoFrameCapture/VulkanVideoFrameTest.cpp
            videoFrameCapture/VulkanCaptureTransferTest.cpp
            )
    target_include_directories(RialtoClientUnitTests PRIVATE ${RIALTO_TEST_VULKAN_INCLUDE_DIR})
    add_dependencies(RialtoClientUnitTests fake_vulkan)
    target_compile_definitions(RialtoClientUnitTests PRIVATE FAKE_VULKAN_PATH="$<TARGET_FILE:fake_vulkan>")
endif()
