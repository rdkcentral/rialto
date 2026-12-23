# Proposal: Video Frame Capture - client GL/EGL adapter

## Why

Applications that render with OpenGL need a way to import Rialto's raw captured video frames as GL textures. The public raw capture API and the adapter interface define the input and output contracts, but the GL/EGL adapter implementation is needed to validate and import the DMA-BUF frame data, expose the resulting texture layout, and keep both the capture slot and graphics resources alive while the application uses the returned frame.

## What Changes

- Implement `IGLVideoFrameAdapterFactory` and `IGLVideoFrameAdapter` using the EGL display and GL context supplied by the application.
- Import each supported raw `IVideoFrame` into the GL texture resource or resources described by `GLVideoFrame`, using its DMA-BUF objects, planes, DRM format and modifier, visible region, and colour description.
- Populate `GLVideoFrame` metadata and adapter capabilities consistently with the imported frame and the GL implementation. `maxConcurrentFrames` must not exceed the raw capture's admitted slot count; resource count, protected-content support, and HDR support must reflect capabilities the GL adapter actually provides rather than being inferred from raw capture caps.
- Keep the raw `IVideoFrame` referenced by each returned `GLVideoFrame`, so its frame lease and DMA-BUF descriptors remain alive for the lifetime of the adapted frame.
- Give each returned GL frame an opaque, shared RAII resource owner for its EGL images and GL textures. The owner is part of the returned frame's lifetime, so copying the frame retains the resources as well. Retire resources only through a valid GL-context cleanup path; the design must specify how cleanup is dispatched if the last frame reference is released on a thread without the context current.
- Require the application to retain the `GLVideoFrame` until all GPU work using its textures has completed. The adapter does not track arbitrary application GL submissions; the design must define the completion/fence expectation and ensure that slot release and resource cleanup cannot precede completion.
- Validate the input frame and report unsupported formats, invalid data, resource failures, and capture errors using `VideoFrameCaptureStatus`. Define the precise status mapping and cleanup behaviour in the design and tests.
- Keep this work client-side and GL/EGL-specific. It does not change the raw public capture contract, the server capture implementation, or the Vulkan adapter.

## Capabilities

### New Capabilities

- `video-frame-capture-gl-adapter`: Import supported Rialto raw video frames into GL texture resources and expose them with safe frame and resource lifetimes.

### Modified Capabilities

None.

## Impact

Affected areas are `media/client/adapter`, including the GL adapter implementation and its tests, and the adapter build configuration. The public contracts used are `IGLVideoFrameAdapter`, `IGLVideoFrameAdapterFactory`, `GLVideoFrame`, `GLVideoFrameCaptureCaps`, `GraphicsTextureLayout`, `IVideoFrame`, and `IVideoFrameCapture`.

Dependencies:

- R4 (RDKEMW-30012): public raw capture and GL adapter interfaces.
- R11 (RDKEMW-30019): client capture core and `IVideoFrame` frame lease. Each adapted frame retains its raw frame through `std::shared_ptr<IVideoFrame>`.
- The application supplies the EGL display and GL context used by the adapter.

Out of scope:

- Vulkan import (R13).
- Server-side capture, HAL integration, pool admission, and protocol changes.
- Changing how DMA-BUF FDs are received or owned by the raw client frame. The adapter borrows them while the raw frame is retained and must not close the frame-owned descriptors.

Required tests cover factory and argument validation, supported and unsupported frame layouts, metadata conversion, adapter capability reporting, import failure cleanup, raw-frame/FD retention, resource-owner lifetime, and cleanup when the final frame reference is released without the GL context current.

Ticket: RDKEMW-30020 (R12).
