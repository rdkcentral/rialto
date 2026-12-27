#ifndef XPALLOC_IPC_H
#define XPALLOC_IPC_H

#include "xpalloc.h"

#ifdef __cplusplus
extern "C" {
#endif

/* IPC adapters serialize every ticket field unchanged. A ticket is a
 * single-use claim. Peer identity comes from the authenticated connection. */
typedef enum
{
    XP_EXPORT_TRANSFER,
    XP_EXPORT_BORROW
} XPExportMode;

typedef struct
{
    XPHandle handle;
    uint64_t offset; /* Allocation-relative, never pool-relative. */
    uint64_t length;
    uint64_t id;    /* Fresh for each export within an epoch. */
    uint64_t epoch; /* Allocator instance generation. Rejects old tickets if
                     * a restart reuses handle and export IDs. Set by the host. */
    XPExportMode mode;
} XPTransfer;

/* Both exports issue a ticket without mapping or copying bytes. The caller
 * sends it over IPC. TRANSFER consumes the sender's sole local reference.
 * BORROW keeps ownership and suspends the sender's access until return or
 * cancellation. An active map blocks either export. On rejection the sender
 * retains the reference. Reconcile uncertain delivery before retrying.
 *
 * xp_export_handle exports the full range currently authorized for handle. */
XPStatus xp_export_handle(XPClient *client, XPHandle handle, XPExportMode mode, XPTransfer *out);

/* Limit the receiver to length bytes starting at offset from the original
 * allocation start. The nonempty range must fit within the sender's range.
 * TRANSFER moves ownership of the entire allocation, including responsibility
 * for releasing it. The sender retains no separate prefix or suffix. */
XPStatus xp_export_range(XPClient *client, XPHandle handle, uint64_t offset, uint64_t length,
                         XPExportMode mode, XPTransfer *out);

/* Import once, without mapping. Only the sender can cancel before import.
 * Successful TRANSFER cancellation restores the original range and reference.
 * For BORROW, return this exact ticket after all reads, including on failure.
 * Unmapping alone does not return the loan. */
XPStatus xp_import_handle(XPClient *client, XPTransfer ticket, XPHandle *out);
XPStatus xp_cancel_export(XPClient *client, XPTransfer ticket);
XPStatus xp_return_handle(XPClient *client, XPTransfer ticket);

#ifdef __cplusplus
}
#endif
#endif
