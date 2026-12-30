# Tasks

## 1. Wrapper Contract

- [x] 1.1 Define the Rialto-owned capture-session and HAL-library interfaces in `wrappers/interface`, relocate the session contract, and update consumers; verify the interfaces compile without server code including vendor HAL headers.
- [x] 1.2 Add or update wrapper test doubles for the new interfaces; verify the test doubles compile and can inject HAL load/session-creation outcomes.

## 2. Lazy Loading and Session Lifetime

- [ ] 2.1 Implement the wrapper loader using the HAL provider's documented library and factory ABI, loading only on a session-creation request and report explicit failure for unavailable library, missing factory, and failed session creation. No wrapper unit tests are required.
- [ ] 2.2 Make each live session retain the loaded-library state until after vendor-session destruction and unload it only after the last session is destroyed. No wrapper unit tests are required.

## 3. Build Integration

- [ ] 3.1 Register wrapper sources, include paths, and dynamic-loader linkage in the existing wrapper target; run the native wrapper build, and verify no new pkg-config file is introduced.
- [ ] 3.2 Build a downstream server consumer against the wrapper interface and verify it compiles against the production wrapper implementation and that server tests using the wrapper mocks pass.
