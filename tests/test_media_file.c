#include "../src/media_file.h"
#include <string.h>
#include <windows.h>

#define CHECK(x) do { \
  if (!(x)) { fprintf(stderr, "media file line %u: %s\n", (unsigned)__LINE__, #x); return 1; } \
} while (0)

extern const uint8_t tb_media_colorbars[];
extern const uint32_t tb_media_colorbars_size;

static uint8_t pool[TB_MEDIA_SESSION_POOL_MIN], init[2048], fragment[4096];
static TbMediaQueueItem items[2][128];
static TbFmp4Sample samples[64];

typedef struct TrackCheck {
  uint32_t count, bytes, hash;
  uint64_t next_dts;
} TrackCheck;

static uint32_t hash_bytes(uint32_t hash, const uint8_t *data, uint32_t size) {
  uint32_t i;
  for (i = 0; i < size; ++i)
    hash = (hash ^ data[i]) * 16777619u;
  return hash;
}

static int drain(TbMediaQueue *queue, TrackCheck *track) {
  TbMediaQueueView sample;
  while (tb_media_queue_peek(queue, &sample)) {
    CHECK(sample.dts == track->next_dts);
    CHECK(sample.pts == (int64_t)sample.dts);
    track->next_dts += sample.duration;
    track->bytes += sample.size;
    track->hash = hash_bytes(track->hash, sample.first, sample.first_size);
    track->hash = hash_bytes(track->hash, sample.second, sample.second_size);
    ++track->count;
    CHECK(tb_media_queue_consume(queue));
  }
  return 0;
}

static int check_file(FILE *stream, uint32_t length, int truncated) {
  TbMediaFile file;
  TbMediaSessionConfig config = {0};
  TbMediaFileBuffers buffers = {init, fragment, samples, sizeof(init),
                               sizeof(fragment), 64};
  TrackCheck video = {0, 0, 2166136261u, 0};
  TrackCheck audio = {0, 0, 2166136261u, 0};
  uint32_t i, held, init_hash;
  config.pool = pool;
  config.pool_bytes = sizeof(pool);
  config.track_bytes[0] = 768u * 1024u;
  config.track_bytes[1] = 256u * 1024u;
  for (i = 0; i < 2; ++i) {
    config.items[i] = items[i];
    config.track_max_bytes[i] = config.track_bytes[i];
    config.item_capacity[i] = 128;
    config.track_max_duration_us[i] = TB_MEDIA_SESSION_HIGH_US;
  }
  config.track_max_bytes[1] = 5500;
  CHECK(fwrite(tb_media_colorbars, 1, length, stream) == length);
  CHECK(tb_media_file_init(&file, stream, &buffers, &config) == TB_MEDIA_FILE_OK);
  CHECK(file.reader.offset == 1263 && file.reader.init_size == 1227);
  CHECK(file.reader.tracks[0].width == 160 && file.reader.tracks[0].height == 120 &&
        file.reader.tracks[1].sample_rate == 44100 && file.reader.tracks[1].channels == 2);
  init_hash = hash_bytes(2166136261u, init, file.reader.init_size);
  if (truncated) {
    CHECK(tb_media_file_pump(&file, 0) == TB_MEDIA_FILE_INVALID);
    CHECK(!file.session.queues[0].item_count && !file.session.queues[1].item_count);
    CHECK(tb_media_file_pump(&file, 0) == TB_MEDIA_FILE_INVALID);
    return 0;
  }

  CHECK(tb_media_file_pump(&file, 0) == TB_MEDIA_FILE_OK);
  CHECK(!tb_media_session_ready(&file.session));
  CHECK(tb_media_file_pump(&file, 0) == TB_MEDIA_FILE_OK);
  CHECK(tb_media_session_ready(&file.session));
  CHECK(tb_media_file_pump(&file, 1) == TB_MEDIA_FILE_WAIT && file.fragment.count == 28);
  held = file.reader.offset;
  CHECK(tb_media_file_pump(&file, 1) == TB_MEDIA_FILE_WAIT && file.reader.offset == held);
  CHECK(file.session.queues[0].item_count == 12 && file.session.queues[1].item_count == 44);
  CHECK(!drain(&file.session.queues[0], &video) && !drain(&file.session.queues[1], &audio));
  CHECK(tb_media_file_pump(&file, 1) == TB_MEDIA_FILE_OK && file.reader.offset == held && !file.fragment.count);
  for (i = 0; i < 3; ++i) {
    CHECK(!drain(&file.session.queues[0], &video) && !drain(&file.session.queues[1], &audio));
    CHECK(tb_media_file_pump(&file, 1) == (i < 2 ? TB_MEDIA_FILE_OK : TB_MEDIA_FILE_EOF));
  }
  CHECK(file.session.eof && file.reader.offset == length);
  CHECK(video.count == 30 && video.bytes == 3671 && video.hash == 0xdfed5da0u);
  CHECK(audio.count == 109 && audio.bytes == 10024 && audio.hash == 0xc7b9e1a7u);
  CHECK(init_hash == hash_bytes(2166136261u, init, file.reader.init_size));

  config.track_max_bytes[1] = 1898;
  CHECK(tb_media_file_init(&file, stream, &buffers, &config) == TB_MEDIA_FILE_OK);
  CHECK(tb_media_file_pump(&file, 0) == TB_MEDIA_FILE_LIMIT);
  CHECK(!file.session.queues[0].item_count && !file.session.queues[1].item_count);
  CHECK(tb_media_file_pump(&file, 1) == TB_MEDIA_FILE_LIMIT);

  buffers.fragment_capacity = 512;
  CHECK(tb_media_file_init(&file, stream, &buffers, &config) == TB_MEDIA_FILE_OK);
  CHECK(tb_media_file_pump(&file, 0) == TB_MEDIA_FILE_LIMIT);
  CHECK(file.reader.offset == 1595 && !file.fragment.count);
  return 0;
}

int tb_test_media_file(void) {
  int truncated;
  for (truncated = 0; truncated < 2; ++truncated) {
    char path[MAX_PATH];
    FILE *stream;
    int result;
    CHECK(GetTempFileNameA(".", "tbm", 0, path));
    stream = fopen(path, "w+b");
    if (!stream)
      DeleteFileA(path);
    CHECK(stream);
    result = check_file(stream, truncated ? 4707 : tb_media_colorbars_size, truncated);
    fclose(stream);
    CHECK(DeleteFileA(path));
    CHECK(!result);
  }
  puts("media file: 5 fragments, 30 AVC and 109 AAC samples match reference");
  return 0;
}
