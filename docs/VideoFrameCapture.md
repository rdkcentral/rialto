# Video Frame Capture in Rialto (V1.1)

*Scope: commits `9dd1eb7b` to `fb41ea08` on `feature/RDKEMW-28972` (154 commits, about 11k lines of product code and 15k lines of tests).*

## 1. What it is

Normally Rialto decodes video and sends it to the hardware video plane, where the application cannot reach it. **Video Frame Capture** lets an application ask for the decoded pictures instead. It gets each frame as a **GL texture** or a **Vulkan image** and draws it itself, for example inside a 3D scene, with shaders, or composited into its own UI.

The application creates a *capture*, attaches it to a media pipeline, and on each render tick asks for "the frame that should be on screen now". No pixels are copied. The SoC decoder writes into a small pool of DMA-BUF buffers. Rialto passes their file descriptors to the client, which imports them into GL or Vulkan.

V1.1 limits:
- clear (non-DRM) content only
- one RGBA resource per frame
- one capture per pipeline
- no attaching or detaching during playback

## 2. The big picture

```
 Application
   │  IVideoFrameCaptureFactory / IGLVideoFrameCapture / IVulkanVideoFrameCapture
   │  IMediaPipeline::attachVideoFrameCapture()
   ▼
 libRialtoClient
   │  CaptureCore + FrameLease + ImportCache (shared)
   │  GlFrameImporter (EGLImage)  |  VulkanFrameImporter (VkImage)
   ▼  IPC: VideoFrameCaptureModule (new), MediaPipelineModule attach/detach,
   │       DMA-BUF FDs passed inside nested messages (FdFieldWalker)
 RialtoServer
   │  VideoFrameCaptureService + Registry (which client owns which capture)
   │  CaptureCommit -> CaptureAdmission -> CaptureSessionRuntime
   │  CaptureRecordValidator (checks everything the HAL returns)
   ▼
 GStreamer playbin ── video-sink = westerossink (capture-session = HAL session)
   ▼
 SoC capture HAL: lib_capture_hal.so  (extern "C" createCaptureSession())
```

## 3. Public API changes

All additions are source-compatible: existing applications build and behave as before.

### 3.1 New header: `media/public/include/IVideoFrameCapture.h`

The header needs neither EGL nor Vulkan headers. `EGLDisplay`/`EGLContext` are declared as opaque `void *`, and the Vulkan handles are declared exactly as `<vulkan/vulkan_core.h>` declares them. The client loads `libEGL.so.1` or `libvulkan.so.1` only when a capture of that kind is created.

| Type | Purpose |
|---|---|
| `GraphicsAPIType` | `GL` or `VULKAN` |
| `GraphicsTextureLayout` | `RGBA` (V1.1 always) or `RGBA_SEPARATE_ALPHA` (reserved) |
| `VideoFrameCaptureStatus` | `OK`, `NO_NEW_FRAME`, `NO_FRAME`, `UNSUPPORTED`, `INVALID_ARGUMENT`, `NO_RESOURCES`, `FATAL_ERROR`, `SESSION_NOT_READY` |
| `VideoFrameCaptureCaps` | Common limits: `maxConcurrentFrames` (slots admitted), `maxResourcesPerFrame`, `supportsProtectedContent`, `supportsHdr` |
| `GLVideoFrameCaptureCaps`, `VulkanVideoFrameCaptureCaps` | Per-API capabilities (Vulkan adds `supportedFormats`) |
| `IVideoFrame` | One retained frame: `frameIndex()`, `presentationTimeStampNs()`, texture and visible sizes, `layout()`, `numResources()` |
| `IGLVideoFrame` | Adds `textureTarget()` and `textureIds()` |
| `IVulkanVideoFrame` | Adds `imageFormat()`, `imageLayout()`, `images()` (each a `VulkanImageResource`: image, view, sampler, YCbCr conversion) |
| `GLFrameAcquisition`, `VulkanFrameAcquisition` | `{ bool changed; shared_ptr<frame> frame; }` |
| `IVideoFrameCapture` | Base class: `apiType()` |
| `IGLVideoFrameCapture`, `IVulkanVideoFrameCapture` | `getCapabilities(out)` and `acquireCurrentFrame()` |
| `IVideoFrameCaptureFactory` | `createFactory()`, `createGLVideoFrameCapture(display, context)`, `createVulkanVideoFrameCapture(physicalDevice, device, queue, queueFamilyIndex, requiredImageLayout)` |

### 3.2 Changes to `IMediaPipeline.h`

```cpp
virtual bool attachVideoFrameCapture(const std::shared_ptr<IVideoFrameCapture> &videoFrameCapture);
virtual bool detachVideoFrameCapture();
```

Both have default bodies that return `false`, so other `IMediaPipeline` implementations still compile. While a capture is attached, `setVideoWindow()` returns `false`, because nothing goes to the video plane.

### 3.3 Rules an application has to know

- **Call order.** `load()` → `attachVideoFrameCapture()` → `allSourcesAttached()` → `play()`. Attaching only records intent. The buffers are allocated and the sink is configured in `allSourcesAttached()`, which returns `false` if capture cannot be set up. Detach is allowed before `allSourcesAttached()` or after `stop()`.
- **A frame is a lease.** While any `shared_ptr` to a frame exists, its buffer slot is locked and the decoder will not overwrite it. Dropping the last reference gives the slot back. Keep the reference until the GPU work that reads the frame has finished. Releasing needs no GL context or Vulkan queue and works from any thread.
- **`acquireCurrentFrame()` results:**

  | Result | Meaning | What to do |
  |---|---|---|
  | `changed == true`, `frame` set | a new frame is due | draw it |
  | `changed == false`, `frame` set | the same frame as last time (`NO_NEW_FRAME`) | redraw it |
  | `frame == nullptr` | no frame yet, or capture not ready | draw nothing or a placeholder |
- **Thread and context.** For GL, call `acquireCurrentFrame()` with a context from the capture's share group current. For Vulkan, call it on the thread that owns the queue given at creation, because Rialto records its barriers on that queue.
- **`getCapabilities()`** works only after `allSourcesAttached()` succeeded. Before that, and after `stop()`, it returns `SESSION_NOT_READY`.

## 4. Example client code

*Illustrative only: error handling is trimmed, and the pipeline setup is the usual Rialto `IMediaPipeline` code.*

### 4.1 GL

```cpp
#include "IMediaPipeline.h"
#include "IVideoFrameCapture.h"
using namespace firebolt::rialto;

// --- setup (EGL display/context already created by the app) ---
auto factory = IVideoFrameCaptureFactory::createFactory();
std::shared_ptr<IGLVideoFrameCapture> capture =
    factory ? factory->createGLVideoFrameCapture(eglDisplay, eglContext) : nullptr;
if (!capture) { /* capture unsupported on this device: fall back to setVideoWindow() */ }

pipeline->load(MediaType::MSE, "video/mp4", url);
pipeline->attachVideoFrameCapture(capture);   // before allSourcesAttached()
pipeline->attachSource(videoSource);
pipeline->attachSource(audioSource);
if (!pipeline->allSourcesAttached()) { /* capture could not be configured */ }

GLVideoFrameCaptureCaps caps;
if (capture->getCapabilities(caps) == VideoFrameCaptureStatus::OK)
{
    // caps.common.maxConcurrentFrames = how many frames the app may hold at once
}
pipeline->play();

// --- every render tick, with eglContext current ---
std::shared_ptr<IGLVideoFrame> current;      // keep the frame alive while the GPU uses it

void renderTick()
{
    GLFrameAcquisition acq = capture->acquireCurrentFrame();
    if (acq.frame)
    {
        current = acq.frame;                   // drops the previous frame -> its slot is released
        glBindTexture(current->textureTarget(), current->textureIds()[0]); // GL_TEXTURE_EXTERNAL_OES
        // sample with samplerExternalOES; only the top-left
        // visibleWidth() x visibleHeight() of textureWidth() x textureHeight() is picture
        drawQuad(current->visibleWidth(), current->visibleHeight(),
                 current->textureWidth(), current->textureHeight());
    }
}

// --- teardown ---
pipeline->stop();
current.reset();
pipeline->detachVideoFrameCapture();
capture.reset();
```

### 4.2 Vulkan

The device must be Vulkan 1.1 or later, with `samplerYcbcrConversion` enabled and these extensions: `VK_KHR_external_memory_fd`, `VK_EXT_external_memory_dma_buf`, `VK_EXT_image_drm_format_modifier`, `VK_EXT_queue_family_foreign`.

```cpp
#include <vulkan/vulkan.h>
#include "IVideoFrameCapture.h"

auto capture = IVideoFrameCaptureFactory::createFactory()->createVulkanVideoFrameCapture(
    physicalDevice, device, graphicsQueue, graphicsQueueFamily, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);
pipeline->attachVideoFrameCapture(capture);
// ... attachSource / allSourcesAttached / play as for GL ...

// on the thread that owns graphicsQueue:
VulkanFrameAcquisition acq = capture->acquireCurrentFrame();
if (acq.frame)
{
    const VulkanImageResource &res = acq.frame->images()[0];
    // write res.imageView + res.sampler into a combined-image-sampler descriptor.
    // For YCbCr formats the sampler carries Rialto's conversion: the pipeline layout must
    // use it as an immutable sampler. Do not destroy any of these handles: they belong to Rialto.
    submitDrawUsing(res, graphicsQueue);
    keepUntilFenceSignals(acq.frame);           // drop the reference once the GPU work is complete
}
```

## 5. How the server finds and loads the HAL pieces

Capture needs two vendor components: the SoC **capture HAL library**, and a **westerossink** that understands capture. If either is missing, capture is reported as unavailable and normal playback is unaffected.

### 5.1 `lib_capture_hal.so`: the SoC capture HAL

- **Interface.** `media/server/capture/include/ICaptureSession.h` defines the contract from the SoC spec. A vendor library exports one C function:
  ```cpp
  extern "C" firebolt::rialto::capture::ICaptureSession *createCaptureSession();
  ```
  Each session has four methods: `getCapabilities()`, `createPool(slotCount, outPool)`, `acquireCurrentFrame(outFrame)` and `releaseFrame(frame)`. The value types are plain structs (`CapturePool`, `CapturedFrame`, `FramePlane`, `ExportedDmaBuf`, ...). Vendors build against the header-only pkg-config package **`RialtoCaptureHal`**, which installs the header under `${CMAKE_INSTALL_INCLUDEDIR}/rialto/capture` (normally `include/rialto/capture`). Its pkg-config include path follows the configured install directory. The HAL interface target is available even with `ENABLE_SERVER=OFF`, because client-side wrappers also use it.
- **Loading** (`wrappers/source/CaptureHalLibrary.cpp`):
  1. The library is loaded lazily, the first time a capture is needed, not at server start.
  2. The name is `lib_capture_hal.so`, unless the environment variable **`RDK_CAPTURE_LIBRARY`** gives another name or path.
  3. The library is opened with `dlopen(name, RTLD_NOW | RTLD_LOCAL)` and the symbol is looked up with `dlsym(handle, "createCaptureSession")`. If either step fails, the server logs that capture is unavailable and does not try again.
  4. The library stays loaded while any session exists. Each session's deleter holds a reference to the `dlopen` handle, so the library is unloaded only after the vendor's destructor has run.
- **Using it.** At commit time, `CaptureCommit` asks `CaptureHalLibraryFactory` (reached through `FactoryAccessor`) for a new `ICaptureSession` for each pipeline. Every record the HAL returns is checked by `CaptureRecordValidator` before use: capability limits, pool layouts, plane ranges, and duplicate or missing FDs.

### 5.2 `westerossink`

When `allSourcesAttached()` runs on a pipeline with a capture attached, `GstGenericPlayer::configureCaptureSink()` does the following:

1. **Check the sink override.** If `RIALTO_PLAYBIN_VIDEO_SINK` is set to anything other than `westerossink`, the commit fails.
2. **Find the sink.** It calls `gst_element_factory_find("westerossink")` and creates an element (`createWesterossink()`). A missing plugin fails the commit with "westerossink ... is not installed".
3. **Check that it supports capture.** The element class must have a **`capture-session`** property. If it does not, this westeros build does not support capture.
4. **Hand over the HAL session.** It calls `g_object_set(sink, "capture-session", <ICaptureSession*>)` while the sink is still in NULL, then installs the sink as playbin's `video-sink`. Under SoC spec v0.97 this is the only capture property Rialto sets: the vendor learns codec and size from the stream itself.
5. **Configure.** It moves the sink to READY and then to PAUSED, waiting up to `RIALTO_VIDEO_FRAME_CAPTURE_READY_TIMEOUT_MS` and `..._PAUSED_TIMEOUT_MS` (both default to 5000 ms). If anything fails, the sink is put back to NULL and discarded, and the session is deleted, so the application can retry.

## 6. What the server does

| Component | Job |
|---|---|
| `VideoFrameCaptureService` and `VideoFrameCaptureRegistry` | Create and destroy captures, which are owned by the client connection that created them. A disconnect cleans up everything that client owned. |
| `MediaPipelineServerInternal` | Attach and detach: checks state, allows one capture per pipeline and one pipeline per capture, and refuses `setVideoWindow()` while a capture is attached. |
| `CaptureCommit` (at `allSourcesAttached()`) | Video must be clear, the sink must be westerossink, then a new HAL session is created, the sink is configured (§5.2) and admission runs. |
| `CaptureAdmission` | Queries the HAL capabilities, retrying while it reports `SESSION_NOT_READY`. Checks that the pipeline's maximum video size fits. Chooses the slot count: the target `RIALTO_VIDEO_FRAME_CAPTURE_TARGET_SLOTS` (default 3) within the HAL's min/max, and at least 2. Then `createPool()`. |
| `CaptureSessionRuntime` | `acquireCurrentFrame()`/`releaseFrame()` against the HAL. Releases each frame exactly once, closes the server's copies of the FDs after sending, and keeps the "imports are stale" flag if delivery fails. |
| Teardown | On `stop()`, a failure or pipeline destruction, the session is *retired*. It is deleted only when the sink is at NULL and every frame the client holds has been released, so frames the app still holds remain valid. |

## 7. IPC changes

- **New `proto/videoframecapturemodule.proto`** (`VideoFrameCaptureModule`), with RPCs `createVideoFrameCapture`, `destroyVideoFrameCapture`, `getCapabilities`, `getPool`, `acquireCurrentFrame`, `releaseFrame`. An acquire response carries the frame metadata, the plane layout, the colour description and the DMA-BUF FDs labelled with object IDs.
- **`proto/mediapipelinemodule.proto`** adds `attachVideoFrameCapture(session_id, capture_id)` and `detachVideoFrameCapture(session_id)`.
- **The IPC library can now send file descriptors inside nested and repeated messages.** `ipc/common/source/FdFieldWalker` finds every `field_is_fd` field at any depth, on both client and server. The server closes FDs it owns once they are sent and reports a failed send back to the service. `docs/IpcOverview.md` describes this.
- The client and server must be deployed together: the protocol is private and still a draft.

## 8. Client-side import

- **`CaptureCore`, `FrameLease` and `ImportCache`** are shared by GL and Vulkan. They handle the lease (the last reference releases the slot exactly once) and a cache of imports per pool slot, so a reused buffer is not imported again, and they clear the cache when the server says the imports are stale.
- **`GlFrameImporter`.** It creates an `EGLImage` from the DMA-BUF (`EGL_LINUX_DMA_BUF_EXT`) and binds it to a `GL_TEXTURE_EXTERNAL_OES` texture. GL objects are deleted only on the application's context, during a later acquire, or on a temporary shared context at teardown, so releasing a frame never needs a GL context.
- **`VulkanFrameImporter`.** It imports the memory with a DRM format modifier, creates the image, view, YCbCr sampler and conversion, and records the ownership transfer from `VK_QUEUE_FAMILY_FOREIGN_EXT` plus the layout transition on the application's queue.
- `EglLibrary` and `VulkanLibrary` `dlopen` `libEGL.so.1` and `libvulkan.so.1` at run time. `RIALTO_EGL_LIBRARY` and `RIALTO_VULKAN_LIBRARY` override the names.

## 9. How the work was staged (OpenSpec changes)

| Change | What it delivered |
|---|---|
| vfc-api-and-proto-surface | Public header, IMediaPipeline methods and protos, every call failing cleanly |
| vfc-ipc-nested-fd-transfer | FDs inside nested and repeated messages, server-side FD closing |
| vfc-capture-hal-binding | `ICaptureSession` HAL interface, `CaptureHalLibrary` loader, fake HAL for tests |
| vfc-capture-record-validation | Checks on everything the HAL returns |
| vfc-server-capture-registry | Create and destroy, ownership per connection |
| vfc-pipeline-attach-detach | Attach and detach rules, `setVideoWindow()` rule |
| vfc-commit-sink-wiring | Commit at `allSourcesAttached()`, westerossink configuration, rollback |
| vfc-pool-admission | Capabilities, slot count, pool creation |
| vfc-server-acquire-release | Frame delivery and release on the server |
| vfc-session-lifecycle-teardown | Retire, deferred deletion, client disconnect |
| vfc-client-frame-lease | Lease and import cache shared by GL and Vulkan |
| vfc-client-gl-import / vfc-client-vulkan-import | GL and Vulkan importers |
| vfc-spec-v095-alignment | `getCapabilities(out)` returns the status; HAL `SESSION_NOT_READY`; configured PAUSED |
| vfc-spec-v096-alignment | `rdk-*` sink properties renamed to `capture-*`; capabilities request field numbers |
| vfc-spec-v097-alignment | Only `capture-session` is set on the sink |

## 10. Testing

- **Unit tests** cover the client capture core, the GL and Vulkan importers, the IPC layer and `FdFieldWalker`, and on the server the capture validator, commit, admission, IPC module service and registry.
- **Component tests** run the client and server end to end against fakes.
- New test fakes: `tests/common/fakeCaptureHal` (a scriptable SoC HAL), `fakeEgl` and `fakeVulkan`, plus mocks for the new wrappers and the IPC interfaces.
- Real-hardware validation depends on a vendor `lib_capture_hal.so` and a westerossink that supports capture.

## 11. Limitations and future work

### 11.1 V1.1 limits (by design)

| Limit | Where it shows |
|---|---|
| Clear content only | `CaptureCommit` refuses a video source with DRM. The server always reports `supportsProtectedContent = 0`. |
| No HDR | The server always reports `supportsHdr = 0`. |
| One RGBA resource per frame | The server reports `maxResourcesPerFrame = 1`. `RGBA_SEPARATE_ALPHA` is declared but never produced. |
| One capture per pipeline, one pipeline per capture | Attach refuses a second binding. |
| No attach or detach during playback | Only allowed before `allSourcesAttached()` or after `stop()`. |
| No video plane while capturing | `setVideoWindow()` returns `false` while a capture is attached. |
| Visible region assumed to start at (0,0) | If the HAL reports a non-zero origin, the validator logs a warning and delivers the frame, using only the size (open question A21). |
| At least 2 slots | Admission fails if the HAL's `maximumSlots` is below 2 (A3). |
| westerossink only | Capture fails if `RIALTO_PLAYBIN_VIDEO_SINK` selects any other sink. |

### 11.2 Compatibility points for reviewers

- **The capture protocol is a draft and private.** Client and server must ship together. In v0.96 the `GetVideoFrameCaptureCapabilitiesRequest` field numbers changed. Both fields are varints, so mismatched builds misread each other silently instead of failing.
- **The public header is still marked "proposed V1.1".** The v0.95 alignment already made one breaking change: `getCapabilities()` lost its `status` out-parameter. No released application used it. Further spec revisions may change the API again.
- **The HAL ABI follows SoC spec v0.97.** Vendor HALs and westerossink builds have to match that revision. An older westerossink that only has `rdk-capture-session` is refused, because it lacks the `capture-session` property.
- **Rialto has gone beyond the published documents in a few places.** Each one is either reported to the spec authors or awaiting their sign-off:
  - `queueFamilyIndex` in `createVulkanVideoFrameCapture()` (Vulkan cannot report it).
  - The sampler and YCbCr conversion in `VulkanImageResource` (A8).
  - The `VideoFrameCaptureWireStatus` enum name: the interim proto's default value uses an old name that `protoc` rejects.

### 11.3 Not yet verified on hardware

All testing so far uses fakes: `fakeCaptureHal`, `fakeEgl` and `fakeVulkan`. These manual on-target checks are still open in the OpenSpec task lists:

- **Commit and sink state** (`vfc-commit-sink-wiring` 4.2, `vfc-spec-v095-alignment` 5.2, `vfc-spec-v096-alignment` 1.4, `vfc-spec-v097-alignment` 1.6). With the vendor playbin and westerossink, confirm that READY → PAUSED returns `ASYNC` and admission succeeds. Then confirm that the sink stays playbin's `video-sink` and never goes back through NULL.
- **GL import** (`vfc-client-gl-import` 4.2): import an NV12 frame into a real EGL context and sample it.
- **Vulkan import** (`vfc-client-vulkan-import` 6.2): import, sample and tear down with validation layers on, and confirm there are no validation errors and no leaked objects.

The client component tests drive the client against the IPC server stub, not the real server with the fake HAL. End-to-end coverage of the client and server together therefore comes from the server component tests and from on-target runs.

### 11.4 Future work

- **Close out OpenSpec.** Archive the six changes that are still open (GL and Vulkan import, commit/sink wiring, and the v0.95, v0.96 and v0.97 alignments) once their on-target tasks are recorded.
- **Track spec revisions.** Follow later SoC spec and V1.1 proposal revisions, especially A8 (Vulkan resource shape), A21 (crop origin) and the final wire protocol. Then mark the public header as final.
- **Candidates for V2**, which the reserved capability fields and the `RGBA_SEPARATE_ALPHA` layout leave room for:
  - protected-content capture
  - HDR
  - multi-resource (separate alpha) frames
  - attach and detach during playback
  - using a capture and the video plane at the same time

## Appendix: configuration

| Variable | Side | Default | Effect |
|---|---|---|---|
| `RDK_CAPTURE_LIBRARY` | server | `lib_capture_hal.so` | Name or path of the SoC capture HAL |
| `RIALTO_VIDEO_FRAME_CAPTURE_TARGET_SLOTS` | server | 3 | Preferred pool size, kept within the HAL's limits |
| `RIALTO_VIDEO_FRAME_CAPTURE_READY_TIMEOUT_MS` | server | 5000 | Time allowed for the sink to reach READY |
| `RIALTO_VIDEO_FRAME_CAPTURE_PAUSED_TIMEOUT_MS` | server | 5000 | Time allowed for PAUSED, and for HAL `SESSION_NOT_READY` retries |
| `RIALTO_PLAYBIN_VIDEO_SINK` | server | none | Must be unset or `westerossink` for capture |
| `RIALTO_EGL_LIBRARY` | client | `libEGL.so.1` | EGL library override |
| `RIALTO_VULKAN_LIBRARY` | client | `libvulkan.so.1` | Vulkan library override |
