# Proposal: Video Frame Capture - client GL/EGL adapter

## Why

Applications that render with OpenGL need a way to import Rialto's raw captured video frames as GL textures. The public raw capture API and the adapter interface define the input and output contracts, but the GL/EGL adapter implementation is needed to validate and import the DMA-BUF frame data, expose the resulting texture layout, and keep both the capture slot and graphics resources alive while the application uses the returned frame.

## What Changes

- Implement `IGLVideoFrameAdapterFactory` and `IGLVideoFrameAdapter` using the EGL display and GL context supplied by the application.
- Add `std::shared_ptr<detail::GLVideoFrameResourceOwner> resourceOwner` after `rawFrame` in `GLVideoFrame`, with `detail::GLVideoFrameResourceOwner` forward-declared in the adapter header and defined privately by the implementation. It owns every EGL image and GL texture exposed by that frame and, when destroyed, hands them to the adapter's retired list. Copies of `GLVideoFrame` share the owner; public texture IDs are borrowed handles and must not be deleted by the application. The member order ensures owner teardown is initiated before the raw frame drops its capture lease.
- Keep both the raw `IVideoFrame` and the graphics resource owner in every returned frame. The raw frame retains its capture lease and original DMA-BUF descriptors; the graphics owner retains the EGL/GL imports. Adapters borrow raw DMA-BUF FDs and must not close them.
- Require the application to retain the `GLVideoFrame` until all GPU work using its texture IDs has completed, as established by the application's GL synchronization (for example, a fence). The adapter cannot observe arbitrary application submissions. Releasing the last frame reference before completion is invalid; the adapter must not release the raw frame lease or retire its resources before the frame is released.
- Do not add a public cleanup API. A resource-owner destructor may run on any thread and must only queue its EGL images and GL textures on a retired list in the adapter implementation (a mutex-protected `m_retired` with `retire()` and `drain()`); it must not issue EGL/GL calls. The adapter destructor calls `drain()`: if the supplied EGL context is current on the calling thread it deletes the queued objects directly; otherwise it deletes them on a helper thread using a temporary context that shares objects with the supplied context (surfaceless, or a 1x1 pbuffer where unsupported). If that also fails, it logs an error and the objects remain until the application destroys the share group. The adapter may also drain opportunistically on later imports, which already run with the context current. The adapter and EGL context must outlive all returned frames; the application must release its frames before destroying the adapter.
- Define the import support matrix in R12 platform integration and test evidence. Each entry must state the exact DRM fourcc, modifier, plane order/layout, plane-to-DMA-BUF-object mapping (shared, separate, or mixed), EGL import support, and external-texture sampling support. Do not treat all DMA-BUF formats as supported or infer support from fourcc alone. The SoC spec's NV12-linear case is an example, not a universal platform guarantee; the actual supported tuples must come from the vendor/platform declaration.
- Validate each acquired frame against the declared matrix and the actual EGL implementation, including its format/modifier queries. Pass each plane's FD, offset, and stride as described by its object mapping and modifier; apply that frame's colour description. Reject unsupported tuples or colour conversions without returning partially constructed textures. A multi-plane YUV frame may be represented by one EGL image and one `GL_TEXTURE_EXTERNAL_OES`; DMA-BUF object count and DRM plane count do not determine the adapter resource count.
- Define `GraphicsTextureLayout` as the caller-visible sampling-resource arrangement, not the raw DRM plane layout: `RGBA` is one resource sampling the complete RGBA result; `RGBA_SEPARATE_ALPHA` is two resources, one for colour and one for alpha. Set `numResources` and `maxResourcesPerFrame` from this definition. Support separate alpha only for explicitly declared and tested input layouts; otherwise return `UNSUPPORTED`.
- Map YUV matrix, range, and chroma-siting metadata to the EGL YUV hints. Include the complete colour interpretation in import-cache compatibility, and do not reuse an incompatible conversion when colour metadata changes. RGB formats may have `UNKNOWN` YUV fields; successful YUV frames may not. Return `UNSUPPORTED` if the required conversion cannot be represented.
- Report `maxConcurrentFrames` no greater than the raw capture's admitted slot count. Report `maxResourcesPerFrame` and feature flags only for behavior actually supported by this adapter and platform. R4 does not carry HDR transfer/gamut/mastering metadata, and the SoC colour description does not define HDR conversion; report `supportsHdr = 0` until an end-to-end HDR contract exists. Protected-content import and per-frame identification are not defined by R4 or the SoC spec; report `supportsProtectedContent = 0` until both are specified and implemented.
- Preserve the SoC cache and release rules: cache only compatible imports for the current capture session; key compatibility on allocation identity, full plane/object mapping, format, modifier, dimensions, and colour interpretation. Honor `areDmaBufObjectsFlushed()` by invalidating prior entries, and defer destruction of an import used by a retained frame until its GPU use is complete and its frame is released.
- Map capture statuses through unchanged. Return `UNSUPPORTED` for an unsupported format/modifier/layout/conversion, `INVALID_ARGUMENT` for malformed frame metadata, `NO_RESOURCES` for retryable import/resource exhaustion, and propagate capture statuses. Roll back all EGL images and textures created by a failed attempt; never return a partially populated frame.
- Keep this work client-side and GL/EGL-specific. It does not change the raw public capture contract, the server capture implementation, or the Vulkan adapter.

## Capabilities

### New Capabilities

- `video-frame-capture-gl-adapter`: Import supported Rialto raw video frames into GL texture resources and expose them with safe frame and resource lifetimes.

### Modified Capabilities

None.

## Impact

Affected areas are `media/client/adapter`, including the GL adapter implementation and its tests, the R12 adapter-facing header addition (`GLVideoFrame::resourceOwner`), and the adapter build configuration. The public contracts used are `IGLVideoFrameAdapter`, `IGLVideoFrameAdapterFactory`, `GLVideoFrame`, `GLVideoFrameCaptureCaps`, `GraphicsTextureLayout`, `IVideoFrame`, and `IVideoFrameCapture`.

Public API scope:

- The R12 implementation adds `resourceOwner` to `GLVideoFrame` in its adapter-facing header. This is an adapter-specific addition owned by R12; `IGLVideoFrameAdapter` gains no cleanup method; this change does not modify the R4 raw capture API (`IVideoFrame`, `IVideoFrameCapture`, their factory, or `MediaSourceVideo`).

Dependencies:

- R4 (RDKEMW-30012): public raw capture and the initial GL adapter interface.
- R11 (RDKEMW-30019): client capture core and `IVideoFrame` frame lease. Each adapted frame retains its raw frame through `std::shared_ptr<IVideoFrame>`.
- The application supplies the EGL display and GL context used by the adapter.

Out of scope:

- Vulkan import (R13).
- Server-side capture, HAL integration, pool admission, and protocol changes.
- Changing how DMA-BUF FDs are received or owned by the raw client frame. The adapter borrows them while the raw frame is retained and must not close the frame-owned descriptors.

Required tests cover factory and argument validation; each declared DRM format/modifier and plane-to-object layout; unsupported tuples and colour descriptions; `GraphicsTextureLayout`/resource-count mapping; colour-change cache misses and object-flush invalidation; capability reporting (including HDR/protected-content being false until supported); failure rollback; raw-frame and FD retention; no GL/EGL calls from a non-context thread; retired-list cleanup on any-thread frame destruction, and adapter-destructor drain with the context current, on a temporary shared context, and when both fail; and resource/lease lifetime through application GPU completion.

Ticket: RDKEMW-30020 (R12).
