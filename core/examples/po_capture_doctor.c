/* Hosted, read-only diagnosis of one stereo backup capture. */
#include "po_capture.h"
#include "po_frame_report.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PO_CAPTURE_DOCTOR_FAMILY_COUNT = 2, PO_CAPTURE_DOCTOR_ORDER_COUNT = 2 };

typedef struct po_capture_doctor_candidate {
  int recovered;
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
  for (index = 0; index < PO_CAPTURE_DOCTOR_FAMILY_COUNT; ++index)
    po_frame_report_destroy(candidate->reports + index);
  *candidate = (po_capture_doctor_candidate_t){0};
}

static int po_capture_doctor_collect_candidate(const uint8_t *wire, size_t length,
                                               po_capture_doctor_candidate_t *out) {
  size_t index;
  *out = (po_capture_doctor_candidate_t){.wire_bytes = length};
  if (!length)
    return 1;
  out->recovered = 1;
  for (index = 0; index < PO_CAPTURE_DOCTOR_FAMILY_COUNT; ++index) {
    if (!po_frame_report_collect(po_capture_doctor_families[index], wire, length,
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

/* Write and release each report before reusing the wire buffer. A missing
 * preamble produces one not-recovered entry for that order in either mode. */
static int write_diagnosis(FILE *stream, const po_capture_t *capture, const char *format,
                           po_capture_scan_t *scan, int json, int all) {
  const char *header =
      json ? "{\"capture\":{\"status\":\"ok\",\"format\":\"%s\",\"channels\":2,"
             "\"sample_rate\":%u,\"frames\":%zu},\"selection\":\"none\",\"candidates\":["
           : "capture status=ok format=%s channels=2 sample_rate=%u frames=%zu\nselection=none\n";
  if (fprintf(stream, header, format, (unsigned)capture->rate, capture->frames) < 0)
    return 0;
  for (size_t index = 0; index < PO_CAPTURE_DOCTOR_ORDER_COUNT; ++index) {
    po_stereo_channel_order_t order = po_capture_doctor_orders[index];
    if (index)
      po_capture_scan_swap(scan);
    po_stereo_candidates_t it = scan->first;
    int emitted = 0;
    do {
      size_t length;
      if (all) {
        po_status_t status = po_stereo_candidates_next(&it, scan->wire, scan->capacity, &length);
        if (status == PO_ERR_FRAME && emitted)
          break;
        if (status != PO_OK && status != PO_ERR_FRAME)
          return 0;
      } else {
        length = po_capture_scan_raw(scan);
      }
      po_capture_doctor_candidate_t candidate;
      if (!po_capture_doctor_collect_candidate(scan->wire, length, &candidate))
        return 0;
      int ok = json ? ((!index && !emitted) || fputc(',', stream) != EOF) &&
                          po_capture_doctor_write_candidate_json(stream, order, &candidate)
                    : po_capture_doctor_write_candidate_text(stream, order, &candidate);
      po_capture_doctor_candidate_destroy(&candidate);
      if (!ok)
        return 0;
      if (!length)
        break;
      emitted = 1;
    } while (all);
  }
  return !json || fputs("]}\n", stream) != EOF;
}

int main(int argc, char **argv) {
  po_capture_t capture = {0};
  po_capture_scan_t scan = {0};
  const char *format = NULL;
  int json = 0, output_set = 0, all = 0;
  for (int i = 1; i < argc - 1; ++i) {
    if (!strcmp(argv[i], "--scan") && !all)
      all = 1;
    else if (!output_set && (!strcmp(argv[i], "--json") || !strcmp(argv[i], "--text"))) {
      json = !strcmp(argv[i], "--json");
      output_set = 1;
    } else
      goto usage;
  }
  if (argc < 2 || !strcmp(argv[argc - 1], "--scan") || !strcmp(argv[argc - 1], "--text") ||
      !strcmp(argv[argc - 1], "--json"))
    goto usage;
  if (!po_capture_read_format(argv[argc - 1], &capture, &format)) {
    if (fputs(json ? "{\"capture\":{\"status\":\"unreadable\"},\"selection\":\"none\","
                     "\"candidates\":[]}\n"
                   : "capture status=unreadable\nselection=none\n",
              stdout) == EOF)
      fprintf(stderr, "Cannot write capture diagnostic.\n");
    return 1;
  }
  int ready = po_capture_scan_init(&scan, &capture, PO_STEREO_CHANNEL_NORMAL);
  free(capture.samples);
  capture.samples = NULL;
  if (!ready) {
    fprintf(stderr, "Cannot demodulate capture.\n");
    return 1;
  }
  int ok = write_diagnosis(stdout, &capture, format, &scan, json, all) && fflush(stdout) == 0;
  po_capture_scan_destroy(&scan);
  if (!ok)
    fprintf(stderr, "Cannot write capture diagnostic.\n");
  return ok ? 0 : 1;

usage:
  fprintf(stderr, "Usage: %s [--text|--json] [--scan] capture.wav\n", argv[0]);
  return 2;
}
