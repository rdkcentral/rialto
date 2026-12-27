# xp_alloc

**Design review · Revision 22**

The first milestone is to let DRM read the compressed sample written by
the application without copying the payload through Rialto. The second
adds secure output from DRM to the hardware decoder.

Start with the [architecture overview](xpalloc-architecture.md) or its
[seven-page PDF](xpalloc-architecture.pdf) for the decisions and open questions.

| Document | What to review | Offline HTML |
|---|---|---|
| [Architecture](xpalloc-architecture.md) | Data flow, ownership and the two secure provider options | [Overview](xpalloc-architecture.html) |
| [Design](xpalloc-design.md) | Allocation, transfer, borrow, retry and the HAL boundary | [Design with diagrams](xpalloc-design.html) |
| [Implementation and verification](xpalloc-implementation.md) | Interface responsibilities, integration milestones and test cases | [Engineering companion](xpalloc-implementation.html) |

## Proposed interfaces

| Header | Responsibility |
|---|---|
| [xpalloc.h](include/xpalloc/xpalloc.h) | Native C API for pools, handles, references and mappings |
| [gstxpallocator.h](include/xpalloc/gstxpallocator.h) | GStreamer wrapper around the C API |
| [xpalloc_ipc.h](include/xpalloc/xpalloc_ipc.h) | Transfer and borrow tickets, import, cancellation and return |
| [xpalloc_service.h](include/xpalloc/xpalloc_service.h) | Client connection and allocation service |
| [xpalloc_provider.h](include/xpalloc/xpalloc_provider.h) | Memory provider and pool contracts |
| [xpalloc_shared_table.h](include/xpalloc/xpalloc_shared_table.h) | Internal layout and checks for the shared control table |

## Standalone harness

The engineering companion describes experiments in a separate workspace
where `xpalloc-poc/` and `include/xpalloc/` sit side by side. Its test
commands require that harness. External source paths and line numbers
refer to the checkouts used for the review.

This directory contains the design and proposed headers only. The Rialto
build and runtime are unchanged.
