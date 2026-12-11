#include "po32.h"
#include "po_file_io.h"
#include "po_wav_internal.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

typedef struct {
  float *samples;
  size_t sample_count;
  uint32_t sample_rate;
} wav_data_t;

typedef struct {
  const char *output_dir;
  int packet_index;
  FILE *pattern_summary_fp;
  int failed;
} packet_dump_ctx_t;

static uint16_t read_le16(const uint8_t *data) {
  return (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);
}

static uint32_t read_le32(const uint8_t *data) {
  return (uint32_t)data[0] | (uint32_t)((uint32_t)data[1] << 8) |
         (uint32_t)((uint32_t)data[2] << 16) | (uint32_t)((uint32_t)data[3] << 24);
}

static FILE *open_output_file(const char *dir, const char *name) {
  char path[640];
  int n = snprintf(path, sizeof(path), "%s/%s", dir, name);
  if (n < 0 || (size_t)n >= sizeof(path))
    return NULL;
  return fopen(path, "wbx");
}

static int finish_output_file(FILE *fp) {
  int failed = ferror(fp);
  return fclose(fp) == 0 && !failed;
}

static int write_binary_file(const char *dir, const char *name, const void *data, size_t len) {
  FILE *fp = open_output_file(dir, name);
  if (!fp)
    return 0;
  size_t written = fwrite(data, 1, len, fp);
  return finish_output_file(fp) && written == len;
}

static float pcm16_to_float(int16_t value) {
  return (float)value / 32768.0f;
}

static float pcm24_to_float(const uint8_t *data) {
  int32_t value = (int32_t)data[0] | ((int32_t)data[1] << 8) | ((int32_t)data[2] << 16);
  if ((value & 0x00800000) != 0) {
    value |= (int32_t)0xFF000000;
  }
  return (float)value / 8388608.0f;
}

static float pcm32_to_float(int32_t value) {
  return (float)value / 2147483648.0f;
}

static int decode_wav(const char *path, wav_data_t *out_wav) {
  uint8_t *file_data = NULL;
  size_t file_len = 0u;
  size_t pos = 12u;
  uint16_t audio_format = 0u;
  uint16_t channels = 0u;
  uint16_t bits_per_sample = 0u;
  uint32_t sample_rate = 0u;
  const uint8_t *pcm = NULL;
  uint32_t pcm_len = 0u;
  float *samples = NULL;
  size_t frame_count;

  if (out_wav == NULL || !po_frame_read_file(path, &file_data, &file_len)) {
    return 0;
  }
  if (file_len < 44u || memcmp(file_data, "RIFF", 4u) != 0 ||
      memcmp(file_data + 8u, "WAVE", 4u) != 0) {
    free(file_data);
    return 0;
  }

  while (pos + 8u <= file_len) {
    const uint8_t *chunk = file_data + pos;
    uint32_t chunk_size = read_le32(chunk + 4u);
    size_t next_pos = pos + 8u + chunk_size + (chunk_size & 1u);
    if (next_pos > file_len) {
      free(file_data);
      return 0;
    }

    if (memcmp(chunk, "fmt ", 4u) == 0 && chunk_size >= 16u) {
      audio_format = po_wav_encoding(chunk + 8u, chunk_size);
      if (audio_format == 0u) {
        free(file_data);
        return 0;
      }
      channels = read_le16(chunk + 10u);
      sample_rate = read_le32(chunk + 12u);
      bits_per_sample = read_le16(chunk + 22u);
    } else if (memcmp(chunk, "data", 4u) == 0) {
      pcm = chunk + 8u;
      pcm_len = chunk_size;
    }
    pos = next_pos;
  }

  if (pcm == NULL || channels == 0u || sample_rate == 0u) {
    free(file_data);
    return 0;
  }

  {
    size_t bytes_per_sample = (size_t)((bits_per_sample + 7u) / 8u);
    if (bytes_per_sample == 0u || pcm_len % (bytes_per_sample * channels) != 0u) {
      free(file_data);
      return 0;
    }
    frame_count = pcm_len / (bytes_per_sample * channels);
    samples = (float *)malloc(frame_count * sizeof(*samples));
    if (samples == NULL) {
      free(file_data);
      return 0;
    }

    for (size_t frame_index = 0u; frame_index < frame_count; ++frame_index) {
      float mix = 0.0f;
      for (uint16_t ch = 0u; ch < channels; ++ch) {
        const uint8_t *sample_ptr = pcm + (frame_index * channels + ch) * bytes_per_sample;
        if (audio_format == 1u && bits_per_sample == 16u) {
          mix += pcm16_to_float((int16_t)read_le16(sample_ptr));
        } else if (audio_format == 1u && bits_per_sample == 24u) {
          mix += pcm24_to_float(sample_ptr);
        } else if (audio_format == 1u && bits_per_sample == 32u) {
          mix += pcm32_to_float((int32_t)read_le32(sample_ptr));
        } else if (audio_format == 3u && bits_per_sample == 32u) {
          float value;
          memcpy(&value, sample_ptr, sizeof(value));
          mix += value;
        } else {
          free(samples);
          free(file_data);
          return 0;
        }
      }
      samples[frame_index] = mix / (float)channels;
    }
  }

  free(file_data);
  out_wav->samples = samples;
  out_wav->sample_count = frame_count;
  out_wav->sample_rate = sample_rate;
  return 1;
}

static void write_patch_fields(FILE *fp, const po32_patch_packet_t *patch) {
  fprintf(fp, "instrument=%u\n", patch->instrument);
  fprintf(fp, "side=%s\n", patch->side == PO32_PATCH_LEFT ? "left" : "right");
}

static void write_knob_fields(FILE *fp, const po32_knob_packet_t *knob) {
  fprintf(fp, "instrument=%u\n", knob->instrument);
  fprintf(fp, "kind=%s\n", knob->kind == PO32_KNOB_PITCH ? "pitch" : "morph");
  fprintf(fp, "value=%u\n", knob->value);
}

static void write_reset_fields(FILE *fp, const po32_reset_packet_t *reset) {
  fprintf(fp, "instrument=%u\n", reset->instrument);
}

static void write_state_fields(FILE *fp, const po32_state_raw_t *state) {
  fprintf(fp, "tempo=%u\n", state->tempo);
  fprintf(fp, "swing_times_12=%u\n", state->swing_times_12);
  fprintf(fp, "pattern_count=%zu\n", state->pattern_count);
  fputs("pattern_numbers=", fp);
  for (size_t i = 0u; i < state->pattern_count; ++i) {
    fprintf(fp, "%s%u", i == 0u ? "" : ",", state->pattern_numbers[i]);
  }
  fputc('\n', fp);
}

static void write_pattern_fields(FILE *fp, const po32_pattern_packet_t *pattern) {
  fprintf(fp, "pattern_number=%u\n", pattern->pattern_number);
  fprintf(fp, "accent_bits=0x%04x\n", pattern->accent_bits);
  for (size_t lane = 0u; lane < PO32_PATTERN_LANE_COUNT; ++lane) {
    fprintf(fp, "lane_%zu=", lane + 1u);
    for (size_t step = 0u; step < PO32_PATTERN_STEP_COUNT; ++step) {
      size_t index = lane * PO32_PATTERN_STEP_COUNT + step;
      const po32_pattern_step_t *entry = &pattern->steps[index];
      if (entry->instrument == 0u) {
        fputs(step == 0u ? "--" : ",--", fp);
      } else {
        fprintf(fp, "%s%u/f%u%s", step == 0u ? "" : ",", entry->instrument, entry->fill_rate,
                entry->accent ? "a" : "");
      }
    }
    fputc('\n', fp);
  }
}

static void write_pattern_summary(FILE *fp, int packet_index,
                                  const po32_pattern_packet_t *pattern) {
  if (fp == NULL) {
    return;
  }
  fprintf(fp, "packet_%02d_pattern: pattern_number=%u accent_bits=0x%04x\n", packet_index,
          pattern->pattern_number, pattern->accent_bits);
  for (size_t lane = 0u; lane < PO32_PATTERN_LANE_COUNT; ++lane) {
    int any = 0;
    for (size_t step = 0u; step < PO32_PATTERN_STEP_COUNT; ++step) {
      size_t index = lane * PO32_PATTERN_STEP_COUNT + step;
      if (pattern->steps[index].instrument != 0u) {
        any = 1;
        break;
      }
    }
    if (!any) {
      continue;
    }
    fprintf(fp, "lane_%zu=", lane + 1u);
    for (size_t step = 0u; step < PO32_PATTERN_STEP_COUNT; ++step) {
      size_t index = lane * PO32_PATTERN_STEP_COUNT + step;
      const po32_pattern_step_t *entry = &pattern->steps[index];
      if (entry->instrument == 0u) {
        fputs(step == 0u ? "--" : ",--", fp);
      } else {
        fprintf(fp, "%s%u/f%u%s", step == 0u ? "" : ",", entry->instrument, entry->fill_rate,
                entry->accent ? "a" : "");
      }
    }
    fputc('\n', fp);
  }
  fputc('\n', fp);
}

static void write_state_summary(FILE *fp, int packet_index, const po32_state_raw_t *state) {
  if (fp == NULL) {
    return;
  }
  fprintf(fp, "packet_%02d_state: tempo=%u swing_times_12=%u pattern_count=%zu\n", packet_index,
          state->tempo, state->swing_times_12, state->pattern_count);
  fputs("pattern_numbers=", fp);
  for (size_t i = 0u; i < state->pattern_count; ++i) {
    fprintf(fp, "%s%u", i == 0u ? "" : ",", state->pattern_numbers[i]);
  }
  fputc('\n', fp);
  fputc('\n', fp);
}

static int dump_packet(const po32_packet_t *packet, void *user) {
  packet_dump_ctx_t *ctx = (packet_dump_ctx_t *)user;
  char dir_path[512];
  /* A callback stop is a successful early exit to the parser. Record export
   * errors separately so the caller never reads an unwritten final tail. */
  ctx->failed = 1;
  ++ctx->packet_index;
  int n = snprintf(dir_path, sizeof(dir_path), "%s/packet_%02d_%s", ctx->output_dir,
                   ctx->packet_index, po32_tag_name(packet->tag_code));
  if (n < 0 || (size_t)n >= sizeof(dir_path) || mkdir(dir_path, 0777) != 0 ||
      !write_binary_file(dir_path, "payload.bin", packet->payload, packet->payload_len))
    return 1;
  FILE *fp = open_output_file(dir_path, "packet.txt");
  if (!fp)
    return 1;

  fprintf(fp, "tag=%s\n", po32_tag_name(packet->tag_code));
  fprintf(fp, "tag_code=0x%04x\n", packet->tag_code);
  fprintf(fp, "offset=%zu\n", packet->offset);
  fprintf(fp, "payload_len=%zu\n", packet->payload_len);
  fprintf(fp, "trailer_lo=0x%02x\n", packet->trailer.lo);
  fprintf(fp, "trailer_hi=0x%02x\n", packet->trailer.hi);
  fprintf(fp, "trailer_state=0x%04x\n", packet->trailer.state);
  fprintf(fp, "trailer_matches_state=%d\n", packet->trailer.matches_state);

  if (packet->tag_code == PO32_TAG_PATCH) {
    po32_patch_packet_t decoded;
    if (po32_packet_decode(packet->tag_code, packet->payload, packet->payload_len, &decoded) ==
        PO32_OK) {
      write_patch_fields(fp, &decoded);
    }
  } else if (packet->tag_code == PO32_TAG_KNOB) {
    po32_knob_packet_t decoded;
    if (po32_packet_decode(packet->tag_code, packet->payload, packet->payload_len, &decoded) ==
        PO32_OK) {
      write_knob_fields(fp, &decoded);
    }
  } else if (packet->tag_code == PO32_TAG_RESET) {
    po32_reset_packet_t decoded;
    if (po32_packet_decode(packet->tag_code, packet->payload, packet->payload_len, &decoded) ==
        PO32_OK) {
      write_reset_fields(fp, &decoded);
    }
  } else if (packet->tag_code == PO32_TAG_STATE) {
    po32_state_raw_t decoded;
    if (po32_state_raw_decode(packet->payload, packet->payload_len, &decoded) == PO32_OK) {
      write_state_fields(fp, &decoded);
      write_state_summary(ctx->pattern_summary_fp, ctx->packet_index, &decoded);
    }
  } else if (packet->tag_code == PO32_TAG_PATTERN) {
    po32_pattern_packet_t decoded;
    if (po32_packet_decode(packet->tag_code, packet->payload, packet->payload_len, &decoded) ==
        PO32_OK) {
      write_pattern_fields(fp, &decoded);
      write_pattern_summary(ctx->pattern_summary_fp, ctx->packet_index, &decoded);
    }
  }

  ctx->failed = !finish_output_file(fp);
  return ctx->failed;
}

static int export_frame(const char *dir, const uint8_t *frame, size_t frame_len,
                        const wav_data_t *wav, const po32_decode_result_t *result) {
  packet_dump_ctx_t dump_ctx = {.output_dir = dir};
  po32_final_tail_t tail;
  if (frame_len < PO32_PREAMBLE_BYTES + PO32_FINAL_TAIL_BYTES ||
      !write_binary_file(dir, "frame.bin", frame, frame_len) ||
      !write_binary_file(dir, "body.bin", frame + PO32_PREAMBLE_BYTES,
                         frame_len - PO32_PREAMBLE_BYTES - PO32_FINAL_TAIL_BYTES))
    return 0;

  dump_ctx.pattern_summary_fp = open_output_file(dir, "pattern_summary.txt");
  if (!dump_ctx.pattern_summary_fp)
    return 0;
  po32_status_t status = po32_frame_parse(frame, frame_len, dump_packet, &dump_ctx, &tail);
  if (!finish_output_file(dump_ctx.pattern_summary_fp) || status != PO32_OK || dump_ctx.failed)
    return 0;

  FILE *summary = open_output_file(dir, "summary.txt");
  if (!summary)
    return 0;
  fprintf(summary,
          "sample_rate=%u\nsample_count=%zu\npacket_count=%d\ndone=%d\n"
          "frame_len=%zu\nfinal_tail_state=0x%04x\n",
          wav->sample_rate, wav->sample_count, result->packet_count, result->done, frame_len,
          tail.final_state);
  return finish_output_file(summary);
}

int main(int argc, char **argv) {
  wav_data_t wav;
  size_t frame_len = 0u;
  po32_decode_result_t result;
  int rc = 1;
  if (argc != 3) {
    fprintf(stderr, "usage: %s <input.wav> <new_output_dir>\n", argv[0]);
    return 64;
  }
  if (!decode_wav(argv[1], &wav)) {
    fprintf(stderr, "failed to decode wav: %s\n", argv[1]);
    return 1;
  }
  uint8_t *frame = (uint8_t *)malloc(65536u);
  if (!frame)
    goto cleanup;
  if (po32_decode_f32(wav.samples, wav.sample_count, (float)wav.sample_rate, &result, frame, 65536u,
                      &frame_len) != PO32_OK) {
    fprintf(stderr, "po32_decode_f32 failed\n");
    rc = 2;
    goto cleanup;
  }
  if (mkdir(argv[2], 0777) != 0) {
    fprintf(stderr, "cannot create new output directory: %s\n", argv[2]);
    goto cleanup;
  }
  if (!export_frame(argv[2], frame, frame_len, &wav, &result)) {
    fprintf(stderr, "failed to export capture, incomplete output in %s\n", argv[2]);
    rc = 3;
    goto cleanup;
  }
  printf("decoded packets=%d frame_len=%zu output=%s\n", result.packet_count, frame_len, argv[2]);
  rc = 0;
cleanup:
  free(wav.samples);
  free(frame);
  return rc;
}
