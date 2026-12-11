#ifndef PO_CAPTURE_H
#define PO_CAPTURE_H
#include "po_stereo.h"
#include "po_frame_report.h"
/* Hosted WAV/file allocation adapter; not part of the freestanding API. */
typedef struct po_audio {
  float *samples; /* Interleaved; channel values are never combined. */
  size_t frames;
  uint32_t rate;
  uint16_t channels;
} po_audio_t;
/* Read nonempty mono/stereo PCM16/24/32 or float32 WAV, including extensible
 * WAV, at 8000..192000 Hz. Samples must be finite; no clipping or normalization
 * is applied beyond integer PCM scaling. Output must be empty. Failure leaves
 * it empty; caller frees samples after success. Speaker-position metadata is
 * not interpreted: returned channels retain their original interleaved order. */
int po_audio_read(const char *path, po_audio_t *out);

typedef struct po_capture {
  float *samples;
  size_t frames;
  uint32_t rate;
} po_capture_t;
/* Stereo modem capture: 32000..192000 Hz, at least half a second.
 * Output must be empty. Caller frees samples after a successful read. */
int po_capture_read(const char *path, po_capture_t *out);
/* As above, with a static source encoding name on success, NULL on failure. */
int po_capture_read_format(const char *path, po_capture_t *out, const char **encoding);
/* Hosted scanner. Initialize an empty scanner once per recording and destroy
 * after both orders. Use only initialized scanners for searches and swaps.
 * Copy first for chronological iteration. Finish all iterations before
 * swapping. The next search overwrites the borrowed wire buffer. */
typedef struct po_capture_scan {
  po_stereo_candidates_t first;
  uint8_t *nibbles, *wire;
  size_t capacity;
} po_capture_scan_t;

int po_capture_scan_init(po_capture_scan_t *scan, const po_capture_t *capture,
                         po_stereo_channel_order_t order);
void po_capture_scan_swap(po_capture_scan_t *scan);
void po_capture_scan_destroy(po_capture_scan_t *scan);
/* Return wire length or zero. The raw search keeps the one-shot alignment
 * preference. The family search follows the retry policy described below. */
size_t po_capture_scan_raw(po_capture_scan_t *scan);
size_t po_capture_scan_family(po_capture_scan_t *scan, po_frame_family_t family);

int po_capture_decode(const po_capture_t *capture, po_stereo_channel_order_t order,
                      uint8_t **out_wire, size_t *out_length);
/* Prefer the first complete checksum-valid frame for family in capture order.
 * If none validates, return the first preamble candidate for parser diagnostics.
 * Never select by equality to a reference, stitch transfers or repair bytes.
 * Returns raw wire through the remaining capture, including trailing bytes;
 * callers must parse for completion and exact frame length. Caller frees wire.
 * Output pointers are required and cleared on failure. */
int po_capture_decode_for_family(const po_capture_t *capture, po_stereo_channel_order_t order,
                                 po_frame_family_t family, uint8_t **out_wire, size_t *out_length);
#endif
