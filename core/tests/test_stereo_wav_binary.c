#ifdef NDEBUG
#undef NDEBUG
#endif
#include "po33.h"
#include "po35.h"
#include "po_capture.h"
#include "po_stereo_wav.h"
#include "wav_test_helpers.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* No POSIX process/resource APIs: this regression also runs with the Windows CRT. */
static size_t make_frame(uint8_t *frame, size_t capacity, int family35) {
  uint8_t payload[255];
  size_t length = 0;
  for (size_t i = 0; i < sizeof(payload); ++i)
    payload[i] = (uint8_t)i;
  if (family35) {
    po35_builder_t builder;
    assert(po35_builder_init(&builder, frame, capacity) == PO_OK);
    assert(po35_builder_append_packet(&builder, 0x1234, payload, sizeof(payload), NULL) == PO_OK);
    assert(po35_builder_finish(&builder, &length) == PO_OK);
  } else {
    po33_builder_t builder;
    assert(po33_builder_init(&builder, frame, capacity) == PO_OK);
    assert(po33_builder_append_packet(&builder, 0x1234, payload, sizeof(payload), NULL) == PO_OK);
    assert(po33_builder_finish(&builder, &length) == PO_OK);
  }
  return length;
}

static void test_binary_wav(int family35, uint32_t rate) {
  const char *path = family35 ? "po35_binary_transfer.wav" : "po33_binary_transfer.wav";
  uint8_t frame[8192], header[44];
  size_t frame_size = make_frame(frame, sizeof(frame), family35);
  po_capture_t capture = {0};
  uint8_t *decoded = NULL;
  size_t decoded_size = 0;
  FILE *fp;
  long file_size;
  int byte, has_lf = 0;
  int (*write_wav)(const char *, const uint8_t *, size_t, uint32_t) =
      family35 ? po35_write_transfer_wav : po33_write_transfer_wav;

  assert(write_wav(path, frame, frame_size, rate));
  fp = fopen(path, "rb");
  assert(fp);
  size_t read_size = fread(header, 1, sizeof(header), fp);
  assert(read_size == sizeof(header));
  assert(!memcmp(header, "RIFF", 4) && !memcmp(header + 8, "WAVE", 4));
  while ((byte = fgetc(fp)) != EOF)
    has_lf |= byte == 0x0a;
  int io_error = ferror(fp);
  assert(!io_error && has_lf);
  file_size = ftell(fp);
  assert(file_size >= 44);
  /* Text-mode LF -> CRLF expansion makes physical size exceed both RIFF sizes. */
  assert((size_t)file_size == (size_t)test_wav_u32(header + 4) + 8);
  assert((size_t)file_size == (size_t)test_wav_u32(header + 40) + 44);
  int close_status = fclose(fp);
  assert(close_status == 0);
  assert(po_capture_read(path, &capture));
  assert(capture.rate == rate);
  assert(po_capture_decode(&capture, PO_STEREO_CHANNEL_NORMAL, &decoded, &decoded_size));
  assert(decoded_size >= frame_size && !memcmp(decoded, frame, frame_size));
  free(capture.samples);
  free(decoded);
  int remove_status = remove(path);
  assert(remove_status == 0);
}

int main(void) {
  static const uint32_t rates[] = {44100, 48000, 96000};
  for (int family35 = 0; family35 < 2; ++family35)
    for (size_t i = 0; i < sizeof(rates) / sizeof(rates[0]); ++i)
      test_binary_wav(family35, rates[i]);
  puts("Stereo WAV binary output tests passed");
  return 0;
}
