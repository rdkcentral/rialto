# Tasks

## 1. Platform contracts and build integration

- [ ] 1.1 Integrate R11 raw-frame FD/lease ownership and admitted-capacity discovery; verify capture mocks expose complete frames and capability discovery works without an application raw-capability call.
- [ ] 1.2 Document the actual platform support matrix for fourcc/modifier, plane/object mapping, colour interpretation, EGL import, and external sampling with vendor/target evidence; verify no example tuple is enabled solely because it appears in the SoC specification.
- [ ] 1.3 Add the proposed resource-owner member/forward declaration and borrowed-texture ownership documentation in the GL adapter header; verify consumer compilation, copied-frame ownership, and the required rebuild scope without changing the raw public API.
- [ ] 1.4 Add private injectable EGL/GL seams and required dependency discovery/linkage to `RialtoAdapter`; integrate adapter tests with an existing client test runner, or register an adapter suite if separation is required, and verify the chosen test target builds.

## 2. Factory, capabilities, and input validation

- [ ] 2.1 Implement the factory and runtime entry-point/extension checks; add tests for null arguments, missing required functions/extensions, valid supplied context, and incorrect current display/context without off-context GL calls.
- [ ] 2.2 Intersect platform declarations with actual DMA-BUF format/modifier queries, including external-only support; add tests for advertised-but-undeclared and declared-but-runtime-unsupported tuples.
- [ ] 2.3 Implement metadata/object/plane/range and EGL-attribute representability checks; add focused tests for shared/separate/mixed mappings, overflow/narrowing boundaries, invalid FDs, missing objects, and unsupported valid layouts.
- [ ] 2.4 Implement truthful capabilities using admitted capacity, implemented sampling-resource counts, and zero HDR/protected flags; verify `SESSION_NOT_READY`, capture failures, and no fabricated universal-format support.

## 3. Transactional image and texture import

- [ ] 3.1 Build exact per-plane EGL attributes and explicit YUV hints from each acquired frame; add attribute-matching tests for modifier high/low words, shared FD reuse, offsets/strides, RGB unknown colour fields, and all declared YUV interpretations.
- [ ] 3.2 Create EGL images and external textures with valid sampling parameters while preserving caller GL state; test correct DMA-BUF image context arguments, binding restoration, and texture-before-image rollback at each injected failure stage.
- [ ] 3.3 Populate complete GL frame views and resource layout/counts only after success; test one-resource multi-plane RGBA sampling, explicitly supported separate alpha or `UNSUPPORTED`, slot-based frame index, timestamps, padded backing, and visible-region access through the retained raw frame.
- [ ] 3.4 Preserve capture statuses and classify actual import errors; test malformed input, unsupported conversion, retryable allocation failure, fatal driver failure, unchanged output on failure, raw lease unwind, and no closure of borrowed raw FDs.

## 4. Cache and frame/resource ownership

- [ ] 4.1 Implement per-acquisition resource owners pinning graphics entries independently of raw leases; test shared `GLVideoFrame` copies, final owner destruction before raw-frame destruction, arbitrary-thread unpin queueing, and cache entries retaining no raw frames.
- [ ] 4.2 Implement full allocation/layout/colour compatibility keys scoped to capture/share group; test FD-number changes with stable identity, slot reuse, same-ID colour/layout changes, and independent adapters.
- [ ] 4.3 Apply invalidation before cache lookup and preserve generation changes even on failed import; test reused numeric IDs after flush, pinned older imports, and no restoration of invalidated entries.
- [ ] 4.4 Enforce the admitted reusable-entry bound and evict only unused imports; test exact-capacity boundaries, temporarily excess retired pinned entries, cache-hit new raw-frame retention, and no extra lease release on eviction.
- [ ] 4.5 Document the application GPU-completion and immutable borrowed-handle contract; verify a retained frame keeps raw FD/lease and graphics resources alive until the application's simulated completion and final release.

## 5. Context-safe deferred cleanup

- [ ] 5.1 Implement allocation-safe retirement/unpin queueing with no EGL/GL calls in resource-owner destructors; test non-context-thread destruction and injected queue-allocation/resource failure without exceptions or unsafe deletion.
- [ ] 5.2 Drain opportunistically on valid-context imports and directly on adapter destruction when the supplied context is current; verify no deletion of pinned imports and texture-before-image cleanup outside the queue mutex.
- [ ] 5.3 Implement helper-thread shared-context cleanup using compatible client API/version/configuration and surfaceless or pbuffer fallback; test setup failure at each stage, helper unbinding/destruction, thread join, and no transfer/destruction of application-owned EGL state.
- [ ] 5.4 Log incomplete cleanup if both context paths fail, distinguishing share-group texture lifetime from display-scoped EGL-image lifetime; test zero off-context deletion calls and no success-shaped drain result or silent handle loss.
- [ ] 5.5 Update directly related adapter documentation for required frame-before-adapter-before-context/display teardown ordering and fallback limitations; verify destructor tests follow that order.

## 6. Integration verification

- [ ] 6.1 Run the adapter tests through the registered runner from task 1.4 and the relevant existing client suite; verify capture-disabled/raw-client behavior remains unchanged and normal adapter linkage resolves EGL/GLES symbols.
- [ ] 6.2 On the declared platform, verify every supported tuple and colour case with real DMA-BUF external sampling and expected RGB(A) output, including shared/separate/mixed object mappings actually claimed by the matrix.
- [ ] 6.3 Use application fences or equivalent real GPU synchronization to verify retained-frame safety, flush/colour-change cache behavior, and release after GPU completion; verify descriptor validity and no adapter-owned close of raw-frame FDs.
- [ ] 6.4 Verify real destructor cleanup with the supplied context current, helper shared context/surfaceless, and pbuffer fallback; capture diagnostics for unsupported cleanup paths rather than claiming mock-only driver conformance.

## Workflow follow-up

- This change currently contains proposal/design/tasks only. Add its declared `video-frame-capture-gl-adapter` delta specification and change metadata before expecting full strict OpenSpec change validation.
- R13 Vulkan import and R11 raw lease/descriptor transport remain separate tasks.
- Archive after implementation, target-platform evidence, and required review.
