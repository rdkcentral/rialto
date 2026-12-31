# Design

## Context

See [proposal.md](./proposal.md) for the motivation and scope. The R2 design in `VideoFrameCaptureServerDesign.md` assigns the HAL interface, dynamic-library loading, and capture-session lifetime to Rialto's wrapper layer. The current wrapper tree has established interface/implementation and factory patterns, but no capture-HAL wrapper. R5 will consume this boundary; it must not own or load the vendor library directly.

The SDD does not name the vendor shared object or its exported factory symbol. Implementation must use the HAL provider's documented ABI rather than infer either value.

## Goals / Non-Goals

**Goals:**
- Keep the server-facing capture-session contract independent of vendor headers.
- Defer library loading until a capture-session creation request.
- Make the wrapper the owner of the library handle and session lifetime.
- Preserve the existing wrapper build and packaging model.

**Non-Goals:**
- Implement `VideoFrameCapture`, capture IPC, or server/pipeline routing (R5).
- Bind the session to a GStreamer sink or admit a capture pool (R7/R8).
- Define or change the public Rialto API, protobuf contract, or client behavior.
- Add a new pkg-config package.

## Decisions

### D1: Put the session contract in the wrapper interface layer

Move `ICaptureSession` into `wrappers/interface` and expose the HAL-library/session creation abstraction through the wrapper layer. Server code consumes these Rialto-owned interfaces and does not include vendor headers.

This keeps the vendor boundary consistent with existing wrapper interfaces and allows server tests to provide mocks. Keeping the interface in the server tree would make the HAL dependency harder to share with the sink setup path and would not satisfy the R2 ownership boundary.

The R2 checkout has no existing capture-session header or capture consumers to
relocate. Task 1.1 therefore introduces the contract directly in
`wrappers/interface`, using the RDKEMW-28972 header as the agreed starting point.
Its HAL readiness value is named `CAPABILITIES_NOT_AVAILABLE_YET` at the existing
numeric position, and admission documentation uses configured READY rather than
PAUSED. Vendor implementations must rebuild against this header revision.
`ICaptureHalLibrary::createSession()` is the only loading operation; the older
loading `isAvailable()` probe is not exposed, preserving session-request-only
loading. Loader implementation and factory definitions remain subsequent tasks.

### D2: Load the HAL only from an explicit session-creation request

The wrapper's concrete library implementation resolves the provider's documented factory entry point when a caller requests a session. Do not load or resolve the capture HAL from static initialization or normal Rialto startup.

This avoids making capture support a startup dependency for playback that never requests capture. Eager loading was rejected because it couples all Rialto startup to the optional HAL's availability.

### D3: Couple library ownership to live session ownership

Represent the loaded-library state with RAII ownership retained by every live session wrapper. Destroy the vendor session before releasing the ownership that can unload its library. When multiple sessions share a loaded library, releasing one session must not unload the library while another session remains alive.

This prevents calls through an unloaded vendor function table, including when a server capture session is retained beyond source or pipeline teardown. A process-global raw handle with unrelated session ownership was rejected because it makes teardown ordering implicit and difficult to test.

### D4: Keep load and create failures explicit

If loading the library, resolving the required factory, or creating a vendor session fails, the wrapper returns the repository-standard explicit failure result and no usable session. Do not manufacture a placeholder session or silently disable requested capture.

This lets the server apply the SDD's attach failure behavior. The exact vendor library name and factory symbol come from the provider ABI; the wrapper does not invent fallback symbols.

### D5: Extend the existing wrapper build without adding package metadata

Add the interface, implementation, and mocks to the existing wrapper target and install/interface rules. Keep `CMAKE_DL_LIBS` or equivalent dynamic-loader linkage scoped to the wrapper build as required. Do not add a separate pkg-config file for the relocated interface.

## Risks / Trade-offs

- **Library unloaded before a session is destroyed** → Make the session wrapper retain shared ownership of the loaded-library state and verify the destruction order by review.
- **Optional HAL is unavailable on a device** → Load only when requested and propagate the failure explicitly; ordinary startup without capture remains unaffected.
- **Vendor ABI differs across supported platforms** → Resolve the library and factory using the provider's documented ABI and keep platform-specific details behind the wrapper.
- **Wrapper implementation is not unit-tested** → Wrappers are hard to unit-test, so none are required. Keep the implementation thin, expose it through mockable interfaces so server tests cover consumers, and verify loading on a target device.

## Migration Plan

1. Move the capture-session declaration into the wrapper interface layer and update dependent includes.
2. Add the wrapper library/session abstraction and concrete lazy-loading implementation using the provider ABI.
3. Update wrapper source lists, link configuration, and test doubles without changing pkg-config metadata.
4. Build the Rialto wrapper target and verify downstream server code can consume the wrapper interface without vendor-header includes.

Rollback consists of reverting the wrapper interface and loader changes together; no public client or IPC migration is required.
