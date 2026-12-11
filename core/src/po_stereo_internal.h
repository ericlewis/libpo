#ifndef PO_STEREO_INTERNAL_H
#define PO_STEREO_INTERNAL_H
#include "po_stereo.h"

/* Each nibble stores one two-bit phase difference from each channel.
 * Swap only after timing recovery so both orders use the same pilot, even
 * when the compiler contracts part of the power sum into a fused operation. */
static inline void po_stereo_swap_dibits(uint8_t *nibbles, size_t count) {
  for (size_t i = 0; i < count; ++i)
    nibbles[i] = (uint8_t)(((nibbles[i] & 3u) << 2) | (nibbles[i] >> 2));
}

static inline uint8_t po_stereo_packed_byte(const uint8_t *nibbles, size_t index, size_t parity) {
  return (uint8_t)(nibbles[2 * index + parity] | (nibbles[2 * index + parity + 1] << 4));
}

/* Caller has checked that a complete 4096-byte preamble fits at start. */
static inline int po_stereo_counter_matches(const uint8_t *nibbles, size_t start) {
  if (po_stereo_packed_byte(nibbles, 4092, start) != 0x4d ||
      po_stereo_packed_byte(nibbles, 4093, start) != 0xb8 ||
      po_stereo_packed_byte(nibbles, 4094, start) != 0x16 ||
      po_stereo_packed_byte(nibbles, 4095, start) != 0x5d)
    return 0;
  for (size_t j = 0; j < 4092; ++j)
    if (po_stereo_packed_byte(nibbles, j, start) != (uint8_t)j)
      return 0;
  return 1;
}

/* Preserve the one-shot API's even-before-odd alignment preference.
 * The candidate iterator instead walks both alignments in time order. */
static inline po_status_t po_stereo_find_frame(const uint8_t *nibbles, size_t count, uint8_t *out,
                                               size_t capacity, size_t *out_len) {
  size_t parity;
  if (count < 8192)
    return PO_ERR_FRAME;
  for (parity = 0; parity < 2; ++parity) {
    size_t length = (count - parity) / 2u, i;
    for (i = 4092; i + 4 <= length; ++i) {
      size_t start = i - 4092;
      if (po_stereo_counter_matches(nibbles, 2 * start + parity)) {
        *out_len = length - start;
        if (capacity < *out_len)
          return PO_ERR_BUFFER_TOO_SMALL;
        for (size_t j = 0; j < *out_len; ++j)
          out[j] = po_stereo_packed_byte(nibbles, start + j, parity);
        return PO_OK;
      }
    }
  }
  return PO_ERR_FRAME;
}

#endif
