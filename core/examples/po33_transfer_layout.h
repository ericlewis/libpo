#ifndef PO33_TRANSFER_LAYOUT_H
#define PO33_TRANSFER_LAYOUT_H

#include "po33.h"
#include <stdio.h>

typedef struct po33_transfer_layout {
  unsigned selector;
  size_t remaining;
  size_t first_crossing;
} po33_transfer_layout_t;

static int po33_check_sample_packet(const po_packet_t *packet, void *user) {
  po33_transfer_layout_t *layout = user;
  if (layout->first_crossing)
    return 0; /* Keep validating the full frame before reporting the first risk. */
  if (packet->tag_code == PO33_TAG_SOUND_SELECT) {
    layout->remaining = 0;
    if (packet->payload_len == 1) {
      layout->selector = packet->payload[0];
      layout->remaining = PO33_SOUND_HEADER_BYTES + PO33_POOL_ALLOCATION_BLOCK_BYTES;
    }
  } else if (packet->tag_code == PO33_TAG_SOUND_DATA && layout->remaining) {
    if (packet->payload_len > layout->remaining)
      layout->first_crossing = packet->offset;
    else if (packet->payload_len == layout->remaining)
      layout->remaining = PO33_POOL_ALLOCATION_BLOCK_BYTES;
    else
      layout->remaining -= packet->payload_len;
  }
  return 0;
}

/* A wire-valid packet can still straddle a device allocation boundary.
 * Preserve existing packetization and keep the diagnostic off stdout. */
static int po33_check_transfer_layout(const uint8_t *frame, size_t bytes,
                                      po33_decode_result_t *result) {
  po33_transfer_layout_t layout = {0};
  if (po33_frame_parse(frame, bytes, po33_check_sample_packet, &layout, result) != PO_OK ||
      !result->done || result->frame_bytes != bytes)
    return 0;
  if (layout.first_crossing)
    fprintf(stderr,
            "Warning: sample packet for selector %u at frame offset %zu crosses a %u-byte "
            "block boundary. A PO-33 may store incorrect samples even if it displays End.\n",
            layout.selector, layout.first_crossing, PO33_POOL_ALLOCATION_BLOCK_BYTES);
  return 1;
}

#endif
