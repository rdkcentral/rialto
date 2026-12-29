# Design: Vulkan Video Frame Adapter (R13)

## Context

See [proposal.md](./proposal.md) for scope and adapter-facing API additions.

The checkout provides the initial Vulkan adapter interface and frame/resource structs. The implementation header/source are placeholders; `RialtoAdapter` currently builds only the GL source and has no Vulkan implementation linkage. Existing client test integration has no adapter-specific suite.

References:

- [SoC capture specification](../../../../../../../../RDKEMW-28972/platform-architecture-docs/working/rialto/soc-specifications/SPECIFICATION-soc-video-frame-capture.md), sections 6.1, 6.2, 6.5, and 8.3.
- [R11 frame/lease design](../../../../../../../../RDKEMW-30019/rialto/openspec/changes/VFC-client-capture-core-frame-lease/design.md).

R11 owns original descriptors and the server lease. Vulkan imports consume only adapter-created duplicates. The HAL completes native writes before successful acquisition, but the available capture metadata does not specify Vulkan image-layout or external queue-family handoff details; those require a paired platform contract.

The user selected asynchronous transitions with an adapter-owned binary readiness semaphore for the initial implementation.

## Goals / Non-Goals

**Goals**

- Import declared layouts into complete Vulkan sampling resources.
- Expose actual layout/ownership readiness through a per-acquisition semaphore when adapter queue work is required.
- Preserve raw-frame, imported-memory, submission, and device lifetimes independently.
- Bound compatible reusable imports using admitted capacity.

**Non-Goals**

- Change raw capture/protobuf contracts or implement Vulkan device creation.
- Implement software colour conversion, graphics descriptors/pipelines, GL import, HDR, or protected-content import.
- Detect arbitrary application submissions or infer GPU completion from reference counts.
- Guess external ownership transitions or enabled logical-device features.

## Decisions

### D1: Preserve caller device ownership and validate explicit preconditions

Implement `IVulkanVideoFrameAdapterFactory::create()` and the existing creation method in `RialtoAdapter`. Add the proposed resource-owner member immediately after `rawFrame` and an initially null `readySemaphore`. Rebuild adapter consumers for these public struct additions.

Validate non-null capture/device/physical device/queue, queue-family range and required queue capabilities, and a supported requested layout. Resolve device/instance functions through a small private injectable Vulkan dispatch seam. Do not destroy supplied handles.

Query physical-device functionality and required format/external-memory support, but distinguish physical support from features/extensions enabled when the caller created `VkDevice`. Vulkan does not provide complete retrospective enabled-feature introspection. Document required enabled features/extensions and queue/device consistency as caller preconditions; entry-point presence alone is not proof.

Alternative: create an internal device or claim physical-device queries validate the caller's enabled features. Rejected because resources and synchronization must use the supplied logical device.

### D2: Gate support on a complete platform import and handoff matrix

Require vendor/platform evidence for fourcc/modifier, DRM layout/object mapping, Vulkan format, modifier-memory-plane mapping, disjoint binding model, memory requirements, YCbCr support, and external/native layout and ownership handoff. No tuple is enabled merely because NV12-linear is a specification example.

Intersect each declared tuple with modifier format properties and image-format external-memory queries for the exact sampled usage, tiling, flags, and handle type. Confirm importability, compatible handle types, dedicated-allocation requirements, and conversion features.

The matrix must state the native producer's release state, legal Vulkan acquire barrier, and required handback before frame lease release. Do not assume `UNDEFINED`, `GENERAL`, `EXTERNAL`, or `FOREIGN_EXT` is universally correct. A transition from `UNDEFINED` cannot be used to discard valid captured contents. If the necessary handoff cannot be represented by the supplied API and documented caller obligations, return `UNSUPPORTED` rather than invent a fence or ignore ownership.

Alternative: infer all plane/aspect mappings or queue ownership from fourcc and FD count. Rejected because DRM planes, Vulkan format planes, modifier memory planes, and DMA-BUF objects are distinct.

### D3: Import explicit modifier layouts with consuming FD duplicates

Validate source dimensions, visible region, plane order/ranges/strides, non-zero identities, and valid object-selected FDs before allocation. Use overflow-safe bounds checks and checked conversions.

Create images with `VkExternalMemoryImageCreateInfo` and `VkImageDrmFormatModifierExplicitCreateInfoEXT`, populating the platform-declared modifier memory-plane layouts from the concrete acquired frame. Do not blindly use the DRM plane count as `drmFormatModifierPlaneCount`.

Query `vkGetMemoryFdPropertiesKHR()` and whole-image or disjoint-plane `vkGetImageMemoryRequirements2()`. Intersect memory-type bits and honor alignment, allocation size, and dedicated-allocation requirements. Bind through `vkBindImageMemory2()` with the correct aspects and `VkBindImagePlaneMemoryInfo` only when the declared disjoint model requires it.

Duplicate each borrowed original with close-on-exec ownership before each consuming allocation. Guard that duplicate until `vkAllocateMemory()` succeeds with `VkImportMemoryFdInfoKHR`; success transfers it to Vulkan, failure leaves it for adapter closure. If one object is imported into multiple allocations, duplicate separately for each. Never close or overwrite a raw-frame FD.

Alternative: pass original frame FDs or allocate one memory object per DRM plane without querying the binding model. Rejected for descriptor ownership and Vulkan memory validity.

### D4: Build interpreted sampling resources and consistent frame views

Create image views and samplers with matching `VkSamplerYcbcrConversionInfo` where required. Map matrix, range, and siting explicitly, and query support for applicable midpoint/cosited, reconstruction, filtering, and component mappings. Do not guess missing successful-YUV metadata from resolution.

Unknown required YUV fields are malformed; valid interpretations the device cannot represent are `UNSUPPORTED`. RGB may use unknown inapplicable YUV fields and a null conversion. Document the immutable-sampler/conversion descriptor requirements for application sampling; this task creates no application descriptor sets.

One complete interpreted image resource is `RGBA`, even for multi-planar YUV. Separate alpha requires two declared/tested sampling resources; otherwise reject it. Populate `images`, resource count, format/layout, backing/visible sizes, timestamp, and slot-based `frameIndex` consistently. A single public `imageFormat`/`imageLayout` must truthfully describe every returned resource; reject arrangements that cannot fit that contract.

The raw frame preserves the complete visible rectangle, including a non-zero origin absent from the adapted struct's width/height fields. Do not silently crop/rebase it; document caller sampling coordinates via `rawFrame`.

### D5: Submit asynchronous readiness with one binary signal per acquisition

For imports needing adapter work, record legal ownership/layout barriers on a private command pool for the supplied queue family and submit with a fresh binary semaphore plus a private completion fence. Return the requested layout in the frame and that semaphore only after submission succeeds. The layout/ownership guarantee becomes usable after the application waits on the semaphore at an appropriate first-use stage.

The semaphore is per acquisition, not per cached image. It must not be reset/re-signaled on a cache hit while a previous use may still be pending. Frame copies share one semaphore: the application consumes its signal in exactly one wait submission, then orders any other consumers through its own synchronization. Every copy must not independently wait on the same binary signal.

Keep command buffers, pool lifetime, semaphore, raw-frame pin, and imported resources retained until adapter work completes. A private fence proves completion of adapter submission only; it does not prove application sampling has completed. If no adapter work is required, a null semaphore is valid only when layout/ownership readiness is already established by the platform contract.

Alternative: return success before queue submission, reuse one binary semaphore for all frames, or rely on queue order from an unrelated queue. Rejected for signal lifetime and ordering correctness.

### D6: Require application cooperation for shared queue and handback

The existing factory accepts a queue but no shared synchronization object. Therefore the application must externally serialize every adapter call that can submit work with all other host accesses requiring synchronization on that same queue. An adapter-private mutex only serializes its own users; it cannot protect unrelated application `vkQueueSubmit()` calls. Document this precondition explicitly.

Do not submit hidden queue work from arbitrary-thread frame destructors. The application must complete all image use, consume any required readiness wait, and perform any platform-required ownership/layout handback before releasing its last frame reference. It must leave the image in the documented return state, not an arbitrary unreported layout, so reuse can be correct.

The paired platform may require a richer handback than this API can express. Such a tuple remains unsupported until an approved contract exists; do not silently expand the public API or infer return state from a signaled fence alone. Within supported tuples, read-only sampling must not modify captured contents.

Alternative: lock only inside the adapter or submit release barriers from a destructor using an unknown application queue lock. Rejected because host external synchronization and application GPU completion are outside adapter-only control.

### D7: Separate graphics entries, frame pins, and pending submission work

The private resource owner pins imported graphics entries and per-acquisition readiness state. Copies of `VulkanVideoFrame` share it. The public raw frame retains its original FD/lease, and pending adapter submissions also pin it until their own completion so an abandoned/failed handoff cannot release backing while adapter commands still reference it.

Member order initiates owner destruction before normal raw-frame member destruction, but does not enforce arbitrary copy assignment or caller mutation. Cleanup must not dereference the public frame's mutable ownership fields. Publish fully initialized frames and document borrowed handles and adapter-managed owner fields.

Use independent shared device-resource state and a completion collector for private fences. It may wait for adapter fences on a private worker, without using the application queue or holding cache locks. It cannot infer application completion; successful returned frames remain pinned by application ownership. Destructors never call `vkDeviceWaitIdle()` as a blanket substitute for lifetime.

The caller-owned device outlives the adapter, frames, and collector cleanup. Do not retain an entire capture pipeline or make graphics cache entries retain raw frame leases. Make dependency chains acyclic.

### D8: Cache complete compatibility and bound only reusable entries

Scope imports to the capture, logical device, and platform binding model. Key by allocation generation, ordered object IDs/sizes and mappings, plane offsets/lengths/strides, dimensions, format/modifier, colour/conversion, sampling arrangement, and required return layout/ownership contract. FD numbers, slots, and tokens are not allocation identity.

Process object-flush invalidation before lookup and preserve it even if import fails. Older pinned imports remain retired and cannot re-enter a new identity generation. Colour changes miss compatibility even when IDs persist.

Keep at most `admittedSlots` reusable frame-image entries; pinned invalidated entries can temporarily exceed that bound. Evict unused imports only. Obtain admitted capacity internally through R11 without requiring an application capability query or pool IPC.

Reusing memory/images does not reuse readiness semaphore signals or skip native visibility/ownership handling for newly written captured contents. New acquisitions keep their own raw lease. Capabilities report only supported resource counts and concurrency, with HDR/protected flags zero.

### D9: Roll back according to actual submission and ownership state

Before queue submission, unwind partial resources in reverse dependency order: samplers/views before conversions, images before bound memory, plus command/synchronization objects that are no longer in use. Close only unconsumed duplicate FDs.

After a successful submission, failure to construct/publish the frame cannot immediately destroy in-use objects or release its raw lease. Transfer them to pending completion cleanup and wait for the private fence before safe destruction. Submission failure must distinguish definite non-submission from device-loss/uncertain completion; log and use valid device-loss cleanup semantics rather than wait forever or claim a successful frame.

Use completion-aware, externally synchronized host destruction of Vulkan objects; Vulkan does not require an EGL-style current context. Never destroy caller handles. Report capture statuses unchanged; map malformed input to `INVALID_ARGUMENT`, supported-contract gaps to `UNSUPPORTED`, genuine retryable exhaustion to `NO_RESOURCES`, and device loss/unrecoverable failure to logged `FATAL_ERROR`. Leave caller output unchanged on every failed attempt.

## Risks / Trade-offs

- **Enabled logical-device features cannot be reconstructed:** require documented caller enablement and target validation-layer tests; physical support alone is insufficient.
- **External ownership/return state is unspecified:** require a paired platform contract and reject unsupported tuples instead of guessing barriers.
- **Copied frames share one binary semaphore:** require one wait and application fan-out synchronization; test and document it.
- **Application and adapter share a queue:** external application serialization is mandatory; private mutexes cannot solve it alone.
- **Caller releases early or destroys the device first:** invalid lifetime; private fences cover adapter work only, not arbitrary application submissions.
- **Public header additions change struct layout:** rebuild consumers and document factory/owner/semaphore additions together.

## Migration Plan

1. Integrate R11 ownership/admitted capacity and declare platform import, enabled-feature, queue, and handback requirements.
2. Land factory, import, per-acquisition readiness, completion-aware ownership/cache, and mock tests.
3. Validate real tuples with Vulkan validation layers, colour sampling, application completion, and teardown on the target.
4. Rebuild consumers; stop acquisition and drain frame/application/adapter work before destroying adapters/devices or removing support.
