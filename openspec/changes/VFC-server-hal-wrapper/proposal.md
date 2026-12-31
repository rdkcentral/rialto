# Proposal

## Why

The Video Frame Capture server needs a stable way to create and own vendor capture sessions without depending directly on vendor HAL headers or loading the capture library during normal Rialto startup. R2 establishes that wrapper boundary so the server implementation can use capture sessions while their library and session lifetimes remain correctly managed.

## What Changes

- Relocate the capture-session contract into the Rialto wrapper interface layer.
- Add a wrapper-owned HAL library/session interface that loads the vendor implementation only when capture is requested.
- Keep the loaded library alive for as long as any session created from it can still be used, and report load or session-creation failures explicitly.
- Update wrapper build rules and test doubles for the new contract. Wrapper implementations are not unit-tested, as they are hard to test; server tests use the mocks.
- Do not add a new pkg-config file or change the public Rialto client API or IPC protocol.

## Capabilities

### New Capabilities

- `video-frame-capture-hal`: Provides Rialto server components with a vendor-isolated, lazily created capture HAL session whose library lifetime is tied to its live sessions.

### Modified Capabilities

None.

## Impact

Affected areas are `wrappers/interface`, wrapper implementation and build files, and wrapper mocks. The change is a prerequisite for the R5 Video Frame Capture server implementation. It does not change public client headers, protobuf messages, or package metadata.
