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
/**
 * Describes how the adapter exposes the frame's graphics textures.
 */
enum class GraphicsTextureLayout
{
    RGBA,                /**< A single RGBA texture. */
    RGBA_SEPARATE_ALPHA  /**< RGBA colour data and alpha data are separate. */
};

/**
 * Vulkan capabilities available for video frame capture.
 */
struct VulkanVideoFrameCaptureCaps
{
    uint32_t maxConcurrentFrames;       /**< Maximum number of frames that can be held concurrently. */
    uint32_t maxResourcesPerFrame;      /**< Maximum number of Vulkan image resources in a frame. */
    uint32_t supportsProtectedContent;  /**< Non-zero if protected content is supported. */
    uint32_t supportsHdr;               /**< Non-zero if HDR content is supported. */
};

/**
 * Vulkan objects used to sample one imported image resource.
 */
struct VulkanImageResource
{
    VkImage image;                            /**< The imported image. */
    VkImageView imageView;                    /**< A view created with the conversion, for sampling. */
    VkSampler sampler;                        /**< The sampler to use with imageView. */
    VkSamplerYcbcrConversion ycbcrConversion; /**< The YCbCr conversion, or VK_NULL_HANDLE for RGB. */
};

/**
 * A video frame represented by Vulkan image resources.
 */
struct VulkanVideoFrame
{
    uint32_t frameIndex;                        /**< Index identifying this frame. */
    uint32_t numResources;                      /**< Number of image resources in this frame. */
    GraphicsTextureLayout layout;               /**< Layout of the frame's graphics textures. */
    int64_t presentationTimeStampNs;            /**< Presentation timestamp in nanoseconds. */
    uint32_t textureWidth;                      /**< Width of the backing texture in pixels. */
    uint32_t textureHeight;                     /**< Height of the backing texture in pixels. */
    uint32_t visibleWidth;                      /**< Width of the visible frame region in pixels. */
    uint32_t visibleHeight;                     /**< Height of the visible frame region in pixels. */
    int32_t imageFormat;                        /**< Vulkan format of the image resources. */
    int32_t imageLayout;                        /**< Vulkan layout of the image resources. */
    std::vector<VulkanImageResource> images;    /**< Imported images and objects used to sample them. */
};

/**
 * Provides access to captured video frames as Vulkan resources.
 */
class IVulkanVideoFrameAdapter
{
public:
    virtual ~IVulkanVideoFrameAdapter() = default;

    /**
     * Gets the Vulkan adapter's video frame capture capabilities.
     *
     * @param[out] out Receives the supported capabilities.
     * @return The result of the capability query.
     */
    virtual VideoFrameCaptureStatus getCapabilities(VulkanVideoFrameCaptureCaps &out) const = 0;

    /**
     * Acquires the currently selected video frame as Vulkan resources.
     *
     * @param[out] out Receives the frame on success.
     * @return The result of the acquisition.
     */
    virtual VideoFrameCaptureStatus acquireCurrentFrame(std::shared_ptr<VulkanVideoFrame> &out) = 0;
};

/**
 * Creates Vulkan adapters for Rialto video frame capture objects.
 */
class IVulkanVideoFrameAdapterFactory
{
public:
    virtual ~IVulkanVideoFrameAdapterFactory() = default;

    /**
     * @brief Creates a Vulkan Video Frame Adapter instance.
     *
     * @param[in] capture            Video frame capture object used to acquire source frames.
     * @param[in] physicalDevice     Vulkan physical device used for resource import.
     * @param[in] device             Vulkan device used to create frame resources.
     * @param[in] queue              Vulkan queue used by the adapter.
     * @param[in] queueFamilyIndex   Queue family index for queue.
     * @param[in] requiredImageLayout Image layout required for the imported images.
     *
     *
     * @return A Vulkan Video Frame Adapter object, or nullptr if unsupported or creation fails.
     */
    virtual std::shared_ptr<IVulkanVideoFrameAdapter> createAdapter(const std::shared_ptr<firebolt::rialto::IVideoFrameCapture> &capture,
                                                                    VkPhysicalDevice physicalDevice, VkDevice device,
                                                                    VkQueue queue, uint32_t queueFamilyIndex,
                                                                    int32_t requiredImageLayout) = 0;
};
} // namespace firebolt::rialto::adapters
#endif // FIREBOLT_RIALTO_ADAPTERS_IVULKAN_VIDEO_FRAME_ADAPTER_H_
