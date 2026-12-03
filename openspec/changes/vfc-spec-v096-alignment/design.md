# Design

## Context

v0.95 alignment (`vfc-spec-v095-alignment`) already set the four properties in the order v0.96 needs: the session first, then codec, width and height, all before the sink leaves NULL.

## Decisions

### D1. Rename only, with no fallback to the old names

The property check and the setters use the new names only. *Alternative:* try the `rdk-` names when the new ones are missing. Rejected: no `rdk-` name may remain, and no released vendor sink needs it.

### D2. `capture-codec`, not `codec`

All the capture properties share the `capture-` prefix. This is the user's decision; the v0.96 text still says `codec`.

### D3. Field numbers follow the interim proto

Rialto's earlier numbering (`api = 1`, `capture_id = 2`) was its own addition and was never released. A unit test pins the encoded bytes, because a swap would be misread and not rejected.

## Risks

- [A client and server from different builds] → Deploy them together (D3).
- [A vendor sink that implements v0.96 literally, with `codec`] → The commit fails with a log naming `capture-codec`.
