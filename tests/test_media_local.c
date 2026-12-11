#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <malloc.h>
#include <string.h>
#include "../src/media_local.h"
#include "../win32/wave_audio.h"
#include "faad_probe_alloc.h"
#ifdef TB_TEST_NETWORK_AV
#include "../win32/media_prefetch.h"
#include "../win32/media_http.h"
#endif

#define CHECK(x) do { if (!(x)) { fprintf(log, "A/V line %u: %s\n", (unsigned)__LINE__, #x); goto cleanup; } } while (0)
#define WI 160u
#define HE 120u
#define RATE 44100u
#define FRAME_BYTES (WI*HE*3u/2u)
#define DIB_BYTES (WI*HE*4u)
#define AVC_LIMIT (24u*1024u*1024u)
#define FAAD_LIMIT (64u*1024u)

extern const uint8_t tb_media_colorbars[], tb_media_reordered[], tb_media_colorbars_pcm[], tb_media_colorbars_bgra[];
extern const uint32_t tb_media_colorbars_size, tb_media_reordered_size, tb_media_colorbars_pcm_size, tb_media_colorbars_bgra_size;
static uint8_t pool[TB_MEDIA_SESSION_POOL_MIN], init_bytes[2048], packet[4096], wrap[8192];
#ifdef TB_TEST_NETWORK_AV
static uint8_t fragment[128u*1024u]; /* large fifth fragment from Range fixture */
static TbMediaPrefetch reader;
static TbMediaHttp io;
static uint32_t in_flight, max_step_ms, advanced_during_read;
static char url[128];
static int open_http(void *ctx, int (*cancel)(void *), void *user, TbMediaSource *out) {
  return tb_media_http_open(ctx, url, cancel, user, out);
}
static void close_http(void *ctx) { tb_media_http_close(ctx); }
static TbMediaFileResult observe_pump(void *ctx, TbMediaSession *session, int playing) {
  TbMediaFileResult rc = tb_media_prefetch_pump(ctx, session, playing);
  if (rc == TB_MEDIA_FILE_IN_FLIGHT) ++in_flight;
  return rc;
}
#else
static uint8_t fragment[16384];
#endif
static DECLSPEC_ALIGN(16) uint8_t yuv[FRAME_BYTES], faad_arena[FAAD_LIMIT];
static void *faad_blocks[16];
static unsigned faad_attempts, faad_live, bad_free;
static size_t faad_used, faad_peak;
static TbMediaQueueItem items[2][128];
static TbFmp4Sample samples[64];
static TbLocalMedia player;

typedef struct { void *pointer; uint32_t size; } Block;
static Block avc_blocks[512];
static uint32_t avc_live, avc_peak;

void *tb_faad_probe_alloc(size_t size) {
  size_t at = (faad_used + 15u) & ~(size_t)15u;
  if (!size || faad_attempts >= sizeof(faad_blocks)/sizeof(*faad_blocks) ||
      at > sizeof(faad_arena) || size > sizeof(faad_arena) - at) return NULL;
  faad_used = at + size;
  if (faad_used > faad_peak) faad_peak = faad_used;
  ++faad_live;
  return faad_blocks[faad_attempts++] = faad_arena + at;
}
void tb_faad_probe_free(void *ptr) {
  unsigned i;
  if (!ptr) return;
  for (i = 0; i < faad_attempts; ++i) if (faad_blocks[i] == ptr) {
    faad_blocks[i] = NULL; --faad_live; return;
  }
  bad_free = 1;
}
static void *avc_alloc(void *ctx, int32_t alignment, int32_t size) {
  unsigned i;
  void *p;
  (void)ctx;
  if (alignment <= 0 || (alignment & (alignment-1)) || size <= 0 || (uint32_t)size > AVC_LIMIT-avc_live)
    return NULL;
  for (i = 0; i < sizeof(avc_blocks)/sizeof(*avc_blocks); ++i) if (!avc_blocks[i].pointer) {
    p = _aligned_malloc((size_t)size, (size_t)alignment);
    if (!p) return NULL;
    avc_blocks[i].pointer = p; avc_blocks[i].size = (uint32_t)size;
    avc_live += (uint32_t)size;
    if (avc_live > avc_peak) avc_peak = avc_live;
    return p;
  }
  return NULL;
}
static void avc_free(void *ctx, void *p) {
  unsigned i;
  (void)ctx;
  if (!p) return;
  for (i = 0; i < sizeof(avc_blocks)/sizeof(*avc_blocks); ++i) if (avc_blocks[i].pointer == p) {
    avc_live -= avc_blocks[i].size; avc_blocks[i].pointer = NULL; avc_blocks[i].size = 0;
    _aligned_free(p); return;
  }
  bad_free = 1;
}
int tb_avc_version_snprintf(char *buf, size_t cap, const char *format, ...) {
  static const char msg[] = "Ittiam H264VDEC 05.00";
  (void)format;
  if (cap) {
    size_t len = sizeof(msg)-1 < cap-1 ? sizeof(msg)-1 : cap-1;
    memcpy(buf, msg, len); buf[len] = 0;
  }
  return sizeof(msg)-1;
}

typedef struct {
  TbWaveAudio wave;
  TbVideoPlan plan;
  HBITMAP dib;
  uint32_t *pixels;
  int16_t pcm[2*TB_AAC_FRAMES], *leased;
  uint32_t block[TB_LOCAL_AUDIO_BLOCKS], head, count, rem;
  uint64_t played, submitted, last_pts;
  unsigned shown, max_late, max_error;
  int device, reordered, paused;
  MMRESULT mm;
} Output;
static Output out;
#ifdef TB_TEST_SYNC_CUES
extern const uint8_t tb_media_sync_cues[];
extern const uint32_t tb_media_sync_cues_size;
#define CUE_COUNT 3u
#define CUE_QUIET (RATE/20u)
#define CUE_DELTA_LIMIT_US 80000u
static struct {
  uint32_t begin[CUE_COUNT], end[CUE_COUNT], flash_clock[CUE_COUNT], flash_pts[CUE_COUNT];
  unsigned count;
  int enabled;
} cues;

static int cue_audio(Output *o, unsigned frames) {
  for (unsigned i=0; i<frames; ++i) {
    int l=o->leased[i*2u], r=o->leased[i*2u+1u];
    if ((l<0?-l:l)<6000 || (r<0?-r:r)<6000) continue;
    uint32_t at=(uint32_t)o->submitted+i;
    if (!cues.count || at-cues.end[cues.count-1u]>CUE_QUIET) {
      if (cues.count==CUE_COUNT) return 0;
      cues.begin[cues.count++]=at;
    }
    cues.end[cues.count-1u]=at;
  }
  return 1;
}

static int cue_video(const Output *o, const TbVideoInterval *pts, uint64_t clock) {
  static const uint32_t onset[CUE_COUNT]={523275u,1273275u,2023275u};
  static const unsigned level[CUE_COUNT]={255,179,109};
  unsigned idx=0;
  unsigned pixel=o->pixels[(HE/2u)*WI+WI/2u]&255u;
  while (idx<CUE_COUNT && pts->start_us>=onset[idx]+166667u) ++idx;
  unsigned want=idx<CUE_COUNT && pts->start_us>=onset[idx]?level[idx]:0;
  if (pixel+3u<want || pixel>want+3u) return 0;
  if (want && !cues.flash_clock[idx]) {
    cues.flash_pts[idx]=(uint32_t)pts->start_us;
    cues.flash_clock[idx]=(uint32_t)clock;
  }
  return 1;
}

static int cue_report(FILE *log, int device) {
  /* First decoded samples of all three tones, independently checked with
   * FFmpeg. Small tolerance covers decoder rounding and threshold crossing. */
  static const uint32_t expected[CUE_COUNT]={23078u,56149u,89227u};
  if (cues.count!=CUE_COUNT) return 0;
  for (unsigned i=0; i<CUE_COUNT; ++i) {
    uint32_t tone=(uint32_t)((uint64_t)cues.begin[i]*1000000u/RATE);
    long delta=(long)cues.flash_clock[i]-(long)tone;
    uint32_t span=cues.end[i]-cues.begin[i];
    fprintf(log,"Cue %u %s: PCM onset %lu us, frame PTS %lu us, frame submitted at audio clock %lu us, delta %+ld us\n",
            i+1u,device?"waveOut":"model",(unsigned long)tone,(unsigned long)cues.flash_pts[i],
            (unsigned long)cues.flash_clock[i],delta);
    if (!cues.flash_clock[i] || cues.begin[i]+8u<expected[i] || cues.begin[i]>expected[i]+8u ||
        span<4300u || span>4500u || delta< -2000L || delta>(long)CUE_DELTA_LIMIT_US) return 0;
  }
  return 1;
}
#endif

static int sink_open(void *ctx, uint32_t rate, unsigned channels) {
  Output *o = ctx;
  BITMAPINFO info = {0};
  void *pixels = NULL;
  if (rate != RATE || channels != 2) return 0;
  if (o->device) {
    o->mm = tb_wave_open(&o->wave, rate, channels);
    if (o->mm) return 0;
  }
  info.bmiHeader.biSize = sizeof(info.bmiHeader); info.bmiHeader.biWidth = WI;
  info.bmiHeader.biHeight = -(LONG)HE; info.bmiHeader.biPlanes = 1;
  info.bmiHeader.biBitCount = 32;
  o->dib = CreateDIBSection(NULL, &info, DIB_RGB_COLORS, &pixels, NULL, 0);
  o->pixels = pixels;
  o->paused = 1;
  return o->dib && o->pixels && tb_video_plan(&o->plan, WI, HE, 0, 0, WI, HE, WI, HE, TB_VIDEO_601_LIMITED);
}
static int sink_close(void *ctx) {
  Output *o = ctx;
  if (o->wave.device && (o->mm = tb_wave_close(&o->wave)) != MMSYSERR_NOERROR) return 0;
  if (o->dib && !DeleteObject(o->dib)) return 0;
  o->dib = NULL; o->pixels = NULL; o->leased = NULL;
  o->count = 0;
  return 1;
}
static int sink_pause(void *ctx, int paused) {
  Output *o = ctx;
  if (o->device && (o->mm = tb_wave_set_paused(&o->wave, paused)) != MMSYSERR_NOERROR) return 0;
  o->paused = paused;
  return 1;
}
static int16_t *sink_acquire(void *ctx) {
  Output *o = ctx;
  if (o->leased) return NULL;
  o->leased = o->device ? tb_wave_acquire(&o->wave) :
                          o->count < TB_LOCAL_AUDIO_BLOCKS ? o->pcm : NULL;
  return o->leased;
}
static int sink_commit(void *ctx, unsigned frames) {
  Output *o = ctx;
  unsigned i;
  if (!o->leased || frames > TB_AAC_FRAMES) return 0;
#ifdef TB_TEST_SYNC_CUES
  if (cues.enabled) { if (!cue_audio(o, frames)) return 0; }
  else
#endif
  for (i = 0; i < frames*2u; ++i) {
    uint64_t at = o->submitted*2u+i;
    int value = o->leased[i];
    if (o->reordered) {
      if (at >= 1024*2 && at < 7350*2 && value != 0) return 0;
    } else {
      const uint8_t *ref;
      int diff;
      if (at*2u >= tb_media_colorbars_pcm_size) return 0;
      ref = tb_media_colorbars_pcm + (size_t)at*2u;
      diff = ref[0] | ((int)ref[1]<<8);
      if (diff >= 32768) diff -= 65536;
      diff -= value;
      if (diff < -2 || diff > 2) return 0;
    }
  }
  if (o->device && (o->mm = tb_wave_commit(&o->wave, frames)) != MMSYSERR_NOERROR) return 0;
  if (!o->device && frames) o->block[(o->head + o->count++) % TB_LOCAL_AUDIO_BLOCKS] = frames;
  o->submitted += frames; o->leased = NULL;
  return 1;
}
static unsigned sink_pending(void *ctx) {
  Output *o = ctx;
  return o->device ? tb_wave_pending(&o->wave) : o->count;
}
static int sink_position(void *ctx, uint64_t *played, unsigned *pending) {
  Output *o = ctx;
  if (o->device) {
    o->mm = tb_wave_position(&o->wave, played);
    *pending = tb_wave_pending(&o->wave);
    return o->mm == MMSYSERR_NOERROR;
  }
  *played = o->played; *pending = o->count;
  return 1;
}
static void simulate(Output *o, unsigned elapsed_ms) {
  unsigned frames;
  if (o->device || o->paused || !o->count) return;
  frames = (elapsed_ms * RATE + o->rem) / 1000u;
  o->rem = (elapsed_ms * RATE + o->rem) % 1000u;
  while (frames && o->count) {
    unsigned eat = frames < o->block[o->head] ? frames : o->block[o->head];
    o->block[o->head] -= eat; o->played += eat; frames -= eat;
    if (!o->block[o->head]) { --o->count; o->head = (o->head + 1) % TB_LOCAL_AUDIO_BLOCKS; }
  }
}
static int sink_present(void *ctx, const TbAvcFrame *f, const TbVideoInterval *pts, uint64_t clock) {
  Output *o = ctx;
  unsigned late = (unsigned)((clock - pts->start_us) / 1000u), i;
  if (f->width != WI || f->height != HE || (o->shown && pts->start_us <= o->last_pts) ||
      tb_video_action(pts, clock) != TB_VIDEO_SHOW ||
      !tb_video_bgra(&o->plan, f->planes, o->pixels, WI*4u, DIB_BYTES)) return 0;
#ifdef TB_TEST_SYNC_CUES
  if (cues.enabled) { if (!cue_video(o, pts, clock)) return 0; }
  else
#endif
  if (!o->shown && !o->reordered && f->serial == 1) {
    const uint8_t *dst = (const uint8_t *)o->pixels;
    if (tb_media_colorbars_bgra_size != DIB_BYTES) return 0;
    for (i = 0; i < DIB_BYTES; ++i) {
      int d = (int)dst[i]-tb_media_colorbars_bgra[i];
      unsigned err = (unsigned)(d < 0 ? -d : d);
      if (err > ((i&3u) == 3u ? 0u : 3u)) return 0;
      if (err > o->max_error) o->max_error = err;
    }
  }
  if (!o->shown && o->reordered && (!pts->start_us || clock < 166667u)) return 0;
  o->last_pts = pts->start_us;
  if (late > o->max_late) o->max_late = late;
  ++o->shown;
  return 1;
}

static void setup_memory(TbLocalMemory *target) {
  TbLocalMemory memory = {0};
  unsigned i;
  memory.file.init = init_bytes; memory.file.init_capacity = sizeof(init_bytes);
  memory.file.fragment = fragment; memory.file.fragment_capacity = sizeof(fragment);
  memory.file.samples = samples; memory.file.sample_capacity = sizeof(samples)/sizeof(*samples);
  memory.queues.pool = pool; memory.queues.pool_bytes = sizeof(pool);
  for (i = 0; i < 2; ++i) {
    memory.queues.items[i] = items[i]; memory.queues.item_capacity[i] = 128;
    memory.queues.track_bytes[i] = i ? 256u*1024u : 768u*1024u;
    memory.queues.track_max_bytes[i] = memory.queues.track_bytes[i];
    memory.queues.track_max_duration_us[i] = TB_MEDIA_SESSION_HIGH_US;
  }
  memory.avc.packet = packet; memory.avc.packet_capacity = sizeof(packet);
  memory.avc.picture = yuv; memory.avc.picture_capacity = sizeof(yuv);
  memory.avc.allocate = avc_alloc; memory.avc.release = avc_free;
  memory.aac_wrap = wrap; memory.aac_wrap_capacity = sizeof(wrap);
  *target = memory;
}

static int run(FILE *stream, FILE *log, int device, int reordered, int cancel, const char *route) {
  TbLocalMemory memory = {0};
  const TbLocalOutput callbacks = {&out, sink_open, sink_close, sink_pause,
      sink_acquire, sink_commit, sink_pending, sink_position, sink_present, NULL};
  TbLocalResult rc = TB_LOCAL_INVALID;
  DWORD start = GetTickCount();
  uint64_t now = 0;
  unsigned ticks = 0, did_pause = 0;
  uint64_t target = reordered ? 117600u : 111274u;
  int ok = 0, allowed_drop = device ? 4 : 0;
#ifdef TB_TEST_NETWORK_AV
  uint64_t frozen_at = 0;
  unsigned frozen_steps = 0;
  int slow = route && !strcmp(route, "buffer"), changed = route && !strcmp(route, "break");
#endif
  CHECK(!avc_live && !faad_live && !bad_free);
  memset(&out, 0, sizeof(out));
  out.device = device; out.reordered = reordered;
  faad_attempts = 0; faad_used = 0;
  setup_memory(&memory);
#ifdef TB_TEST_NETWORK_AV
  if (route) {
    const TbMediaBackend backend = { &io, open_http, close_http };
    const TbFmp4Track *tracks;
    TbMediaFileResult info;
    uint32_t track_count, size;
    in_flight = max_step_ms = advanced_during_read = 0;
    if (!tb_media_prefetch_start(&reader, &backend, &memory.file)) {
      fprintf(log, "prefetch start error=%lu\n", (unsigned long)GetLastError());
      goto cleanup;
    }
    while ((info = tb_media_prefetch_info(&reader, &tracks, &track_count, &size)) == TB_MEDIA_FILE_IN_FLIGHT) {
      CHECK(GetTickCount()-start < 12000u);
      CHECK(WaitForSingleObject(tb_media_prefetch_ready(&reader), 50) != WAIT_FAILED);
    }
    CHECK(info == TB_MEDIA_FILE_OK);
    rc = tb_local_open_async(&player, &memory, &callbacks, tracks, track_count, size, observe_pump, &reader);
  } else
#else
  (void)route;
#endif
    rc = tb_local_open(&player, stream, &memory, &callbacks);
  CHECK(rc == TB_LOCAL_WAIT);
  if (reordered) {
    TbMediaQueue *aq = &player.input.session.queues[player.audio_slot];
    TbMediaQueue *vq = &player.input.session.queues[1u-player.audio_slot];
    aq->byte_head = aq->storage_capacity - 1u;
    vq->byte_head = vq->storage_capacity - 2u;
  }
  while (rc != TB_LOCAL_DONE) {
    if (device) now = (uint64_t)(GetTickCount() - start)*1000u;
    else { simulate(&out, 5); now += 5000u; }
    CHECK(++ticks < 4000 && (route ? GetTickCount()-start < 16000u : now < 8000000u));
#ifdef TB_TEST_NETWORK_AV
    if (route) {
      DWORD begin = GetTickCount(), elapsed;
      uint32_t requests = in_flight;
      uint64_t played = player.stats.pcm_played;
      rc = tb_local_step(&player, now);
      elapsed = GetTickCount()-begin;
      if (elapsed > max_step_ms) max_step_ms = elapsed;
      if (requests != in_flight && player.stats.pcm_played > played) ++advanced_during_read;
      if (player.buffering) {
        if (!frozen_steps) frozen_at = player.clock_us;
        CHECK(frozen_at == player.clock_us && played <= player.stats.pcm_played);
        ++frozen_steps;
      }
      if (changed && rc < 0) {
        CHECK(rc == TB_LOCAL_INPUT && player.stats.refills == 4 && !player.input.session.eof &&
              player.aac.packets <= 87u && player.stats.video_submitted <= 24u);
        ok = 1;
        break;
      }
    } else
#endif
      rc = tb_local_step(&player, now);
    CHECK(rc >= 0);
    if (cancel && player.stats.shown >= 2) { ok = 1; break; }
    if (!did_pause && player.clock_us >= 500000u && player.clock_us < 1000000u) {
      uint64_t frozen, after, submitted = player.stats.pcm_submitted, stamp = player.clock_us;
      unsigned pending;
      CHECK(tb_local_pause(&player, 1, now) == TB_LOCAL_WAIT &&
            sink_position(&out, &frozen, &pending));
      if (device) { Sleep(160); now = (uint64_t)(GetTickCount() - start)*1000u; }
      else { simulate(&out, 160); now += 160000u; }
      CHECK(tb_local_step(&player, now) == TB_LOCAL_WAIT && sink_position(&out, &after, &pending) &&
            after == frozen && player.stats.pcm_submitted == submitted && player.clock_us == stamp &&
            tb_local_pause(&player, 0, now) == TB_LOCAL_WAIT);
      ++did_pause;
    }
    if (route && rc != TB_LOCAL_DONE) {
      /* Win9x wall-clock quantization differs from the silent 5 ms model.
       * Advance the model faster than real time so the held range forces a
       * deterministic audio drain on both operating systems. */
      Sleep(device ? 5 : 1);
    }
    else if (device && rc != TB_LOCAL_DONE) Sleep(1);
  }
#ifdef TB_TEST_NETWORK_AV
  if (route) {
    CHECK(in_flight && max_step_ms < 1000u);
    if (changed) goto cleanup;
    CHECK(player.stats.refills == 5);
    if (slow) {
      CHECK(frozen_steps > 10 && advanced_during_read && player.stats.rebuffers == 1);
      if (!device) allowed_drop = 1;
    }
    else CHECK(!player.stats.rebuffers);
  }
#endif
  if (cancel) { CHECK(ok && player.stats.shown < 30); goto cleanup; }
  CHECK(did_pause == 1 && player.stats.video_submitted == 30 &&
        player.stats.shown + player.stats.dropped == 30 && player.stats.shown >= 30u-(unsigned)allowed_drop &&
        player.aac.packets == 109 && player.stats.pcm_submitted == target &&
        player.stats.pcm_played <= target && target-player.stats.pcm_played <= 45 &&
        player.stats.trimmed == 342 && player.stats.padded == (reordered ? 6326u : 0u) &&
        (!reordered || player.aac.peak_wrap > 0));
#ifdef TB_TEST_SYNC_CUES
  if (cues.enabled) CHECK(cue_report(log, device));
#endif
  fprintf(log, "A/V %s %s: PCM %lu/%lu, padding %lu trim %lu; AVC decoded %u shown %u dropped %u; "
               "max lateness %u ms, empty observations %u, pause passed, elapsed %lu ms\n",
          device ? "waveOut" : "model", reordered ? "B-frame" : "baseline",
          (unsigned long)player.stats.pcm_played, (unsigned long)player.stats.pcm_submitted,
          (unsigned long)player.stats.padded, (unsigned long)player.stats.trimmed,
          player.stats.video_submitted, player.stats.shown, player.stats.dropped,
          out.max_late, player.stats.underruns, (unsigned long)(now / 1000u));
  ok = 1;
cleanup:
  if (!ok) fprintf(log, "A/V failed: result=%d mm=%u avc=%lu aac=%d pcm=%lu/%lu video=%lu/%lu\n",
                   (int)rc, (unsigned)out.mm, (unsigned long)player.avc.codec_error, player.aac.error,
                   (unsigned long)player.stats.pcm_played, (unsigned long)player.stats.pcm_submitted,
                   (unsigned long)player.stats.shown, (unsigned long)player.stats.video_submitted);
#ifdef TB_TEST_NETWORK_AV
  if (route) {
    if (!tb_media_prefetch_close(&reader, 12000)) ExitProcess(1);
    if (changed && io.error != TB_MEDIA_HTTP_CHANGED) ok = 0;
    fprintf(log, "network %s: inflight %lu, progressed %lu, frozen checks %u, rebuffers %u, max step %lu ms, GETs %u, status %d\n",
            route, (unsigned long)in_flight, (unsigned long)advanced_during_read, frozen_steps,
            player.stats.rebuffers, (unsigned long)max_step_ms, io.gets, (int)io.error);
  }
#endif
  if (!tb_local_close(&player) || avc_live || faad_live || bad_free) ok = 0;
  return ok;
}

#ifdef TB_TEST_NETWORK_AV
static TbMediaFileResult await_pump(TbMediaSession *session, int playing) {
  DWORD start = GetTickCount();
  TbMediaFileResult rc;
  while ((rc = tb_media_prefetch_pump(&reader, session, playing)) == TB_MEDIA_FILE_IN_FLIGHT) {
    if (GetTickCount()-start > 6000u ||
        WaitForSingleObject(tb_media_prefetch_ready(&reader), 50) == WAIT_FAILED)
      return TB_MEDIA_FILE_IO_ERROR;
  }
  return rc;
}
static void drain_queue(TbMediaSession *session, unsigned total[2]) {
  unsigned i;
  for (i = 0; i < 2; ++i)
    while (tb_media_queue_consume(&session->queues[i])) ++total[i];
}
static int backpressure(FILE *log) {
  const TbMediaBackend backend = { &io, open_http, close_http };
  TbMediaFileBuffers b = {init_bytes, fragment, samples, sizeof(init_bytes), sizeof(fragment), 64};
  TbMediaSessionConfig cfg = {0};
  TbMediaSession session;
  const TbFmp4Track *tracks;
  TbMediaFileResult rc;
  DWORD start = GetTickCount();
  uint32_t track_count, init_size, held;
  unsigned i, total[2] = {0};
  int ok = 0;
  cfg.pool = pool; cfg.pool_bytes = sizeof(pool);
  for (i = 0; i < 2; ++i) {
    cfg.items[i] = items[i]; cfg.item_capacity[i] = 128;
    cfg.track_bytes[i] = (i ? 256u : 768u)*1024u;
    cfg.track_max_duration_us[i] = TB_MEDIA_SESSION_HIGH_US;
  }
  cfg.track_max_bytes[0] = cfg.track_bytes[0]; cfg.track_max_bytes[1] = 5500;
  CHECK(tb_media_prefetch_start(&reader, &backend, &b));
  while ((rc = tb_media_prefetch_info(&reader, &tracks, &track_count, &init_size)) == TB_MEDIA_FILE_IN_FLIGHT) {
    CHECK(GetTickCount()-start < 6000u);
    CHECK(WaitForSingleObject(tb_media_prefetch_ready(&reader), 50) != WAIT_FAILED);
  }
  CHECK(rc == TB_MEDIA_FILE_OK && tb_media_session_init_tracks(&session, &cfg, tracks, track_count));
  CHECK(await_pump(&session, 0) == TB_MEDIA_FILE_OK && await_pump(&session, 0) == TB_MEDIA_FILE_OK);
  CHECK(await_pump(&session, 1) == TB_MEDIA_FILE_WAIT && reader.fragment.count == 28);
  held = reader.reader.offset;
  for (i = 0; i < 10; ++i) CHECK(tb_media_prefetch_pump(&reader, &session, 1) == TB_MEDIA_FILE_WAIT);
  CHECK(reader.reader.offset == held && session.queues[0].item_count == 12 && session.queues[1].item_count == 44);
  drain_queue(&session, total);
  CHECK(tb_media_prefetch_pump(&reader, &session, 1) == TB_MEDIA_FILE_OK && reader.reader.offset == held);
  for (i = 0; i < 2; ++i) {
    drain_queue(&session, total);
    CHECK(await_pump(&session, 1) == TB_MEDIA_FILE_OK);
  }
  drain_queue(&session, total);
  CHECK(await_pump(&session, 1) == TB_MEDIA_FILE_EOF && session.eof && total[0] == 30 && total[1] == 109);
  ok = 1;
cleanup:
  if (!tb_media_prefetch_close(&reader, 12000)) ExitProcess(1);
  if (ok) fprintf(log, "held fragment survived 10 retries without new reads; %u GETs, %u/%u samples\n",
                  io.gets, total[0], total[1]);
  return ok;
}
#endif

extern const uint8_t tb_media_video_only[];
extern const uint32_t tb_media_video_only_size;

static int unavailable(void *ctx) {
  unsigned *calls = ctx;
  ++*calls;
  return 0;
}

static int test_video_only(FILE *log) {
  TbLocalMemory memory;
  TbLocalOutput callbacks = {0};
  TbLocalResult rc;
  uint64_t now = 6200000u, held;
  unsigned ticks, calls = 0;
  char path[MAX_PATH];
  FILE *f = NULL;
  int ok = 0;
  if (!GetTempFileNameA(".", "tbv", 0, path)) return 0;
  f = fopen(path, "w+b");
  CHECK(f);
  setup_memory(&memory);
  memory.aac_wrap = NULL;
  memory.aac_wrap_capacity = 0;
  CHECK(fwrite(tb_media_video_only, 1, tb_media_video_only_size, f) == tb_media_video_only_size);
  memset(&out, 0, sizeof(out));
  /* Prepare a real DIB for frame comparisons, with no device or PCM access. */
  CHECK(sink_open(&out, RATE, 2));
  callbacks.ctx = &out;
  callbacks.present = sink_present;
  CHECK(tb_local_open(&player, f, &memory, &callbacks) == TB_LOCAL_WAIT);
  CHECK(player.input.reader.track_count == 1u && !player.input.session.audio_track_id &&
        !player.input.session.queues[1].storage && !player.sink_live && !player.aac.codec);
  for (ticks = 0; ticks < 100 && !out.shown; ++ticks) {
    CHECK(tb_local_step(&player, now) >= TB_LOCAL_WAIT);
    now += 5000u;
  }
  CHECK(out.shown == 1 && player.clock_us == 0 && out.last_pts == 0);
  CHECK(tb_local_pause(&player, 1, now) == TB_LOCAL_WAIT);
  held = player.clock_us;
  now += 5000000u;
  CHECK(tb_local_step(&player, now) == TB_LOCAL_WAIT && player.clock_us == held && out.shown == 1);
  CHECK(tb_local_pause(&player, 0, now) == TB_LOCAL_WAIT);
  for (ticks = 0; ticks < 600; ++ticks) {
    rc = tb_local_step(&player, now += 5000u);
    CHECK(rc >= TB_LOCAL_WAIT);
    if (rc == TB_LOCAL_DONE) break;
  }
  CHECK(rc == TB_LOCAL_DONE && out.shown == 30 && player.stats.video_submitted == 30 &&
        !player.stats.dropped && !player.stats.pcm_submitted &&
        player.clock_us >= player.video_end && player.clock_us - player.video_end <= 5000u);
  CHECK(tb_local_close(&player) && sink_close(&out));
  CHECK(!avc_live && !faad_live && !bad_free);
  {
    int closed = fclose(f);
    f = NULL;
    CHECK(closed == 0);
  }
  f = fopen(path, "w+b");
  CHECK(f && fwrite(tb_media_colorbars, 1, tb_media_colorbars_size, f) == tb_media_colorbars_size);
  callbacks.ctx = &calls;
  callbacks.open = sink_open; callbacks.close = sink_close; callbacks.pause = sink_pause;
  callbacks.acquire = sink_acquire; callbacks.commit = sink_commit;
  callbacks.pending = sink_pending; callbacks.position = sink_position;
  callbacks.audio_available = unavailable;
  CHECK(tb_local_open(&player, f, &memory, &callbacks) == TB_LOCAL_NO_SOUND);
  CHECK(calls == 1 && player.input.reader.track_count == 2u && !player.avc.codec && !player.aac.codec);
  ok = 1;
cleanup:
  if (!tb_local_close(&player) || !sink_close(&out)) ok = 0;
  if (f) fclose(f);
  if (!DeleteFileA(path)) ok = 0;
  if (ok) fprintf(log, "Video-only: 30 frames / 0 drops, ordered PTS, BGRA, pause and final interval passed; A/V without device rejected after init\n");
  return ok;
}

static int fixture(FILE *log, int device, int reordered, int cancel) {
  const uint8_t *data = reordered ? tb_media_reordered : tb_media_colorbars;
  uint32_t size = reordered ? tb_media_reordered_size : tb_media_colorbars_size;
  char path[MAX_PATH];
  FILE *f;
  int ok = 0;
#ifdef TB_TEST_SYNC_CUES
  if (cues.enabled) { data=tb_media_sync_cues; size=tb_media_sync_cues_size; }
#endif
  if (!GetTempFileNameA(".", "tbm", 0, path)) return 0;
  f = fopen(path, "w+b");
  if (f) {
    ok = fwrite(data, 1, size, f) == size && run(f, log, device, reordered, cancel, NULL);
    fclose(f);
  }
  DeleteFileA(path);
  return ok;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR cmd, int show) {
  static const char marker[] __attribute__((used)) = "TBDEBUG 1";
  char value[16];
  FILE *log = stdout;
  int ok, i, debug = 0, device = 0;
  (void)instance; (void)previous; (void)cmd; (void)show;
  if (GetPrivateProfileStringA("Debug", "auto_develop", "", value, sizeof(value), ".\\timebridge.ini") &&
      lstrcmpiA(value, "true") == 0) {
    char line[32];
    FILE *script = fopen("test.tbs", "r");
    if (!script) return 1;
    ok = fgets(line, sizeof(line), script) && strlen(line) == sizeof(marker) &&
         memcmp(line, marker, sizeof(marker)-1u) == 0 && line[sizeof(marker)-1u] == '\n' &&
         fgets(line, sizeof(line), script);
#ifdef TB_TEST_SYNC_CUES
    if (ok && !strcmp(line, "LOG waveout\n")) { device=1; ok=fgets(line, sizeof(line), script)!=NULL; }
#endif
    ok = ok && !strcmp(line, "EXIT\n") && fgetc(script)==EOF && !ferror(script);
    fclose(script);
    if (!ok || !(log = fopen("OUT/DEBUG.LOG", "w"))) return 1;
    debug = 1;
  } else {
    device = GetEnvironmentVariableA("TB_MEDIA_TEST_DEVICE", value, sizeof(value)) == 1 && value[0] == '1';
  }
  fprintf(log, "Mode=%s; physical output devices=%u\n", device ? "waveOut" : "deterministic model (silent)",
          (unsigned)waveOutGetNumDevs());
#ifdef TB_TEST_NETWORK_AV
  /* The A/V probe uses the actual Range server, not temporary local files. */
  ok = debug || GetEnvironmentVariableA("TB_MEDIA_ORIGIN", NULL, 0) != 0;
  if (!ok)
#endif
  {
    ok = test_video_only(log) && fixture(log, device, 0, 0) && fixture(log, device, 1, 0);
#ifdef TB_TEST_SYNC_CUES
    if (ok) {
      cues.enabled=1;
      ok=fixture(log, device, 0, 0);
      cues.enabled=0;
    }
#endif
    for (i = 0; ok && i < 4; ++i) ok = fixture(log, device, i&1, 1);
    if (ok) fprintf(log, "Four queued cancellations passed; AVC allocations peak %lu B, AAC pool peak %lu B\n",
                    (unsigned long)avc_peak, (unsigned long)faad_peak);
  }
#ifdef TB_TEST_NETWORK_AV
  if (ok) {
    static const char *const routes[] = {"av", "buffer", "break"};
    char base[80];
    if (debug) {
#ifdef TB_MEDIA_TEST_CA
      strcpy(base, "https://192.168.64.1:8086");
#else
      strcpy(base, "http://192.168.64.1:8086");
#endif
    }
    else {
      DWORD n = GetEnvironmentVariableA("TB_MEDIA_ORIGIN", base, sizeof(base));
      ok = n && n < sizeof(base);
      net_set_ca_file("cacert.pem");
    }
    fprintf(log,"Async reader state: %lu B + HTTP %lu B; original fragment scratch reused\n",
            (unsigned long)sizeof(reader), (unsigned long)sizeof(io));
    for (i = 0; ok && i < 3; ++i) {
      sprintf(url, "%s/%s", base, routes[i]);
      ok = run(NULL, log, device, 0, 0, routes[i]);
    }
    if (ok) {
      sprintf(url, "%s/hold", base);
      ok = backpressure(log);
    }
    net_global_cleanup();
  }
#endif
  if (debug) {
    if (fclose(log)) ok = 0;
    log = fopen("OUT/RESULT.TXT", "w");
    if (!log) return 1;
    if (fputs(ok ? "status=ok\n" : "status=failed\n", log) == EOF) ok = 0;
    if (fclose(log)) ok = 0;
  }
  return ok ? 0 : 1;
}
