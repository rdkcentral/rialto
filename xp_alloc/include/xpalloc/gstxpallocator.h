#ifndef GST_XP_ALLOCATOR_H
#define GST_XP_ALLOCATOR_H

#include <gst/gst.h>
#include "xpalloc.h"

G_BEGIN_DECLS

#define GST_TYPE_XP_ALLOCATOR (gst_xp_allocator_get_type())
G_DECLARE_FINAL_TYPE(GstXPAllocator, gst_xp_allocator, GST, XP_ALLOCATOR, GstAllocator)

/* Proposed binding. Copy the stream config and retain the pool internally.
 * Use gst_buffer_new_allocate() for direct input. Maps acquire scoped access.
 * Final memory unref drops the local reference if the wrapper still owns it. */
GstAllocator *gst_xp_allocator_new(XPClient *client, const XPStreamConfig *stream);

/* WrapHandle adopts one existing reference and its visible range on success.
 * No map is needed. A second owning wrapper requires another local reference. */
XPStatus gst_xp_allocator_wrap_handle(GstXPAllocator *allocator, XPHandle handle,
                                      GstMemory **out_memory);

/* ExtractHandle detaches one existing reference immediately. Neither the
 * local reference count nor service ownership changes. The wrapper can be
 * destroyed immediately and can no longer map or release this allocation.
 * Require an exclusive buffer and memory block with no maps or dependents.
 * On rejection the original memory is unchanged. Both operations below
 * return the visible allocation-relative range without mapping the payload. */
XPStatus gst_xp_allocator_extract_handle(GstBuffer *buffer, guint index, XPHandle *handle,
                                         uint64_t *offset, uint64_t *length);

/* Non-owning inspection for a read loan. Keep memory alive through export.
 * Never unref or transfer the inspected handle. */
XPStatus gst_xp_allocator_peek_handle(GstMemory *memory, XPHandle *handle,
                                      uint64_t *offset, uint64_t *length);

G_END_DECLS
#endif
