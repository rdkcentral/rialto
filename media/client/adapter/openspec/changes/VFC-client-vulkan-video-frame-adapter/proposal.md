# Proposal: Video Frame Capture - client Vulkan adapter

## Why

Applications that render with Vulkan need a way to import Rialto's raw captured video frames as Vulkan images and sampling resources. The public raw capture and Vulkan adapter interfaces define the input and output contracts, but the Vulkan adapter implementation is needed to validate and import the DMA-BUF frame data, provide usable image resources in the requested layout, and keep both the capture slot and Vulkan resources alive while the application uses the returned frame.

## What Changes

- Implement `IVulkanVideoFrameAdapterFactory` and `IVulkanVideoFrameAdapter` using the Vulkan physical device, device, queue, queue family, and required image layout supplied by the application.
- Provide a public entry point for obtaining the Vulkan adapter factory, and ensure the declaration and implementation agree with the adapter factory interface.
- Import supported raw `IVideoFrame` planes and DMA-BUF objects into Vulkan images, including the required external-memory and DRM-format/modifier handling.
- Create the image views, samplers, and YCbCr conversion resources required to sample each imported image, and populate `VulkanVideoFrame` metadata and adapter capabilities. `maxConcurrentFrames` must not exceed the raw capture's admitted slot count; resource count, protected-content support, and HDR support must reflect capabilities the Vulkan adapter/device actually provides rather than being inferred from raw capture caps.
- Perform the required Vulkan layout and queue-family transitions so imported images are returned in the requested image layout. Define synchronization and application/adapter responsibilities in the design.
- Keep the raw `IVideoFrame` referenced by each returned `VulkanVideoFrame`, so its frame lease and original DMA-BUF descriptors remain alive for the lifetime of the adapted frame.
- Give each returned Vulkan frame an opaque, shared RAII resource owner for its imported images, memory, views, samplers, and YCbCr conversions. The owner is part of the returned frame's lifetime, so copying the frame retains the resources as well.
- Require the application to retain the `VulkanVideoFrame` until GPU submissions using its images have completed, as indicated by the application's fence/timeline synchronization. The adapter does not track arbitrary application submissions; it must not release the raw slot or destroy resources before the frame is released. The supplied Vulkan device must outlive all frames and their resource owners.
- Duplicate each frame-owned DMA-BUF FD before passing it to a Vulkan import operation that consumes the FD. On successful import, ownership of the duplicate transfers to Vulkan; if import fails before ownership transfers, the adapter closes the duplicate. The original descriptor remains owned by the raw frame and is never closed by the adapter.
- Validate the input frame and report unsupported formats, invalid data, resource failures, and capture errors using `VideoFrameCaptureStatus`. Define the precise status mapping and cleanup behaviour in the design and tests.
- Keep this work client-side and Vulkan-specific. It does not change the raw public capture contract, the server capture implementation, or the GL adapter.

## Capabilities

### New Capabilities

- `video-frame-capture-vulkan-adapter`: Import supported Rialto raw video frames into Vulkan image resources and expose them with safe frame, descriptor, and resource lifetimes.

### Modified Capabilities

None.

## Impact

Affected areas are `media/client/adapter`, including the Vulkan adapter implementation and its tests, the Vulkan adapter factory entry point, and the adapter build configuration. The public contracts used are `IVulkanVideoFrameAdapter`, `IVulkanVideoFrameAdapterFactory`, `VulkanVideoFrame`, `VulkanImageResource`, `VulkanVideoFrameCaptureCaps`, `GraphicsTextureLayout`, `IVideoFrame`, and `IVideoFrameCapture`.

Dependencies:

- R4 (RDKEMW-30012): public raw capture and Vulkan adapter interfaces. The missing public entry point for obtaining the Vulkan factory must be agreed and declared consistently with this work.
- R11 (RDKEMW-30019): client capture core and `IVideoFrame` frame lease. Each adapted frame retains its raw frame through `std::shared_ptr<IVideoFrame>`.
- The application supplies the Vulkan device and queue configuration used by the adapter.

Out of scope:

- GL/EGL import (R12).
- Server-side capture, HAL integration, pool admission, and protocol changes.
- Changing how DMA-BUF FDs are received or owned by the raw client frame. The adapter does not take ownership of the frame's original descriptors.

Required tests cover factory and argument validation, supported and unsupported formats and modifiers, image-layout and synchronization behaviour, colour conversion metadata, adapter capability reporting, duplicate-FD ownership on import success and failure, raw-frame/FD retention, resource-owner lifetime, and cleanup after GPU completion.

Ticket: RDKEMW-30021 (R13).