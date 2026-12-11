#include "po_capture.h"
#include "../src/po_stereo_internal.h"
#include "po33.h"
#include "po35.h"
#include "po_wav_internal.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint16_t le16(const uint8_t *p) {
  return (uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8);
}

static uint32_t le32(const uint8_t *p) {
  return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int read_audio(const char *path, po_audio_t *out, const char **encoding) {
  FILE *fp;
  po_audio_t audio = {0};
  if (out == NULL)
    return 0;
  *out = (po_audio_t){0};
  if (path == NULL)
    return 0;
  fp = fopen(path, "rb");
  uint8_t *file = NULL;
  const uint8_t *pcm = NULL;
  long length;
  size_t size, pos, pcm_size = 0, width;
  uint16_t format = 0, channels = 0, bits = 0, block_align = 0;
  uint32_t rate = 0;
  int ok = 0;
  if (!fp)
    return 0;
  if (fseek(fp, 0, SEEK_END) || (length = ftell(fp)) < 12 || fseek(fp, 0, SEEK_SET))
    goto cleanup;
  size = (size_t)length;
  file = (uint8_t *)malloc(size);
  if (!file || fread(file, 1, size, fp) != size || memcmp(file, "RIFF", 4) ||
      memcmp(file + 8, "WAVE", 4) || le32(file + 4) < 4 || (size_t)le32(file + 4) > size - 8)
    goto cleanup;
  /* Bytes following RIFF are not chunks belonging to this waveform. */
  size = (size_t)le32(file + 4) + 8;
  for (pos = 12; pos <= size - 8;) {
    const uint8_t *chunk = file + pos;
    size_t chunk_size = le32(chunk + 4);
    if (chunk_size > size - pos - 8)
      goto cleanup;
    if (!memcmp(chunk, "fmt ", 4) && chunk_size >= 16) {
      format = po_wav_encoding(chunk + 8, chunk_size);
      channels = le16(chunk + 10);
      rate = le32(chunk + 12);
      block_align = le16(chunk + 20);
      bits = le16(chunk + 22);
      if (format == 0)
        goto cleanup;
    } else if (!memcmp(chunk, "data", 4)) {
      pcm = chunk + 8;
      pcm_size = chunk_size;
    }
    pos += 8 + chunk_size;
    if (chunk_size & 1) {
      if (pos == size)
        break;
      ++pos;
    }
  }
  if (!pcm || (channels != 1 && channels != 2) || rate < 8000 || rate > 192000 ||
      !((format == 1 && (bits == 16 || bits == 24 || bits == 32)) || (format == 3 && bits == 32)))
    goto cleanup;
  width = bits / 8;
  if (block_align != channels * width || pcm_size % block_align)
    goto cleanup;
  audio.frames = pcm_size / block_align;
  if (audio.frames == 0 || audio.frames > SIZE_MAX / (channels * sizeof(float)))
    goto cleanup;
  audio.samples = (float *)malloc(audio.frames * channels * sizeof(float));
  if (!audio.samples)
    goto cleanup;
  for (size_t i = 0; i < audio.frames * channels; ++i) {
    const uint8_t *p = pcm + i * width;
    double value;
    if (format == 3) {
      uint32_t word = le32(p);
      float sample;
      memcpy(&sample, &word, sizeof(sample));
      value = sample;
    } else if (bits == 16) {
      uint16_t word = le16(p);
      value = (word >= 0x8000u ? (int32_t)word - 65536 : (int32_t)word) / 32768.0;
    } else if (bits == 24) {
      uint32_t word = (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16);
      value = (word >= 0x800000u ? (int32_t)word - 16777216 : (int32_t)word) / 8388608.0;
    } else {
      uint32_t word = le32(p);
      value = ((double)word - (word >= 0x80000000u ? 4294967296.0 : 0.0)) / 2147483648.0;
    }
    if (!isfinite(value))
      goto cleanup;
    audio.samples[i] = (float)value;
  }
  audio.rate = rate;
  audio.channels = channels;
  ok = 1;
cleanup:
  free(file);
  if (fclose(fp) != 0)
    ok = 0;
  if (ok) {
    *out = audio;
    if (encoding)
      *encoding = format == 3 ? "float32" : bits == 16 ? "pcm16" : bits == 24 ? "pcm24" : "pcm32";
  } else
    free(audio.samples);
  return ok;
}

int po_audio_read(const char *path, po_audio_t *out) {
  return read_audio(path, out, NULL);
}

int po_capture_read_format(const char *path, po_capture_t *out, const char **encoding) {
  const char *format = NULL;
  if (encoding)
    *encoding = NULL;
  po_audio_t audio = {0};
  if (out == NULL)
    return 0;
  *out = (po_capture_t){0};
  if (!read_audio(path, &audio, &format))
    return 0;
  if (audio.channels != 2 || audio.rate < 32000 || audio.frames < audio.rate / 2) {
    free(audio.samples);
    return 0;
  }
  out->samples = audio.samples;
  out->frames = audio.frames;
  out->rate = audio.rate;
  if (encoding)
    *encoding = format;
  return 1;
}

int po_capture_read(const char *path, po_capture_t *out) {
  return po_capture_read_format(path, out, NULL);
}

static int po_capture_complete(po_frame_family_t family, const uint8_t *wire, size_t length) {
  if (family == PO_FRAME_FAMILY_PO33) {
    po33_decode_result_t result;
    return po33_frame_parse(wire, length, NULL, NULL, &result) == PO_OK && result.done;
  } else {
    po35_decode_result_t result;
    return po35_frame_parse(wire, length, NULL, NULL, &result) == PO_OK && result.done;
  }
}

void po_capture_scan_destroy(po_capture_scan_t *scan) {
  free(scan->wire);
  free(scan->nibbles);
  *scan = (po_capture_scan_t){0};
}

int po_capture_scan_init(po_capture_scan_t *scan, const po_capture_t *capture,
                         po_stereo_channel_order_t order) {
  po_stereo_workspace_t work = {0};
  if (!scan)
    return 0;
  *scan = (po_capture_scan_t){0};
  if (!capture || !capture->samples || !capture->frames ||
      po_stereo_decode_requirements(capture->frames, capture->rate, &work.scalar_count,
                                    &work.byte_count, &scan->capacity) != PO_OK)
    return 0;
  work.scalars = (double *)malloc(work.scalar_count * sizeof(double));
  work.bytes = scan->nibbles = (uint8_t *)malloc(work.byte_count);
  scan->wire = (uint8_t *)malloc(scan->capacity);
  int ok = work.scalars && work.bytes && scan->wire &&
           po_stereo_candidates_init_f32(&scan->first, capture->samples, capture->frames,
                                         capture->rate, order, &work) == PO_OK;
  free(work.scalars);
  if (!ok)
    po_capture_scan_destroy(scan);
  return ok;
}

void po_capture_scan_swap(po_capture_scan_t *scan) {
  po_stereo_swap_dibits(scan->nibbles, scan->first.nibble_count);
}

size_t po_capture_scan_raw(po_capture_scan_t *scan) {
  size_t length = 0;
  return po_stereo_find_frame(scan->nibbles, scan->first.nibble_count, scan->wire, scan->capacity,
                              &length) == PO_OK
             ? length
             : 0;
}

size_t po_capture_scan_family(po_capture_scan_t *scan, po_frame_family_t family) {
  po_stereo_candidates_t it = scan->first;
  size_t length;
  if (family != PO_FRAME_FAMILY_PO33 && family != PO_FRAME_FAMILY_PO35)
    return 0;
  while (po_stereo_candidates_next(&it, scan->wire, scan->capacity, &length) == PO_OK)
    if (po_capture_complete(family, scan->wire, length))
      return length;
  /* Retain the first failed candidate for diagnostics. */
  it = scan->first;
  return po_stereo_candidates_next(&it, scan->wire, scan->capacity, &length) == PO_OK ? length : 0;
}

static int po_capture_decode_impl(const po_capture_t *capture, po_stereo_channel_order_t order,
                                  const po_frame_family_t *family, uint8_t **out_wire,
                                  size_t *out_length) {
  po_capture_scan_t scan;
  if (!out_wire || !out_length)
    return 0;
  *out_wire = NULL;
  *out_length = 0;
  if ((family && *family != PO_FRAME_FAMILY_PO33 && *family != PO_FRAME_FAMILY_PO35) ||
      !po_capture_scan_init(&scan, capture, order))
    return 0;
  *out_length = family ? po_capture_scan_family(&scan, *family) : po_capture_scan_raw(&scan);
  if (*out_length) {
    *out_wire = scan.wire;
    scan.wire = NULL;
  }
  po_capture_scan_destroy(&scan);
  return *out_length != 0;
}

int po_capture_decode(const po_capture_t *capture, po_stereo_channel_order_t order,
                      uint8_t **out_wire, size_t *out_length) {
  return po_capture_decode_impl(capture, order, NULL, out_wire, out_length);
}

int po_capture_decode_for_family(const po_capture_t *capture, po_stereo_channel_order_t order,
                                 po_frame_family_t family, uint8_t **out_wire, size_t *out_length) {
  return po_capture_decode_impl(capture, order, &family, out_wire, out_length);
}
