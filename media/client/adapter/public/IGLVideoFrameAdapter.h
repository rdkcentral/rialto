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

#ifndef FIREBOLT_RIALTO_ADAPTERS_IGL_VIDEO_FRAME_ADAPTER_H_
#define FIREBOLT_RIALTO_ADAPTERS_IGL_VIDEO_FRAME_ADAPTER_H_

#include "AdapterCommon.h"
#include "IVideoFrameCapture.h"
#include <memory>
#include <vector>

/** Opaque EGL display handle, matching <EGL/egl.h> where EGLDisplay is void *. */
using EGLDisplay = void *;
/** Opaque EGL context handle, matching <EGL/egl.h> where EGLContext is void *. */
using EGLContext = void *;

namespace firebolt::rialto::adapters
{

struct GLVideoFrameCaptureCaps
{
    uint32_t maxConcurrentFrames;
    uint32_t maxResourcesPerFrame;
    uint32_t supportsProtectedContent;
    uint32_t supportsHdr;
};

struct GLVideoFrame
{
    std::shared_ptr<IVideoFrame> rawFrame; // keeps the capture slot leased until the last GLVideoFrame is gone
    uint32_t frameIndex;
    uint32_t numResources;
    GraphicsTextureLayout layout;
    int64_t presentationTimeStampNs;
    uint32_t textureWidth;
    uint32_t textureHeight;
    uint32_t visibleWidth;
    uint32_t visibleHeight;
    uint32_t textureTarget;
    std::vector<uint32_t> textureIds;
};

class IGLVideoFrameAdapter
{
public:
    virtual ~IGLVideoFrameAdapter() = default;
    virtual VideoFrameCaptureStatus getCapabilities(GLVideoFrameCaptureCaps &caps) const = 0;
    virtual VideoFrameCaptureStatus acquireCurrentFrame(std::shared_ptr<GLVideoFrame> &frame) = 0;
};

class IGLVideoFrameAdapterFactory
{
public:
    static std::shared_ptr<IGLVideoFrameAdapterFactory> create();

    /**
     * @brief Creates a GL Video Frame Adapter instance.
     *
     * @param[in] capture    Video frame capture object used to acquire raw frames from Rialto Server.
     * @param[in] eglDisplay EGL display used to import and manage frame resources.
     * @param[in] eglContext EGL context/share group used for GL resources.
     *
     * @return A GL Video Frame Adapter object, or nullptr if unsupported or creation fails.
     */
    virtual std::shared_ptr<IGLVideoFrameAdapter> createAdapter(const std::shared_ptr<IVideoFrameCapture> &capture,
                                                                EGLDisplay display, EGLContext context) = 0;
};
} // namespace firebolt::rialto::adapters

#endif // FIREBOLT_RIALTO_ADAPTERS_IGL_VIDEO_FRAME_ADAPTER_H_
