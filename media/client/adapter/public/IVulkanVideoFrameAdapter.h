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

#ifndef FIREBOLT_RIALTO_ADAPTERS_IVULKAN_VIDEO_FRAME_ADAPTER_H_
#define FIREBOLT_RIALTO_ADAPTERS_IVULKAN_VIDEO_FRAME_ADAPTER_H_

#include "IVideoFrameCapture.h"
#include <memory>
#include <stdint.h>
#include <vector>
#include <vulkan/vulkan.h>

typedef struct VkPhysicalDevice_T *VkPhysicalDevice;
typedef struct VkDevice_T *VkDevice;
typedef struct VkQueue_T *VkQueue;
#if defined(__LP64__) || defined(_WIN64) || (defined(__x86_64__) && !defined(__ILP32__)) || defined(_M_X64) ||         \
    defined(__ia64) || defined(_M_IA64) || defined(__aarch64__) || defined(__powerpc64__) ||                           \
    (defined(__riscv) && __riscv_xlen == 64)
typedef struct VkImage_T *VkImage;
typedef struct VkImageView_T *VkImageView;
typedef struct VkSampler_T *VkSampler;
typedef struct VkSamplerYcbcrConversion_T *VkSamplerYcbcrConversion;
#else
typedef uint64_t VkImage;
typedef uint64_t VkImageView;
typedef uint64_t VkSampler;
typedef uint64_t VkSamplerYcbcrConversion;
#endif

namespace firebolt::rialto::adapters
{

struct VulkanVideoFrameCaptureCaps
{
    /** Common capture capabilities and limits. */
    VideoFrameCaptureCaps common;
    /** Vulkan formats supported by this capture implementation, as VkFormat values. */
    std::vector<int32_t> supportedFormats;
};

struct VulkanImageResource
{
    VkImage image;                            /**< The imported image. */
    VkImageView imageView;                    /**< A view created with the conversion, for sampling. */
    VkSampler sampler;                        /**< The sampler to use with imageView. */
    VkSamplerYcbcrConversion ycbcrConversion; /**< The YCbCr conversion, or VK_NULL_HANDLE for RGB. */
};

class IVulkanVideoFrame : public IVideoFrame
{
public:
    /** Returns the image format, a VkFormat value. */
    virtual int32_t imageFormat() const = 0;
    /** Returns the layout the images are in, a VkImageLayout value: requiredImageLayout from creation. */
    virtual int32_t imageLayout() const = 0;
    /** Returns this frame's images. In V1.1 there is one, and layout() is RGBA. */
    virtual const std::vector<VulkanImageResource> &images() const = 0;
};

class IVulkanVideoFrameAdapter
{
public:
    virtual ~IVulkanVideoFrameAdapter() = default;

    virtual VideoFrameCaptureStatus getCapabilities(VulkanVideoFrameCaptureCaps &out) const = 0;

    virtual VideoFrameCaptureStatus acquireCurrentFrame(std::shared_ptr<IVulkanVideoFrame> &out) = 0;
};

class IVulkanVideoFrameAdapterFactory
{
public:
    virtual ~IVulkanVideoFrameAdapterFactory() = default;

    virtual std::shared_ptr<IVulkanVideoFrameAdapter> createAdapter(const std::shared_ptr<IVideoFrameCapture> &capture,
                                                                    VkPhysicalDevice physicalDevice, VkDevice device,
                                                                    VkQueue queue, uint32_t queueFamilyIndex,
                                                                    int32_t requiredImageLayout) = 0;
};
} // namespace firebolt::rialto::adapters
#endif // FIREBOLT_RIALTO_ADAPTERS_IVULKAN_VIDEO_FRAME_ADAPTER_H_
