#ifndef XPALLOC_H
#define XPALLOC_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* The host supplies a connected client for an allocator instance. Share it
 * within the process and keep it alive until all local objects close.
 * A handle is meaningful only within the allocator instance that issued it. */
typedef struct XPClient XPClient;
typedef struct XPPool XPPool;
typedef struct XPMapping XPMapping;
typedef uint64_t XPHandle;

typedef enum
{
    XP_OK,
    XP_INVALID,
    XP_STALE,
    XP_DENIED,
    XP_BUSY,
    XP_NO_SPACE,
    XP_DISCONNECTED,
    XP_UNSUPPORTED
} XPStatus;

typedef enum
{
    XP_AUDIO,
    XP_VIDEO,
    XP_SUBTITLE,
    XP_METADATA,
    XP_DATA, /* General-purpose byte buffers. */
    XP_OTHER
} XPMediaKind;

typedef struct
{
    uint32_t channels;
    uint32_t sample_rate_hz;
    uint32_t bits_per_sample; /* Per channel, when known. */
} XPAudioConfig;

typedef struct
{
    uint32_t max_width;
    uint32_t max_height;
} XPVideoConfig;

/* Pool sizing hints. Zero means unknown for each numeric hint. Select the
 * union member by kind. Other kinds ignore the union and need only kind
 * when the peak bitrate is unknown, e.g. {.kind = XP_DATA} in C. */
typedef struct
{
    XPMediaKind kind;
    uint32_t peak_bitrate_bps; /* Peak rate of the buffered bytes in bits/s. */
    union
    {
        XPAudioConfig audio; /* XP_AUDIO */
        XPVideoConfig video; /* XP_VIDEO */
    };
} XPStreamConfig;

typedef enum
{
    XP_READ,
    XP_WRITE,
    XP_READ_WRITE
} XPMapMode;

/* Initialize output handles to zero and object pointers to NULL. Each
 * allocation grants one local reference. Copying a handle grants none.
 * Closing the pool stops new allocations. Outstanding handles remain valid. */
XPStatus xp_open_pool(XPClient *client, const XPStreamConfig *stream, XPPool **out);
void xp_close_pool(XPPool **pool);
XPStatus xp_allocate(XPPool *pool, uint64_t size, XPHandle *out);
XPStatus xp_ref(XPClient *client, XPHandle handle);
XPStatus xp_unref(XPClient *client, XPHandle handle);

/* Query the authorized allocation-relative offset and length without mapping.
 * xp_map returns the start of that range. xp_map_range takes an absolute
 * offset within the allocation, even after importing a smaller range.
 * Mappings pin storage until unmap. Borrowed input is read-only. */
XPStatus xp_get_range(XPClient *client, XPHandle handle, uint64_t *offset, uint64_t *length);
XPStatus xp_map(XPClient *client, XPHandle handle, XPMapMode mode, XPMapping **out);
XPStatus xp_map_range(XPClient *client, XPHandle handle, uint64_t offset, uint64_t length,
                      XPMapMode mode, XPMapping **out);
const void *xp_data(const XPMapping *mapping);
void *xp_writable_data(XPMapping *mapping);
uint64_t xp_size(const XPMapping *mapping);
XPStatus xp_unmap(XPMapping **mapping);

#ifdef __cplusplus
}
#endif
#endif
