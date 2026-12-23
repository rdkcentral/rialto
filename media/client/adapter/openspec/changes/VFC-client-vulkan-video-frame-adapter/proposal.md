# Proposal: Video Frame Capture - client Vulkan adapter

## Why

Applications that render with Vulkan need a way to import Rialto's raw captured video frames as Vulkan images and sampling resources. The public raw capture and Vulkan adapter interfaces define the input and output contracts, but the Vulkan adapter implementation is needed to validate and import the DMA-BUF frame data, provide usable image resources in the requested layout, and keep both the capture slot and Vulkan resources alive while the application uses the returned frame.

## What Changes

- Implement `IVulkanVideoFrameAdapterFactory` and `IVulkanVideoFrameAdapter` using the Vulkan physical device, device, queue, queue family, and required image layout supplied by the application.
- Add `static std::shared_ptr<IVulkanVideoFrameAdapterFactory> create()` to `IVulkanVideoFrameAdapterFactory`, declared in this public header and implemented by the R13 adapter library, matching `IGLVideoFrameAdapterFactory::create()`. The factory does not own the Vulkan handles passed to `createAdapter()`.
- Add `std::shared_ptr<detail::VulkanVideoFrameResourceOwner> resourceOwner` after `rawFrame` in `VulkanVideoFrame`, with `detail::VulkanVideoFrameResourceOwner` forward-declared in the adapter header and defined privately by the implementation. It owns every Vulkan object exposed by that frame: imported images and memory, image views, samplers, YCbCr conversions, and any adapter-created readiness semaphore. Copies of `VulkanVideoFrame` share the owner; public Vulkan handles are borrowed and must not be destroyed by the application. The member order ensures owner teardown is initiated before the raw frame drops its capture lease.
- Keep both the raw `IVideoFrame` and the graphics resource owner in every returned frame. The raw frame retains its capture lease and original DMA-BUF descriptors; the Vulkan owner retains imported resources. The adapter borrows original descriptors and must not close them.
- Import only declared DRM configurations. R13 platform integration and test evidence must list each supported DRM fourcc, modifier, plane order/layout, plane-to-DMA-BUF-object mapping (shared, separate, or mixed), Vulkan format, modifier plane binding, and required device features/extensions. Do not treat all DMA-BUF formats as supported or infer Vulkan plane counts from DRM plane counts. The SoC spec's NV12-linear case is an example, not a universal platform guarantee; the actual supported tuples must come from the vendor/platform declaration.
- Validate each acquired frame against the declared matrix and the actual Vulkan device's external-memory, DRM-modifier, sampled-image, and YCbCr-conversion support. Populate modifier layouts from the concrete acquired frame. Reject unsupported tuples or conversions without exposing partially created resources. A multi-plane YUV frame can be one multi-planar `VkImage` and one sampling resource; its DMA-BUF object count does not determine `numResources`.
- Define `GraphicsTextureLayout` as the caller-visible sampling-resource arrangement, not the raw DRM plane layout: `RGBA` is one resource sampling the complete RGBA result; `RGBA_SEPARATE_ALPHA` is two resources, one for colour and one for alpha. Set `numResources`, `images`, and `maxResourcesPerFrame` consistently. Support separate alpha only for explicitly declared and tested input layouts; otherwise return `UNSUPPORTED`.
- Create the views, samplers, and YCbCr conversion required by the declared layout. Map each frame's YUV matrix, range, and chroma-siting metadata into `VkSamplerYcbcrConversionCreateInfo`; include the complete colour interpretation in import-cache compatibility. RGB formats may have `UNKNOWN` YUV fields; successful YUV frames may not. Return `UNSUPPORTED` if the device or format cannot provide the required interpretation.
- If adapter-submitted queue work is needed to transition image layout or queue-family ownership, expose an adapter-owned binary `VkSemaphore readySemaphore` in `VulkanVideoFrame`; the resource owner owns and destroys it. The application must wait on it before first use and must not destroy it. It may be `VK_NULL_HANDLE` only when the adapter guarantees the requested layout and ownership are ready before returning. Document that application and adapter submissions to the supplied queue must obey Vulkan's external-synchronization requirements.
- Require the application to retain the `VulkanVideoFrame` until every GPU submission using its images has completed, as established by the application's fence/timeline synchronization. The adapter cannot observe arbitrary application submissions; releasing the last frame reference before completion is invalid. The resource owner must not destroy Vulkan resources or the readiness semaphore before that completion. The caller-owned physical device, device, and queue must remain valid while the adapter uses them; in particular, `VkDevice` must outlive the adapter, every returned frame, and all resource-owner cleanup. Rialto does not destroy these supplied handles.
- Duplicate each frame-owned DMA-BUF FD before passing it to a Vulkan import operation that consumes the FD. On successful ownership-transferring import, Vulkan owns that duplicate and the adapter must not close or reuse it. If import fails before ownership transfers, the adapter closes the duplicate. If one DMA-BUF object must be imported more than once, use a distinct valid duplicate per consuming import. The original descriptor remains owned by the raw frame and is never closed by the adapter.
- Preserve the SoC cache and release rules: cache only compatible imports for the current capture session; key compatibility on allocation identity, full plane/object mapping, format, modifier, dimensions, and colour interpretation. Honor `areDmaBufObjectsFlushed()` by invalidating prior entries, and defer destruction of an import used by a retained frame until its GPU use is complete and its frame is released.
- Report `maxConcurrentFrames` no greater than the raw capture's admitted slot count. Report `maxResourcesPerFrame` and feature flags only for behavior actually supported by this adapter and device. R4 does not carry HDR transfer/gamut/mastering metadata, and the SoC colour description does not define HDR conversion; report `supportsHdr = 0` until an end-to-end HDR contract exists. Protected-content import and per-frame identification are not defined by R4 or the SoC spec; report `supportsProtectedContent = 0` until both are specified and implemented.
- Map capture statuses through unchanged. Return `UNSUPPORTED` for an unsupported format/modifier/layout/conversion, `INVALID_ARGUMENT` for malformed frame metadata, `NO_RESOURCES` for retryable import/resource exhaustion, and propagate capture statuses. Roll back partially created Vulkan objects in dependency-reverse order and close every duplicate whose ownership did not transfer; never return a partially populated frame.
- Keep this work client-side and Vulkan-specific. It does not change the raw public capture contract, the server capture implementation, or the GL adapter.

## Capabilities

### New Capabilities

- `video-frame-capture-vulkan-adapter`: Import supported Rialto raw video frames into Vulkan image resources and expose them with safe frame, descriptor, and resource lifetimes.

### Modified Capabilities

None.

## Public API scope

- The R13 implementation adds `IVulkanVideoFrameAdapterFactory::create()`, `VulkanVideoFrame::resourceOwner`, and `VulkanVideoFrame::readySemaphore` in its adapter-facing header. These are adapter-specific additions owned by R13; this change does not modify the R4 raw capture API (`IVideoFrame`, `IVideoFrameCapture`, their factory, or `MediaSourceVideo`).

## Impact

Affected areas are `media/client/adapter`, including the Vulkan adapter implementation and its tests, the R13 adapter-facing header additions (factory entry point, frame resource owner, and readiness semaphore), and the adapter build configuration. The public contracts used are `IVulkanVideoFrameAdapter`, `IVulkanVideoFrameAdapterFactory`, `VulkanVideoFrame`, `VulkanImageResource`, `VulkanVideoFrameCaptureCaps`, `GraphicsTextureLayout`, `IVideoFrame`, and `IVideoFrameCapture`.

Dependencies:

- R4 (RDKEMW-30012): public raw capture and the initial Vulkan adapter interface. R13 resolves the Vulkan factory entry point by matching the existing GL adapter factory pattern.
- R11 (RDKEMW-30019): client capture core and `IVideoFrame` frame lease. Each adapted frame retains its raw frame through `std::shared_ptr<IVideoFrame>`.
- The application supplies the Vulkan device and queue configuration used by the adapter.

Out of scope:

- GL/EGL import (R12).
- Server-side capture, HAL integration, pool admission, and protocol changes.
- Changing how DMA-BUF FDs are received or owned by the raw client frame. The adapter does not take ownership of the frame's original descriptors.

Required tests cover factory acquisition and argument validation; each declared DRM format/modifier and plane-to-object layout; unsupported tuples and colour descriptions; `GraphicsTextureLayout`/resource-count mapping; colour-change cache misses and object-flush invalidation; image layout, queue-family ownership, readiness-semaphore signaling/waiting, and required external synchronization; capability reporting (including HDR/protected-content being false until supported); duplicate-FD ownership on import success, failure, and multiple imports; reverse-order rollback; raw-frame and original-FD retention; resource-owner lifetime; no destruction before application completion fences signal; and device lifetime through final cleanup.

Ticket: RDKEMW-30021 (R13).