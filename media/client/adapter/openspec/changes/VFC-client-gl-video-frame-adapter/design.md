# Design: GL/EGL Video Frame Adapter (R12)

## Context

See [proposal.md](./proposal.md) for the behavior and API scope.

The checkout provides `IGLVideoFrameAdapter`, its factory, `GLVideoFrame`, and `GraphicsTextureLayout`. `GLVideoFrameAdapter.h` and its source are placeholders. `RialtoAdapter` builds the GL source but has no EGL/GLES dependency or graphics-call wrappers. Existing client unit-test integration has main and IPC suites, but no adapter suite.

References:

- [SoC capture specification](../../../../../../../../RDKEMW-28972/platform-architecture-docs/working/rialto/soc-specifications/SPECIFICATION-soc-video-frame-capture.md), sections 6.1-6.4 and 8.3.
- [R11 client frame/lease design](../../../../../../../../RDKEMW-30019/rialto/openspec/changes/VFC-client-capture-core-frame-lease/design.md).

R11 owns the raw frame's descriptors and release obligation. This adapter borrows its FD views while retaining the frame. The SoC middleware FD-close rules therefore apply to the owning raw client layer, not to additional closes by this adapter. EGL image creation does not consume those borrowed descriptors.

## Goals / Non-Goals

**Goals**

- Import declared, runtime-supported DMA-BUF layouts into external GL textures.
- Preserve per-frame colour interpretation, allocation identity, and capture lifetime.
- Bound reusable imports by admitted capacity without destroying live resources.
- Clean up on a valid context while permitting arbitrary-thread frame destruction.

**Non-Goals**

- Change R4 raw capture APIs, receive/close raw FDs, or add public cleanup methods.
- Implement server capture, Vulkan, software conversion, HDR tone mapping, or protected-content import.
- Detect arbitrary application GPU submissions or insert a fence that claims to cover future application work.
- Assume NV12-linear or a guessed vendor tuple is supported.

## Decisions

### D1: Validate the supplied context and use private graphics wrappers

Implement the existing factory and concrete adapter in `RialtoAdapter`. Introduce only the small private EGL/GL call seams needed for resolution, querying, import, state management, and cleanup tests; no graphics types need leak into the raw capture API.

Reject null capture/display/context at creation with logging and `nullptr`. Resolve required extension/core entry points using the platform's established EGL/GLES linkage conventions. Import operations require the supplied display and context current on the calling thread; validate this before GL access and report `INVALID_ARGUMENT` for incorrect invocation. Serialize adapter cache operations, but never attempt to make the application context current on another thread.

Check `EGL_EXT_image_dma_buf_import`, modifier query/import support, external-texture image binding and sampling support, or their applicable core equivalents. A supported entry point alone does not establish a supported import tuple.

Alternative: create an unrelated render context or infer support from header constants. Rejected because resources must belong to the supplied share group and the runtime must implement the required operations.

### D2: Intersect a platform support matrix with runtime support

Use the vendor/platform declaration to define tested entries for fourcc, modifier, plane layout/order, shared/separate/mixed plane-to-object mapping, EGL import, external sampling, and representable colour conversion. Keep the matrix internal and evidence-driven, not a new general configuration system.

Intersect each entry with `eglQueryDmaBufFormatsEXT()` and `eglQueryDmaBufModifiersEXT()`, including external-only results. No matrix entry means no claimed support; do not silently broaden to every format advertised by EGL. Resolve the real platform matrix before enabling imports; this checkout does not establish any concrete supported tuple.

Validate malformed metadata separately from unsupported valid layouts. Use overflow-safe bounds checks, require referenced objects and valid borrowed FDs, enforce declared plane counts/order/strides, and check EGL attribute representability before narrowing 64-bit offsets or dimensions. Split the modifier into exact low/high words without truncating it.

Alternative: dispatch solely on fourcc or assume plane count equals allocation count. Rejected because modifier and actual object mapping determine importability.

### D3: Build a complete EGL image and external texture transaction

For each declared sampling resource, build DMA-BUF attributes from that frame's backing dimensions, fourcc, per-plane object-selected FD, offset, pitch, and modifier. Repeat an object's FD in attributes when multiple planes share it. Import with `EGL_NO_CONTEXT` for the DMA-BUF image target as required by EGL, not the application's GL context as an image source.

Map YUV matrix, range, and both chroma-siting values to EGL hints explicitly. Unknown required YUV metadata is malformed; a valid but unrepresentable interpretation is `UNSUPPORTED`. RGB may have unknown inapplicable YUV fields.

Create/bind a `GL_TEXTURE_EXTERNAL_OES` texture for each resulting image and configure external-texture-compatible sampling parameters. Preserve/restore the GL bindings and other state the implementation changes, including error paths; do not leave the application's active texture unit or bindings altered.

Keep all new handles in a temporary rollback transaction until the complete frame succeeds. Delete textures before their images on failure, on the current context, and leave the caller's output unchanged. Never close raw-frame FDs.

Alternative: return partial textures or expose raw YUV planes for application-selected conversion. Rejected by the interpreted RGBA sampling contract.

### D4: Report sampling resources, not DRM plane counts

One complete interpreted RGBA external resource is `RGBA` with `numResources == 1`, including multi-plane YUV imported as one image. `RGBA_SEPARATE_ALPHA` requires two explicitly supported sampling resources and platform-tested alpha semantics; otherwise reject it.

Populate texture/backing dimensions, visible width/height, timestamp, and frame index from the acquired raw frame. Use its slot index for `frameIndex`, never as allocation identity. The public GL frame has no visible-origin fields: retain the original raw frame so its complete visible rectangle remains accessible; do not silently rebase or pretend a non-zero origin is zero. Consumers use the raw rectangle for sampling coordinates.

For capabilities, obtain the admitted count through R11 even when the application never calls raw `getCapabilities()`. Report `maxConcurrentFrames` no greater than that count and `maxResourcesPerFrame` from implemented resource arrangements. Keep HDR/protected flags zero. Do not equate imported format support with support for every future frame.

Alternative: expose one texture per plane or hard-code a concurrency/resource count. Rejected because planes, objects, and sampling resources are different concepts.

### D5: Separate graphics import entries from per-acquisition owners

Add the proposed forward-declared `detail::GLVideoFrameResourceOwner` shared pointer immediately after `rawFrame` in `GLVideoFrame`. This changes the adapter-facing struct layout and requires rebuilding consumers; it does not change R4.

Each returned frame gets a resource owner pinning its imported entry or entries. Copies share that owner. The owner destructor performs no EGL/GL calls; it queues an unpin/retirement record into shared adapter cleanup state. Queue records retain graphics entries, not the raw frame. The public `rawFrame` keeps this acquisition's lease and FDs alive through application use.

The member order provides reverse destruction ordering, not a universal copy-assignment guarantee. Do not implement the resource-owner destructor by dereferencing the public `rawFrame` member. Build frames fully before publication, and document public IDs and ownership fields as adapter-managed views; callers must not reset owners or manually delete textures.

The application must finish GPU use before dropping/replacing its final retained frame. The adapter/context/display must outlive returned frames and cleanup. Resource caching must not retain raw frames after their users finish, or it would exhaust capture slots.

Alternative: cache complete `GLVideoFrame` objects or let arbitrary-thread destructors call GL. Rejected for lease retention and context safety.

### D6: Cache full import compatibility and isolate generations

Scope the cache to one adapter/capture and EGL share group. Key it by allocation-identity generation, ordered object IDs/sizes and plane-to-object mapping, offsets/lengths/strides, dimensions, format/modifier, colour, and sampling-resource arrangement. FD integers, slot indices, timestamps, and tokens are not allocation identity.

Process `areDmaBufObjectsFlushed()` before lookup, advance the identity generation, and retire all prior reusable entries. Retained old entries remain pinned until their frames are released; they cannot re-enter the new cache even if numeric IDs match. Colour/layout changes miss compatibility even without a flush.

Keep at most `admittedSlots` reusable frame-image entries, not that many planes or GL objects. Evict unused entries; never evict/delete a pinned resource. Retired pinned entries can temporarily exceed the reusable bound. A cache hit still retains the newly acquired raw frame until its own downstream completion; this adapter closes none of its newly received FDs.

If a frame reports invalidation but import fails, preserve the invalidated generation: do not restore obsolete cache entries on rollback.

Alternative: key by slot/FD, ignore colour changes, or let eviction release a raw lease. Rejected by the SoC cache and content-lifetime rules.

### D7: Drain graphics retirement on a valid context

Maintain mutex-protected retired/unpin records in shared cleanup state owned by the adapter. Process queued unpins on imports; keep compatible unused entries reusable, but delete invalidated/evicted resources once no frame pins them. Delete textures before destroying images. Do not hold the retirement mutex during driver calls.

At adapter destruction, invalidate unused cache entries and drain. If the supplied display/context is current, use it and preserve caller state. Otherwise create a temporary context sharing with the supplied context on a helper thread. Query the supplied context's client API/version/configuration and select a compatible configuration; bind the appropriate EGL API on that helper thread. Use surfaceless operation when supported, otherwise a compatible 1x1 pbuffer. Never transfer the application context to that thread.

The helper performs only cleanup of shareable textures and display-scoped EGL images; it creates no rendering objects such as non-shareable framebuffers. Unbind/destroy its temporary surface/context before exit and join before destructor completion. Do not terminate the application's EGL display.

If both cleanup paths fail, log the remaining handles and failure stage. Do not make off-context deletion calls or report a successful drain. GL textures may survive until application share-group destruction; EGL images are display-scoped and may survive until display termination, not merely share-group destruction. This distinguishes the underlying resource lifetimes when implementing the proposal's last-resort deferral.

Alternative: silently delete on the destructor thread or hide driver/context errors. Rejected because neither is context-safe or observable.

### D8: Preserve statuses and make failures atomic

Propagate capture statuses unchanged. Map malformed input or wrong current context to `INVALID_ARGUMENT`, supported-contract gaps to `UNSUPPORTED`, genuine retryable allocation exhaustion to `NO_RESOURCES`, and unrecoverable context/display/driver failure to logged `FATAL_ERROR`. Inspect actual EGL/GL errors; do not map every driver failure to resource exhaustion.

Retain the raw frame locally throughout import. If import fails, rollback created resources before releasing that local frame, allowing R11 to submit its original token release. A cache entry contains no lease. Handle allocation failure while enqueueing retirement explicitly; destructor paths must not throw or perform off-context GL as a fallback. Prefer a retirement node prepared before frame publication to avoid allocation in arbitrary-thread cleanup.

## Risks / Trade-offs

- **Platform matrix is not supplied:** populate and verify it on the target before claiming import support; mocks establish logic, not driver conformance.
- **Consumer drops a frame before GPU completion:** invalid caller lifetime; retain frames through application synchronization and demonstrate that contract in platform tests.
- **Consumer destroys the adapter/display/context too early:** violates the proposal; shared CPU cleanup state prevents raw-pointer use-after-free but cannot recreate destroyed graphics state.
- **Temporary shared-context creation fails:** log incomplete cleanup; EGL images and textures have different ultimate destruction scopes.
- **New public shared-pointer member changes struct ABI:** rebuild dependent applications/adapters together and document the ownership addition.

## Migration Plan

1. Integrate R11 raw-frame ownership and admitted-count discovery, then establish the platform import matrix.
2. Land adapter resource ownership, import/cache/cleanup logic and focused mock tests in the existing adapter target.
3. Verify real format/modifier/colour tuples, GPU-complete lifetime, and both destructor cleanup paths on the target.
4. Rebuild consumers for the adapter header change; release all frames and drain the adapter before removing support or destroying the EGL environment.
