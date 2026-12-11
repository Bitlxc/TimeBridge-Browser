#include "../src/media_file.h"
#include "faad_probe_alloc.h"
#include <faad3.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>
#ifdef TB_AAC_PROBE_WAVE
#include "../win32/wave_audio.h"
#endif

#define ARENA_BYTES (64u * 1024u)
#define ALLOC_SLOTS 16u
#define AAC_PACKETS 109u
#define PCM_SAMPLES (1024u * 2u)
#define CHECK(expr) do { if (!(expr)) { \
  fprintf(log, "AAC line %u: %s\n", (unsigned)__LINE__, #expr); \
  goto cleanup; \
} } while (0)

extern const uint8_t tb_media_colorbars[];
extern const uint32_t tb_media_colorbars_size;
extern const uint8_t tb_media_colorbars_pcm[];
extern const uint32_t tb_media_colorbars_pcm_size;

/* Single-owner, test-only pool. Reuse is permitted only after every block
 * has been returned; independent handles are not supported in this probe. */
static DECLSPEC_ALIGN(16) uint8_t arena[ARENA_BYTES];
static void *blocks[ALLOC_SLOTS];
static size_t arena_used, peak_used;
static unsigned attempts, live_blocks, fail_at, invalid_free;
static uint8_t pool[TB_MEDIA_SESSION_POOL_MIN];
static uint8_t init_bytes[16u * 1024u], fragment_bytes[64u * 1024u];
static TbMediaQueueItem items[2][128];
static TbFmp4Sample samples[64];
static uint8_t wrap_bytes[8192];
static int16_t pcm[PCM_SAMPLES];

#ifdef TB_AAC_PROBE_WAVE
static TbWaveAudio wave;
#define WAVE_CHECK(expr) do { MMRESULT mm = (expr); if (mm != MMSYSERR_NOERROR) { \
  fprintf(log, "AAC wave line %u: %s => %u\n", (unsigned)__LINE__, #expr, (unsigned)mm); \
  goto cleanup; \
} } while (0)
#endif

void *tb_faad_probe_alloc(size_t size) {
  size_t start = (arena_used + 15u) & ~(size_t)15u;
  unsigned slot = attempts++;
  if (attempts == fail_at || slot >= ALLOC_SLOTS || !size ||
      start > sizeof(arena) || size > sizeof(arena) - start)
    return NULL;
  arena_used = start + size;
  if (arena_used > peak_used) peak_used = arena_used;
  ++live_blocks;
  return blocks[slot] = arena + start;
}

void tb_faad_probe_free(void *ptr) {
  unsigned i;
  if (!ptr) return;
  for (i = 0; i < ALLOC_SLOTS; ++i) {
    if (blocks[i] == ptr) {
      blocks[i] = NULL;
      --live_blocks;
      return;
    }
  }
  invalid_free = 1;
}

static int reset_arena(unsigned fail) {
  if (live_blocks || invalid_free) return 0;
  arena_used = 0;
  attempts = 0;
  fail_at = fail;
  return 1;
}

static int test_decode(FILE *stream, FILE *log) {
  TbMediaFile media;
  TbMediaFileBuffers buffers = {init_bytes, fragment_bytes, samples,
      sizeof(init_bytes), sizeof(fragment_bytes), sizeof(samples)/sizeof(samples[0])};
  TbMediaSessionConfig cfg = {0};
  const TbFmp4Track *track;
  const uint8_t *asc;
  faad_library_info library = {0};
  faad_config codec_cfg;
  faad_decoder *codec = NULL;
  faad_stream_info info = {0};
  unsigned pass, i, opens = 0, max_error = 0, packets = 0;
  int ok = 0;

  library.struct_size = sizeof(library);
  CHECK(faad_get_library_info(&library) == FAAD_OK && library.flags == 0 &&
        library.max_channels == 2);
  CHECK(faad_config_init(&codec_cfg, sizeof(codec_cfg)) == FAAD_OK);
  codec_cfg.stream_format = FAAD_STREAM_RAW;
  codec_cfg.output_format = FAAD_OUTPUT_16BIT;
  CHECK(tb_media_colorbars_pcm_size == AAC_PACKETS * sizeof(pcm));
  cfg.pool = pool;
  cfg.pool_bytes = sizeof(pool);
  for (i = 0; i < 2; ++i) {
    cfg.items[i] = items[i];
    cfg.item_capacity[i] = sizeof(items[i])/sizeof(items[i][0]);
    cfg.track_bytes[i] = i ? 256u * 1024u : 768u * 1024u;
    cfg.track_max_bytes[i] = cfg.track_bytes[i];
    cfg.track_max_duration_us[i] = TB_MEDIA_SESSION_HIGH_US;
  }

#ifdef TB_AAC_PROBE_WAVE
  CHECK(TB_WAVE_FRAMES * 2u == PCM_SAMPLES);
  fprintf(log, "AAC output devices=%u\n", (unsigned)waveOutGetNumDevs());
#endif
  for (pass = 0; pass < 2; ++pass) {
    unsigned audio, wrapped_packets = 0;
    int active = 0;
#ifdef TB_AAC_PROBE_WAVE
    DWORD wave_start = GetTickCount();
    uint64_t wave_frames = 0;
    unsigned underruns = 0;
#endif
    CHECK(tb_media_file_init(&media, stream, &buffers, &cfg) == TB_MEDIA_FILE_OK);
    audio = (media.reader.tracks[0].track_id == media.session.audio_track_id) ? 0u : 1u;
    track = &media.reader.tracks[audio];
    CHECK(track->track_id == media.session.audio_track_id &&
          track->audio_object_type == 2 && track->sample_rate == 44100 &&
          track->channels == 2 && track->timescale == 44100 &&
          track->config_offset <= media.reader.init_size && track->config_size >= 2 &&
          track->config_size <= media.reader.init_size - track->config_offset);
    asc = init_bytes + track->config_offset;
    CHECK(reset_arena(0));
    CHECK(faad_decoder_open(&codec_cfg, asc, track->config_size, &codec) == FAAD_OK && codec);
    opens = attempts;
    CHECK(opens > 0 && opens <= ALLOC_SLOTS && live_blocks == opens);
    info.struct_size = sizeof(info);
    CHECK(faad_decoder_get_info(codec, &info) == FAAD_OK &&
          info.max_output_bytes == sizeof(pcm) && info.sample_rate == 44100 &&
          info.channels == 2 && info.object_type == FAAD_OBJ_LC);
#ifdef TB_AAC_PROBE_WAVE
    if (!pass) WAVE_CHECK(tb_wave_open(&wave, info.sample_rate, info.channels));
#endif
    /* Start the second empty queue just before the physical end, so the
     * same first sample exercises both borrowed and stitched input paths. */
    if (pass) media.session.queues[audio].byte_head =
                  media.session.queues[audio].storage_capacity - 1u;

    packets = 0;
    for (;;) {
      TbMediaFileResult result = tb_media_file_pump(&media, active);
      TbMediaQueueView view;
      CHECK(result == TB_MEDIA_FILE_OK || result == TB_MEDIA_FILE_EOF);
      if (!active) active = tb_media_session_ready(&media.session);
      CHECK(result != TB_MEDIA_FILE_EOF || active);
      if (active) {
        TbMediaQueue *aq = &media.session.queues[audio];
        TbMediaQueue *vq = &media.session.queues[1u - audio];
        while (tb_media_queue_peek(aq, &view)) {
          const uint8_t *input = view.first;
          const uint8_t *reference;
          int16_t *output = pcm;
          uint32_t consumed, written, flags;
          CHECK(packets < AAC_PACKETS && view.size && view.size <= sizeof(wrap_bytes) &&
                view.dts == (uint64_t)packets * 1024u && view.pts == (int64_t)view.dts);
          if (view.second_size) {
            memcpy(wrap_bytes, view.first, view.first_size);
            memcpy(wrap_bytes + view.first_size, view.second, view.second_size);
            input = wrap_bytes;
            ++wrapped_packets;
          }
#ifdef TB_AAC_PROBE_WAVE
          if (!pass) {
            if (!wave.paused && !tb_wave_pending(&wave)) ++underruns;
            while (!(output = tb_wave_acquire(&wave))) {
              CHECK(!wave.paused && GetTickCount() - wave_start < 8000u);
              WAVE_CHECK(tb_wave_position(&wave, &wave_frames));
              Sleep(5);
            }
          }
#endif
          CHECK(faad_decode_frame(codec, input, view.size, &consumed,
                                  output, sizeof(pcm), &written, &flags) == FAAD_OK);
          CHECK(consumed == view.size && written == sizeof(pcm) &&
                flags == (packets ? 0u : FAAD_FRAME_FORMAT_CHANGED) && attempts == opens);
          reference = tb_media_colorbars_pcm + packets * sizeof(pcm);
          for (i = 0; i < PCM_SAMPLES; ++i) {
            int expect = reference[i*2u] | ((int)reference[i*2u+1u] << 8);
            int delta;
            if (expect >= 32768) expect -= 65536;
            delta = (int)output[i] - expect;
            if (delta < 0) delta = -delta;
            if ((unsigned)delta > max_error) max_error = (unsigned)delta;
          }
#ifdef TB_AAC_PROBE_WAVE
          if (!pass) {
            WAVE_CHECK(tb_wave_commit(&wave, written / wave.align));
            if (packets + 1u == TB_WAVE_SLOTS) {
              wave_start = GetTickCount();
              WAVE_CHECK(tb_wave_set_paused(&wave, 0));
            }
          }
#endif
          ++packets;
          CHECK(tb_media_queue_consume(aq));
        }
        while (tb_media_queue_consume(vq)) { }
      }
      if (result == TB_MEDIA_FILE_EOF) break;
    }
    CHECK(packets == AAC_PACKETS && wrapped_packets == pass && max_error <= 2);
#ifdef TB_AAC_PROBE_WAVE
    if (!pass) {
      while (tb_wave_pending(&wave)) {
        CHECK(GetTickCount() - wave_start < 8000u);
        WAVE_CHECK(tb_wave_position(&wave, &wave_frames));
        Sleep(5);
      }
      WAVE_CHECK(tb_wave_position(&wave, &wave_frames));
      CHECK(wave.submitted == AAC_PACKETS * TB_WAVE_FRAMES &&
            wave_frames >= wave.submitted - info.sample_rate / 20u);
      fprintf(log, "fMP4 AAC => PCM slots => waveOut: %lu/%lu frames, position_type=%lu, "
                   "elapsed_ms=%lu, observed_empty=%u, PCM_capacity=%u, no adapter PCM copy\n",
              (unsigned long)wave_frames, (unsigned long)wave.submitted,
              (unsigned long)wave.clock.type, (unsigned long)(GetTickCount() - wave_start),
              underruns, (unsigned)sizeof(wave.pcm));
      WAVE_CHECK(tb_wave_close(&wave));
    }
#endif
    CHECK(faad_decoder_close(&codec) == FAAD_OK && !codec && reset_arena(0));
  }
  /* Simulate every possible instance allocation failing, including partial open. */
  for (i = 1; i <= opens; ++i) {
    CHECK(reset_arena(i));
    CHECK(faad_decoder_open(&codec_cfg, asc, track->config_size, &codec) ==
          FAAD_ERR_NO_MEMORY && !codec && attempts == i && !live_blocks && !invalid_free);
  }
  CHECK(reset_arena(0));
  fprintf(log, "AAC RAW: %u packets and %u stereo frames matched; max error %u; "
          "arena peak %lu/%lu bytes; %u allocations at open, zero during decode; "
          "%u allocation failure paths reclaimed; contiguous/wrapped input passed\n",
          packets, packets * 1024u, max_error,
          (unsigned long)peak_used, (unsigned long)sizeof(arena), opens, opens);
  ok = 1;
cleanup:
#ifdef TB_AAC_PROBE_WAVE
  if (wave.device) {
    MMRESULT close_result = tb_wave_close(&wave);
    if (close_result != MMSYSERR_NOERROR) {
      fprintf(log, "AAC wave cleanup failed: %u\n", (unsigned)close_result);
      ok = 0;
    }
  }
#endif
  if (codec) (void)faad_decoder_close(&codec);
  return ok;
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR cmd, int show) {
  static const char debug_header[] __attribute__((used)) = "TBDEBUG 1";
  char path[MAX_PATH];
  FILE *stream, *log = stdout;
  int ok = 0;
  (void)instance; (void)previous; (void)cmd; (void)show;
  if (GetPrivateProfileStringA("Debug", "auto_develop", "", path, sizeof(path),
                               ".\\timebridge.ini") && lstrcmpiA(path, "true") == 0) {
    char line[32];
    int valid;
    stream = fopen("test.tbs", "r");
    if (!stream) return 1;
    valid = fgets(line, sizeof(line), stream) && strlen(line) == sizeof(debug_header) &&
            line[sizeof(debug_header) - 1] == '\n';
    if (valid) {
      line[sizeof(debug_header) - 1] = '\0';
      valid = lstrcmpA(line, debug_header) == 0 && fgets(line, sizeof(line), stream) &&
              strcmp(line, "EXIT\n") == 0 && fgetc(stream) == EOF && !ferror(stream);
    }
    fclose(stream);
    if (!valid || !(log = fopen("OUT/DEBUG.LOG", "w"))) return 1;
  }
  if (GetTempFileNameA(".", "tba", 0, path)) {
    stream = fopen(path, "w+b");
    if (stream) {
      if (fwrite(tb_media_colorbars, 1, tb_media_colorbars_size, stream) ==
          tb_media_colorbars_size) ok = test_decode(stream, log);
      fclose(stream);
    }
    DeleteFileA(path);
  }
  if (!ok) fputs("AAC probe failed\n", log);
  if (log != stdout) {
    if (fclose(log)) ok = 0;
    log = fopen("OUT/RESULT.TXT", "w");
    if (!log) return 1;
    if (fputs(ok ? "status=ok\n" : "status=failed\n", log) == EOF) ok = 0;
    if (fclose(log)) ok = 0;
  }
  return ok ? 0 : 1;
}
