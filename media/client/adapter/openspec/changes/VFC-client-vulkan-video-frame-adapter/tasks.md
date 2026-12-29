# Tasks

## 1. Contracts and build integration

- [ ] 1.1 Integrate R11 raw-frame FD/lease ownership and internal admitted-capacity discovery; verify capture mocks and a no-application-capability-call path provide usable frames and capacity.
- [ ] 1.2 Document the actual platform import matrix, modifier-memory-plane/binding model, enabled device requirements, producer handoff, and caller return ownership/layout; verify evidence exists for each enabled tuple and mark unrepresentable handoffs unsupported.
- [ ] 1.3 Add the proposed factory entry point, resource-owner forward declaration/member after `rawFrame`, and initialized readiness semaphore to the adapter header; verify consumer compilation, frame copies, borrowed-handle documentation, and rebuild scope without changing R4 raw APIs.
- [ ] 1.4 Add Vulkan source/dependency linkage and small injectable dispatch seams to the existing adapter target; integrate tests with an existing runner or register an adapter suite if needed, and verify the chosen target builds without changing GL behavior.

## 2. Validation, capabilities, and import planning

- [ ] 2.1 Implement factory validation and function/physical-device/queue/layout checks; test null arguments, missing functionality, unsupported requested layouts, and documented enabled-logical-device preconditions without claiming retrospective feature introspection.
- [ ] 2.2 Intersect declared tuples with modifier, external-memory, sampled-image, and YCbCr queries; test unsupported formats/modifiers/handle types, dedicated-only memory, disjoint constraints, and no inferred equality of DRM/object/Vulkan plane counts.
- [ ] 2.3 Validate frame mappings/ranges/dimensions and derive explicit modifier layouts using checked arithmetic; add tests for shared/separate/mixed mappings and boundary overflow or invalid metadata.
- [ ] 2.4 Report admitted-bounded concurrency and truthful resource counts with zero HDR/protected flags; verify `SESSION_NOT_READY`, capture failures, and no pool API/application-query prerequisite.

## 3. Memory and sampling resources

- [ ] 3.1 Create external modifier images, query FD/memory requirements, select compatible memory types, and bind the declared whole-image/disjoint aspects; test allocation size/alignment, dedicated allocation, and correct per-plane binding.
- [ ] 3.2 Duplicate borrowed FDs separately for each consuming import and transfer ownership only on successful allocation; use real test descriptors plus Vulkan mocks to verify success/failure, multiple imports of one object, and originals remaining open.
- [ ] 3.3 Create matching YCbCr conversion, views, and samplers with checked matrix/range/siting/filter support; test RGB unknown fields, malformed YUV, unsupported valid conversion, and complete matching conversion chains.
- [ ] 3.4 Populate sampling layout/counts and complete frame views only after success; test multi-planar one-resource RGBA, separate-alpha support or rejection, uniform public format/layout constraints, timestamps, slot index, and full visible-region access through `rawFrame`.
- [ ] 3.5 Add per-stage rollback and exact status mapping tests; verify caller output is unchanged and only unconsumed duplicates are closed on import failure.

## 4. Asynchronous readiness and queue contract

- [ ] 4.1 Record platform-valid ownership/layout barriers and submit with a per-acquisition binary semaphore and private fence; test source/destination family/layout/stage/access choices against declared tuples, submit failure, and no fabricated `UNDEFINED` content-preserving transition.
- [ ] 4.2 Return a semaphore only after successful submit and document one consuming wait across all frame copies; test distinct signals per acquisition/cache hit, copied-frame shared ownership, null only for proven no-work readiness, and no re-signal of an in-use binary semaphore.
- [ ] 4.3 Document application serialization with all host accesses to the supplied queue and required post-use handback; test adapter-local serialization without claiming it protects unrelated application submissions and reject unsupported handoff contracts.
- [ ] 4.4 Retain command buffers/pools, synchronization objects, raw frames, and imports until private submission completion; test failure after submit, delayed fence completion, no early destruction/release, and no hidden queue submissions from frame destructors.

## 5. Cache and completion-aware lifetime

- [ ] 5.1 Implement per-frame shared resource owners separately from reusable imports and completion-collector state; test copied frames, arbitrary-thread destruction, acyclic ownership, and cache entries retaining no raw leases.
- [ ] 5.2 Implement full allocation/layout/colour/binding compatibility and flush generations; test changed FD numbers, reused slots, colour-only changes, invalidation with failed import, and retained old imports excluded from the new generation.
- [ ] 5.3 Bound reusable entries by admitted capacity and evict only unused resources; test exact-capacity boundaries, pinned retired excess entries, and fresh lease/readiness state on cache hits.
- [ ] 5.4 Clean up samplers/views/conversions/images/memory and readiness/command resources in valid dependency order after use; test application-complete frame release, private-fence completion, device-loss paths, and no destruction of caller devices/queues.
- [ ] 5.5 Document device lifetime, immutable borrowed handles, one-wait semantics, immutable-sampler descriptor requirements, GPU-complete frame retention, and supported return state; verify no unconditional `vkDeviceWaitIdle()` or early raw lease release substitutes for these contracts.

## 6. Integration verification

- [ ] 6.1 Run the adapter tests through the runner integrated in task 1.4 and relevant existing client tests; verify Vulkan linkage, factory resolution, FD cleanup, and unchanged GL/raw-client behavior.
- [ ] 6.2 On the declared platform with validation layers, verify every claimed tuple/binding arrangement and colour conversion with real DMA-BUF sampled output; do not treat mock capability queries as vendor conformance.
- [ ] 6.3 Verify asynchronous readiness waits, application fan-out across copied frames, shared-queue host synchronization, and required external ownership handback with real GPU submissions and completion fences.
- [ ] 6.4 Verify cache invalidation/colour changes while older frames remain retained, stable original FD ownership, eventual R11 lease release, and device-valid cleanup after adapter/frame destruction in supported lifetime order.

## Workflow follow-up

- This change currently contains proposal/design/tasks only. Add the declared `video-frame-capture-vulkan-adapter` delta specification and change metadata before expecting full strict OpenSpec change validation.
- R11 owns raw descriptor transport and token release; R12 GL/EGL implementation remains separate.
- Archive after implementation, target-platform evidence, and required review.
