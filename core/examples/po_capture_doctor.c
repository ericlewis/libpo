/* Hosted, read-only diagnosis of one stereo backup capture. */
#include "po_capture.h"
#include "po_frame_report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PO_CAPTURE_DOCTOR_FAMILY_COUNT = 2, PO_CAPTURE_DOCTOR_ORDER_COUNT = 2 };

typedef struct po_capture_doctor_candidate {
  int recovered;
  uint8_t *wire;
  size_t wire_bytes;
  po_frame_report_t reports[PO_CAPTURE_DOCTOR_FAMILY_COUNT];
} po_capture_doctor_candidate_t;

static const po_frame_family_t po_capture_doctor_families[PO_CAPTURE_DOCTOR_FAMILY_COUNT] = {
    PO_FRAME_FAMILY_PO33,
    PO_FRAME_FAMILY_PO35,
};

static const po_stereo_channel_order_t po_capture_doctor_orders[PO_CAPTURE_DOCTOR_ORDER_COUNT] = {
    PO_STEREO_CHANNEL_NORMAL,
    PO_STEREO_CHANNEL_SWAPPED,
};

static const char *po_capture_doctor_order_name(po_stereo_channel_order_t order) {
  switch (order) {
  case PO_STEREO_CHANNEL_NORMAL:
    return "normal";
  case PO_STEREO_CHANNEL_SWAPPED:
    return "swapped";
  default:
    return NULL;
  }
}

static void po_capture_doctor_candidate_destroy(po_capture_doctor_candidate_t *candidate) {
  size_t index;
  if (candidate == NULL)
    return;
  free(candidate->wire);
  for (index = 0; index < PO_CAPTURE_DOCTOR_FAMILY_COUNT; ++index)
    po_frame_report_destroy(candidate->reports + index);
  *candidate = (po_capture_doctor_candidate_t){0};
}

/* A transport failure intentionally remains only "not-recovered": the hosted
 * adapter does not expose a more specific reason, and this command must not
 * infer one from the waveform. */
static int po_capture_doctor_collect_candidate(const po_capture_t *capture,
                                               po_stereo_channel_order_t order,
                                               po_capture_doctor_candidate_t *out) {
  size_t index;
  if (capture == NULL || out == NULL)
    return 0;
  *out = (po_capture_doctor_candidate_t){0};
  if (!po_capture_decode(capture, order, &out->wire, &out->wire_bytes))
    return 1;
  out->recovered = 1;
  for (index = 0; index < PO_CAPTURE_DOCTOR_FAMILY_COUNT; ++index) {
    if (!po_frame_report_collect(po_capture_doctor_families[index], out->wire, out->wire_bytes,
                                 out->reports + index)) {
      po_capture_doctor_candidate_destroy(out);
      return 0;
    }
  }
  return 1;
}

static int po_capture_doctor_write_not_run_text(FILE *stream, po_frame_family_t family) {
  const char *name = po_frame_family_name(family);
  return name != NULL && fprintf(stream, "  %s parser=not-run complete=no\n", name) >= 0;
}

static int po_capture_doctor_write_candidate_text(FILE *stream, po_stereo_channel_order_t order,
                                                  const po_capture_doctor_candidate_t *candidate) {
  const char *order_name = po_capture_doctor_order_name(order);
  size_t index;
  if (stream == NULL || candidate == NULL || order_name == NULL ||
      fprintf(stream, "candidate channel_order=%s transport=%s recovered_bytes=%zu\n", order_name,
              candidate->recovered ? "recovered" : "not-recovered", candidate->wire_bytes) < 0)
    return 0;
  for (index = 0; index < PO_CAPTURE_DOCTOR_FAMILY_COUNT; ++index) {
    if (!candidate->recovered) {
      if (!po_capture_doctor_write_not_run_text(stream, po_capture_doctor_families[index]))
        return 0;
    } else if (fprintf(stream, "  ") < 0 ||
               !po_frame_report_write_text(stream, candidate->reports + index)) {
      return 0;
    }
  }
  return 1;
}

static int po_capture_doctor_write_text(FILE *stream, const po_capture_t *capture,
                                        const char *format,
                                        const po_capture_doctor_candidate_t *candidates) {
  size_t index;
  if (stream == NULL)
    return 0;
  if (capture == NULL)
    return fprintf(stream, "capture status=unreadable\nselection=none\n") >= 0;
  if (format == NULL || candidates == NULL ||
      fprintf(stream,
              "capture status=ok format=%s channels=2 sample_rate=%u frames=%zu\nselection=none\n",
              format, (unsigned)capture->rate, capture->frames) < 0)
    return 0;
  for (index = 0; index < PO_CAPTURE_DOCTOR_ORDER_COUNT; ++index) {
    if (!po_capture_doctor_write_candidate_text(stream, po_capture_doctor_orders[index],
                                                candidates + index))
      return 0;
  }
  return 1;
}

static int po_capture_doctor_write_not_run_json(FILE *stream, po_frame_family_t family) {
  const char *name = po_frame_family_name(family);
  return name != NULL &&
         fprintf(stream, "{\"family\":\"%s\",\"parser_status\":\"not-run\",\"complete\":false}",
                 name) >= 0;
}

static int po_capture_doctor_write_candidate_json(FILE *stream, po_stereo_channel_order_t order,
                                                  const po_capture_doctor_candidate_t *candidate) {
  const char *order_name = po_capture_doctor_order_name(order);
  size_t index;
  if (stream == NULL || candidate == NULL || order_name == NULL ||
      fprintf(
          stream,
          "{\"channel_order\":\"%s\",\"transport\":\"%s\",\"recovered_bytes\":%zu,\"families\":[",
          order_name, candidate->recovered ? "recovered" : "not-recovered",
          candidate->wire_bytes) < 0)
    return 0;
  for (index = 0; index < PO_CAPTURE_DOCTOR_FAMILY_COUNT; ++index) {
    if ((index != 0 && fputc(',', stream) == EOF) ||
        (!candidate->recovered &&
         !po_capture_doctor_write_not_run_json(stream, po_capture_doctor_families[index])) ||
        (candidate->recovered && !po_frame_report_write_json(stream, candidate->reports + index)))
      return 0;
  }
  return fputs("]}", stream) != EOF;
}

static int po_capture_doctor_write_json(FILE *stream, const po_capture_t *capture,
                                        const char *format,
                                        const po_capture_doctor_candidate_t *candidates) {
  size_t index;
  if (stream == NULL)
    return 0;
  if (capture == NULL)
    return fputs("{\"capture\":{\"status\":\"unreadable\"},\"selection\":\"none\",\"candidates\":[]"
                 "}\n",
                 stream) != EOF;
  if (format == NULL || candidates == NULL ||
      fprintf(stream,
              "{\"capture\":{\"status\":\"ok\",\"format\":\"%s\",\"channels\":2,\"sample_"
              "rate\":%u,\"frames\":%zu},\"selection\":\"none\",\"candidates\":[",
              format, (unsigned)capture->rate, capture->frames) < 0)
    return 0;
  for (index = 0; index < PO_CAPTURE_DOCTOR_ORDER_COUNT; ++index) {
    if ((index != 0 && fputc(',', stream) == EOF) ||
        !po_capture_doctor_write_candidate_json(stream, po_capture_doctor_orders[index],
                                                candidates + index))
      return 0;
  }
  return fputs("]}\n", stream) != EOF;
}

int main(int argc, char **argv) {
  po_capture_t capture = {0};
  const char *format = NULL;
  po_capture_doctor_candidate_t candidates[PO_CAPTURE_DOCTOR_ORDER_COUNT] = {{0}};
  const char *path = NULL;
  int json = 0;
  int rc = 1;
  size_t index;

  if (argc == 2) {
    path = argv[1];
  } else if (argc == 3 && (strcmp(argv[1], "--text") == 0 || strcmp(argv[1], "--json") == 0)) {
    path = argv[2];
    json = strcmp(argv[1], "--json") == 0;
  } else {
    fprintf(stderr, "Usage: %s [--text|--json] capture.wav\n", argv[0]);
    return 2;
  }

  if (!po_capture_read_format(path, &capture, &format)) {
    if (!(json ? po_capture_doctor_write_json(stdout, NULL, NULL, NULL)
               : po_capture_doctor_write_text(stdout, NULL, NULL, NULL)))
      fprintf(stderr, "Cannot write capture diagnostic.\n");
    return 1;
  }
  for (index = 0; index < PO_CAPTURE_DOCTOR_ORDER_COUNT; ++index) {
    if (!po_capture_doctor_collect_candidate(&capture, po_capture_doctor_orders[index],
                                             candidates + index)) {
      fprintf(stderr, "Cannot collect capture diagnostic.\n");
      goto cleanup;
    }
  }
  if (!(json ? po_capture_doctor_write_json(stdout, &capture, format, candidates)
             : po_capture_doctor_write_text(stdout, &capture, format, candidates)) ||
      fflush(stdout) != 0) {
    fprintf(stderr, "Cannot write capture diagnostic.\n");
    goto cleanup;
  }
  rc = 0;

cleanup:
  for (index = 0; index < PO_CAPTURE_DOCTOR_ORDER_COUNT; ++index)
    po_capture_doctor_candidate_destroy(candidates + index);
  free(capture.samples);
  return rc;
}
