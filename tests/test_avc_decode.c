#include "../src/media_file.h"
#include "../src/media_avc.h"
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

#define TB_AVC_PROBE_PACKET_CAP 4096u
#define TB_AVC_ALLOC_MAX (24u * 1024u * 1024u)
#define TB_AVC_ALLOC_SLOTS 512u
#define TB_AVC_FRAME_BYTES (160u * 120u * 3u / 2u)
#define CHECK(x) do { if (!(x)) { \
  TB_AVC_DIAGNOSTIC("AVC decode line %u: %s\n", (unsigned)__LINE__, #x); \
  goto cleanup; \
} } while (0)

#ifdef TB_AVC_DECODE_EMBEDDED
#include "../win32/auto_debug.h"
#define TB_AVC_DIAGNOSTIC(...) tb_debug_log("avc", __VA_ARGS__)
#elif defined(TB_AVC_VIDEO_PRESENT)
#include "test_video_present.h"
static FILE *g_present_log;
#define TB_AVC_DIAGNOSTIC(...) fprintf(g_present_log, __VA_ARGS__)
#else
#define TB_AVC_DIAGNOSTIC(...) fprintf(stderr, __VA_ARGS__)
#endif

#if defined(TB_AVC_DECODE_EMBEDDED) || defined(TB_AVC_VIDEO_PRESENT)
int tb_avc_version_snprintf(char *buffer, size_t capacity, const char *format, ...) {
  static const char version[] = "Ittiam H264VDEC 05.00";
  size_t length = sizeof(version) - 1u;
  (void)format;
  if (capacity) {
    size_t copy = length < capacity - 1u ? length : capacity - 1u;
    memcpy(buffer, version, copy);
    buffer[copy] = 0;
  }
  return (int)length;
}
#endif

extern const uint8_t tb_media_colorbars[];
extern const uint32_t tb_media_colorbars_size;
extern const uint8_t tb_media_colorbars_yuv[];
extern const uint32_t tb_media_colorbars_yuv_size;
extern const uint8_t tb_media_reordered[];
extern const uint32_t tb_media_reordered_size;
static const struct { uint32_t serial; int64_t pts; uint32_t duration, fnv; } reordered_ref[] = {
#include "media_reordered_ref.inc"
};

typedef struct TbAllocSlot { void *ptr; uint32_t size; } TbAllocSlot;
static TbAllocSlot g_allocs[TB_AVC_ALLOC_SLOTS];
static uint32_t g_alloc_current, g_alloc_peak;
static uint8_t g_pool[TB_MEDIA_SESSION_POOL_MIN];
static uint8_t g_init[2048], g_fragment[16384], g_packet[TB_AVC_PROBE_PACKET_CAP];
static DECLSPEC_ALIGN(16) uint8_t g_picture[TB_AVC_FRAME_BYTES];
static TbMediaQueueItem g_items[2][128];
static TbFmp4Sample g_samples[64];

static void *decoder_alloc(void *context, int32_t alignment, int32_t size) {
  uint32_t i;
  void *ptr;
  (void)context;
  if (alignment <= 0 || (alignment & (alignment - 1)) ||
      size <= 0 || (uint32_t)size > TB_AVC_ALLOC_MAX - g_alloc_current)
    return NULL;
  for (i = 0; i < TB_AVC_ALLOC_SLOTS && g_allocs[i].ptr; ++i) {}
  if (i == TB_AVC_ALLOC_SLOTS) return NULL;
  ptr = _aligned_malloc((size_t)size, (size_t)alignment);
  if (!ptr) return NULL;
  g_allocs[i].ptr = ptr;
  g_allocs[i].size = (uint32_t)size;
  g_alloc_current += (uint32_t)size;
  if (g_alloc_current > g_alloc_peak) g_alloc_peak = g_alloc_current;
  return ptr;
}

static void decoder_free(void *context, void *ptr) {
  uint32_t i;
  (void)context;
  for (i = 0; i < TB_AVC_ALLOC_SLOTS; ++i) {
    if (g_allocs[i].ptr == ptr) {
      g_alloc_current -= g_allocs[i].size;
      g_allocs[i].ptr = NULL;
      g_allocs[i].size = 0;
      _aligned_free(ptr);
      return;
    }
  }
}

static int packet_cases(void) {
  static const uint8_t bytes[] = {0,0,0,3,0x06,0xff,0x80,0,0,0,2,0x65,0x80};
  static const uint8_t annex[] = {0,0,0,1,0x06,0xff,0x80,0,0,0,1,0x65,0x80};
  static const uint8_t len1[] = {3,0x06,0xff,0x80,2,0x65,0x80};
  static const uint8_t len2[] = {0,3,0x06,0xff,0x80,0,2,0x65,0x80};
  static const uint8_t inband[] = {0,0,0,2,0x67,0x80};
  uint8_t dst[sizeof(annex) + 1], bad[sizeof(bytes)];
  uint32_t n, split, k;
  TbMediaQueueView view = {0};
  view.size = sizeof(bytes);
  for (split = 1; split <= view.size; ++split) {
    view.first = bytes; view.first_size = split;
    view.second_size = view.size - split;
    view.second = view.second_size ? bytes + split : NULL;
    memset(dst, 0xa5, sizeof(dst));
    if (tb_avc_pack(&view, 4, dst, sizeof(annex), &n) != TB_AVC_OK ||
        n != sizeof(annex) || memcmp(dst, annex, n) || dst[n] != 0xa5) return 0;
  }
  for (k = 1; k <= 2; ++k) {
    view.first = k == 1 ? len1 : len2;
    view.first_size = view.size = k == 1 ? sizeof(len1) : sizeof(len2);
    if (tb_avc_pack(&view, k, dst, sizeof(annex), &n) != TB_AVC_OK ||
        n != sizeof(annex) || memcmp(dst, annex, n)) return 0;
    if (tb_avc_pack(&view, k, dst, sizeof(annex) - 1, &n) != TB_AVC_LIMIT || n) return 0;
  }
  view.first = inband; view.first_size = view.size = sizeof(inband);
  if (tb_avc_pack(&view, 4, dst, sizeof(annex), &n) != TB_AVC_INVALID || n) return 0;
  view.first = bad; view.first_size = view.size = sizeof(bad);
  memcpy(bad, bytes, sizeof(bad));
  bad[10] = 0; /* zero-length final NAL */
  if (tb_avc_pack(&view, 4, dst, sizeof(annex), &n) != TB_AVC_INVALID || n) return 0;
  bad[10] = 3; /* final NAL extends outside the packet */
  if (tb_avc_pack(&view, 4, dst, sizeof(annex), &n) != TB_AVC_INVALID || n) return 0;
  bad[10] = 2; bad[11] = 0xe5; /* forbidden bit */
  if (tb_avc_pack(&view, 4, dst, sizeof(annex), &n) != TB_AVC_INVALID || n) return 0;
  view.first_size = 2; view.second_size = 10; /* mismatched spans */
  return tb_avc_pack(&view, 4, dst, sizeof(annex), &n) == TB_AVC_INVALID && !n;
}

static int compare_frame(const TbAvcFrame *frame, uint32_t index) {
  const uint8_t *reference;
  uint32_t p, y;
  if (index >= 30 || frame->width != 160 || frame->height != 120 ||
      frame->serial != index + 1u || frame->stamp.timescale != 12288 ||
      frame->stamp.pts != (index ? (int64_t)(index-1u)*1024u + 1310u : 0) ||
      frame->stamp.duration != (index ? 1024u : 1310u)) return 0;
  reference = tb_media_colorbars_yuv + index * TB_AVC_FRAME_BYTES;
  for (p = 0; p < 3; ++p) {
    uint32_t base = p == 0 ? 0 : p == 1 ? 160u * 120u : 160u * 120u + 80u * 60u;
    unsigned w = p ? 80u : 160u, h = p ? 60u : 120u;
    for (y = 0; y < h; ++y)
      if (memcmp(frame->planes[p].data + y * frame->planes[p].pitch,
                 reference + base + y * w, w)) return 0;
  }
  return 1;
}

static int compare_reordered(const TbAvcFrame *frame, uint32_t index) {
  uint32_t h = UINT32_C(2166136261);
  unsigned p, y, x;
  if (index >= sizeof(reordered_ref)/sizeof(*reordered_ref) || frame->width != 160 ||
      frame->height != 120 || frame->stamp.timescale != 12288 ||
      frame->serial != reordered_ref[index].serial || frame->stamp.pts != reordered_ref[index].pts ||
      frame->stamp.duration != reordered_ref[index].duration) return 0;
  for (p = 0; p < 3; ++p) {
    unsigned w = p ? 80 : 160, ht = p ? 60 : 120;
    for (y = 0; y < ht; ++y) {
      const uint8_t *row = frame->planes[p].data + y * frame->planes[p].pitch;
      for (x = 0; x < w; ++x) h = (h ^ row[x]) * UINT32_C(16777619);
    }
  }
  return h == reordered_ref[index].fnv;
}

static int accept_frame(const TbAvcFrame *frame, uint32_t index, void *probe, int reordered) {
  if (reordered) return compare_reordered(frame, index);
  if (!compare_frame(frame, index)) return 0;
#ifdef TB_AVC_VIDEO_PRESENT
  {
    TbVideoInterval interval;
    return tb_video_interval(frame->stamp.pts, frame->stamp.duration, frame->stamp.timescale,
                             &interval) && tb_video_probe_frame(probe, &interval, frame->planes);
  }
#else
  (void)probe;
  return 1;
#endif
}

static TbAvcResult submit_repeated_sets(TbAvcDecoder *decoder, const TbMediaQueueView *view,
                                        const uint8_t *avcc, TbAvcFrame *frame) {
  uint8_t bytes[2048];
  uint32_t prefix = 0;
  const uint8_t *set = avcc + 6;
  unsigned count = avcc[5] & 31u;
  for (unsigned group = 0; group < 2; ++group) {
    if (group) count = *set++;
    while (count--) {
      unsigned size = ((unsigned)set[0] << 8) + set[1];
      if (sizeof(bytes) - prefix < 4u + size) return TB_AVC_LIMIT;
      bytes[prefix++] = 0;
      bytes[prefix++] = 0;
      bytes[prefix++] = set[0];
      bytes[prefix++] = set[1];
      memcpy(bytes + prefix, set + 2, size);
      prefix += size; set += 2 + size;
    }
  }
  if (sizeof(bytes) - prefix < view->size || prefix <= 5) return TB_AVC_LIMIT;
  memcpy(bytes + prefix, view->first, view->first_size);
  if (view->second_size) memcpy(bytes + prefix + view->first_size, view->second, view->second_size);
  TbMediaQueueView copy = *view;
  copy.first = bytes; copy.first_size = 5;
  copy.size += prefix;
  copy.second = bytes + copy.first_size; copy.second_size = copy.size - copy.first_size;
  bytes[5] ^= 1;
  if (tb_avc_submit(decoder, &copy, frame) != TB_AVC_INVALID || decoder->serial) return TB_AVC_CODEC;
  bytes[5] ^= 1;
  return tb_avc_submit(decoder, &copy, frame);
}

static int run_decode(FILE *stream, int pass, int reordered) {
  TbMediaFile media;
  TbMediaSessionConfig config = {0};
  const TbMediaFileBuffers buffers = {g_init, g_fragment, g_samples, sizeof(g_init),
                                     sizeof(g_fragment), sizeof(g_samples)/sizeof(g_samples[0])};
  TbAvcDecoder decoder = {0};
  TbAvcMemory memory = {g_packet, g_picture, sizeof(g_packet), sizeof(g_picture),
                        NULL, decoder_alloc, decoder_free};
  TbMediaQueue *vq, *aq;
  const TbFmp4Track *track;
  TbAvcFrame frame;
  TbAvcResult rc = TB_AVC_INVALID;
  unsigned vi, i, packets = 0, frames = 0, wrapped = 0, delayed = 0, pumps = 0, stage = 1;
  uint32_t packet_bytes = 0;
  int ok = 0, eof = 0;
#ifdef TB_AVC_VIDEO_PRESENT
  TbVideoProbe present = {0};
  void *probe = &present;
#else
  void *probe = NULL;
#endif
  config.pool = g_pool; config.pool_bytes = sizeof(g_pool);
  for (i = 0; i < 2; ++i) {
    config.items[i] = g_items[i]; config.item_capacity[i] = 128;
    config.track_bytes[i] = i ? 256u * 1024u : 768u * 1024u;
    config.track_max_bytes[i] = config.track_bytes[i];
    config.track_max_duration_us[i] = TB_MEDIA_SESSION_HIGH_US;
  }
  CHECK(tb_media_file_init(&media, stream, &buffers, &config) == TB_MEDIA_FILE_OK);
  vi = media.reader.tracks[0].track_id == media.session.video_track_id ? 0u : 1u;
  track = &media.reader.tracks[vi];
  vq = &media.session.queues[vi]; aq = &media.session.queues[1u - vi];
  CHECK(track->config_offset <= media.reader.init_size &&
        track->config_size <= media.reader.init_size - track->config_offset);
  stage = 2;
  if (!pass) {
    /* Opening with a too-small output surface must roll back the codec. */
    memory.picture_capacity = 16;
    rc = tb_avc_open(&decoder, track, g_init + track->config_offset, track->config_size, &memory);
    CHECK(rc == TB_AVC_LIMIT && !decoder.codec && !g_alloc_current);
    memory.picture_capacity = sizeof(g_picture);
  }
  rc = tb_avc_open(&decoder, track, g_init + track->config_offset, track->config_size, &memory);
  CHECK(rc == TB_AVC_OK);
  if (pass || reordered) vq->byte_head = vq->storage_capacity - 2u;
#ifdef TB_AVC_VIDEO_PRESENT
  if (!reordered) CHECK(tb_video_probe_begin(&present, pass));
#endif
  stage = 3;
  while (!eof) {
    TbMediaQueueView view;
    TbMediaFileResult status = tb_media_file_pump(&media, 1);
    CHECK(++pumps <= 32u && (status == TB_MEDIA_FILE_OK || status == TB_MEDIA_FILE_EOF));
    eof = status == TB_MEDIA_FILE_EOF;
    /* Video-only probe: discard audio immediately, no audio clock implied. */
    while (tb_media_queue_consume(aq)) {}
    while (tb_media_queue_peek(vq, &view)) {
      ++packets;
      packet_bytes += view.size;
      if (view.second_size) {
        CHECK(packets == 1 && view.first_size == 2);
        ++wrapped;
      }
      if (pass && !reordered && packets == 1)
        rc = submit_repeated_sets(&decoder, &view, g_init + track->config_offset, &frame);
      else rc = tb_avc_submit(&decoder, &view, &frame);
      CHECK(rc == TB_AVC_OK || rc == TB_AVC_FRAME);
      if (rc == TB_AVC_FRAME) { CHECK(accept_frame(&frame, frames, probe, reordered)); ++frames; }
      CHECK(tb_media_queue_consume(vq) && packets <= 30);
    }
  }
  stage = 4;
  for (;;) {
    rc = tb_avc_drain(&decoder, &frame);
    if (rc == TB_AVC_END) break;
    CHECK(rc == TB_AVC_FRAME && accept_frame(&frame, frames, probe, reordered));
    ++frames; ++delayed;
  }
  CHECK(tb_avc_drain(&decoder, &frame) == TB_AVC_END && !decoder.delay &&
        packets == 30 && frames == 30 && delayed > 0 && wrapped == (unsigned)(pass || reordered));
  CHECK(decoder.packet_peak <= (reordered ? 3600u : 1200u) &&
        decoder.picture_bytes == TB_AVC_FRAME_BYTES &&
        (!reordered || packet_bytes > sizeof(g_packet)));
  TB_AVC_DIAGNOSTIC("AVC streaming (%s): %u packets, %u delayed, %u wrapped; input %lu B; peak Annex B %lu/%u B; I420 %lu B\n",
                    reordered ? "B frames" : "baseline", packets, delayed, wrapped,
                    (unsigned long)packet_bytes, (unsigned long)decoder.packet_peak,
                    (unsigned)sizeof(g_packet), (unsigned long)decoder.picture_bytes);
  ok = 1;
cleanup:
#ifdef TB_AVC_VIDEO_PRESENT
  if (!reordered) ok = tb_video_probe_end(&present, g_present_log, ok);
#endif
  if (!ok) TB_AVC_DIAGNOSTIC("AVC stage=%u result=%d codec_error=%lu packets=%u frames=%u\n",
                             stage, (int)rc, (unsigned long)decoder.codec_error, packets, frames);
  tb_avc_close(&decoder);
  return ok && !g_alloc_current;
}

int tb_test_avc_decode(uint32_t *peak_bytes) {
  char path[MAX_PATH];
  FILE *stream;
  uint32_t pass;
  if (!packet_cases()) { TB_AVC_DIAGNOSTIC("AVC packet validation failed\n"); return 1; }
  if (!tb_media_colorbars_size ||
      tb_media_colorbars_yuv_size != 30u * TB_AVC_FRAME_BYTES ||
      !GetTempFileNameA(".", "tba", 0, path)) return 1;
  stream = fopen(path, "w+b");
  if (!stream) { DeleteFileA(path); return 1; }
  if (fwrite(tb_media_colorbars, 1, tb_media_colorbars_size, stream) !=
      tb_media_colorbars_size) { fclose(stream); DeleteFileA(path); return 1; }
  for (pass = 0; pass < 2; ++pass) {
    if (!run_decode(stream, (int)pass, 0)) {
      fclose(stream); DeleteFileA(path);
      TB_AVC_DIAGNOSTIC("AVC frame/reference pass %lu failed\n", (unsigned long)pass);
      return 1;
    }
  }
  fclose(stream);
  stream = fopen(path, "w+b");
  if (!stream) { DeleteFileA(path); return 1; }
  if (!tb_media_reordered_size ||
      fwrite(tb_media_reordered, 1, tb_media_reordered_size, stream) != tb_media_reordered_size ||
      !run_decode(stream, 0, 1)) {
    fclose(stream); DeleteFileA(path);
    TB_AVC_DIAGNOSTIC("AVC B-frame order/reference failed\n");
    return 1;
  }
  fclose(stream); DeleteFileA(path);
  if (peak_bytes) *peak_bytes = g_alloc_peak;
  return 0;
}

#if defined(TB_AVC_VIDEO_PRESENT)
int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR cmd, int show) {
  static const char marker[] __attribute__((used)) = "TBDEBUG 1";
  char value[16];
  uint32_t peak = 0;
  int ok, debug = 0;
  (void)instance; (void)previous; (void)cmd; (void)show;
  g_present_log = stdout;
  if (GetPrivateProfileStringA("Debug", "auto_develop", "", value, sizeof(value),
                               ".\\timebridge.ini") && lstrcmpiA(value, "true") == 0) {
    char line[32];
    FILE *script = fopen("test.tbs", "r");
    if (!script) return 1;
    ok = fgets(line, sizeof(line), script) && strlen(line) == sizeof(marker) &&
         memcmp(line, marker, sizeof(marker)-1u) == 0 && line[sizeof(marker)-1u] == '\n' &&
         fgets(line, sizeof(line), script) && strcmp(line, "EXIT\n") == 0 &&
         fgetc(script) == EOF && !ferror(script);
    fclose(script);
    if (!ok || !(g_present_log = fopen("OUT/DEBUG.LOG", "w"))) return 1;
    debug = 1;
  }
  ok = tb_video_probe_tests(g_present_log) && !tb_test_avc_decode(&peak);
  if (ok) fprintf(g_present_log, "Video presentation passed; decoder allocation peak %lu bytes\n", (unsigned long)peak);
  if (debug) {
    FILE *result;
    if (fclose(g_present_log)) ok = 0;
    result = fopen("OUT/RESULT.TXT", "w");
    if (!result) return 1;
    if (fputs(ok ? "status=ok\n" : "status=failed\n", result) == EOF) ok = 0;
    if (fclose(result)) ok = 0;
  }
  return ok ? 0 : 1;
}
#elif !defined(TB_AVC_DECODE_EMBEDDED)
int main(void) {
  uint32_t peak_bytes = 0;
  if (tb_test_avc_decode(&peak_bytes)) return 1;
  printf("AVC decode: 30 YUV420P frames match reference; decoder allocation peak %lu bytes\n",
         (unsigned long)peak_bytes);
  return 0;
}
#endif
