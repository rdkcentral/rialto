# Tasks

## 1. Wrapper Contract

- [ ] 1.1 Define the Rialto-owned capture-session and HAL-library interfaces in `wrappers/interface`, relocate the session contract, and update consumers; verify the interfaces compile without server code including vendor HAL headers.
- [ ] 1.2 Add or update wrapper test doubles for the new interfaces; verify the test doubles compile and can inject HAL load/session-creation outcomes.

## 2. Lazy Loading and Session Lifetime

- [ ] 2.1 Implement the wrapper loader using the HAL provider's documented library and factory ABI, loading only on a session-creation request; add unit tests proving no eager load and explicit failure for unavailable library, missing factory, and failed session creation.
- [ ] 2.2 Make each live session retain the loaded-library state until after vendor-session destruction; add unit tests proving releasing one of multiple sessions does not unload the library and the final session is destroyed before unload.

## 3. Build Integration

- [ ] 3.1 Register wrapper sources, include paths, and dynamic-loader linkage in the existing wrapper target; run the wrapper unit-test target and native wrapper build, and verify no new pkg-config file is introduced.
- [ ] 3.2 Build a downstream server consumer against the wrapper interface and verify the HAL lifetime and failure tests pass with the production wrapper implementation.
