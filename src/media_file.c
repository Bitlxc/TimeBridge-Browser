#include "media_file.h"
#include <limits.h>
#include <string.h>

#define TYPE(a, b, c, d) TB_BMFF_TYPE(a, b, c, d)

static TbMediaFileResult read_exact(TbMediaReader *file, uint32_t offset,
                                    uint8_t *data, uint32_t size) {
  if (offset > file->file_size || size > file->file_size - offset)
    return TB_MEDIA_FILE_INVALID;
  if (!size) return TB_MEDIA_FILE_OK;
  if (!file->stream)
    return file->source.read_at(file->source.ctx, offset, data, size) ?
           TB_MEDIA_FILE_OK : TB_MEDIA_FILE_IO_ERROR;
  /* On the common sequential file path there is no per-box seek/tell. */
  if (offset != file->stream_pos && fseek(file->stream, (long)offset, SEEK_SET))
    return TB_MEDIA_FILE_IO_ERROR;
  if (fread(data, 1, size, file->stream) != size)
    return ferror(file->stream) ? TB_MEDIA_FILE_IO_ERROR : TB_MEDIA_FILE_INVALID;
  file->stream_pos = offset + size;
  return TB_MEDIA_FILE_OK;
}

static TbMediaFileResult read_header(TbMediaReader *file, uint8_t header[32],
                                    TbBmffBox *box) {
  uint32_t remaining = file->file_size - file->offset;
  TbMediaFileResult result;
  int parsed;
  if (!remaining) {
    if (file->source.finish && !file->source.finish(file->source.ctx))
      return TB_MEDIA_FILE_IO_ERROR;
    return TB_MEDIA_FILE_EOF;
  }
  if (remaining < 8)
    return TB_MEDIA_FILE_INVALID;
  result = read_exact(file, file->offset, header, 8);
  if (result != TB_MEDIA_FILE_OK)
    return result;
  parsed = tb_bmff_header(header, 8, remaining, box);
  if (parsed == TB_BMFF_MORE && box->header_size <= remaining) {
    uint32_t size = box->header_size;
    result = read_exact(file, file->offset + 8, header + 8, size - 8);
    if (result != TB_MEDIA_FILE_OK)
      return result;
    parsed = tb_bmff_header(header, size, remaining, box);
  }
  return parsed == TB_BMFF_BOX ? TB_MEDIA_FILE_OK : TB_MEDIA_FILE_INVALID;
}

static TbMediaFileResult copy_box(TbMediaReader *file, const uint8_t *header,
                                  const TbBmffBox *box, uint8_t *data,
                                  uint32_t capacity) {
  TbMediaFileResult result;
  if (box->end_offset > capacity)
    return TB_MEDIA_FILE_LIMIT;
  memcpy(data, header, box->header_size);
  result = read_exact(file, file->offset + box->header_size, data + box->header_size, box->payload_size);
  if (result == TB_MEDIA_FILE_OK)
    file->offset += box->end_offset;
  return result;
}

static TbMediaFileResult skip_box(TbMediaReader *file, const TbBmffBox *box) {
  file->offset += box->end_offset;
  return TB_MEDIA_FILE_OK;
}

static int padding(uint32_t type) {
  return type == TYPE('f','r','e','e') || type == TYPE('s','k','i','p');
}

static TbMediaFileResult load_init(TbMediaReader *file) {
  uint32_t count;
  for (count = 0; count < TB_BMFF_BOX_LIMIT; ++count) {
    uint8_t header[32];
    TbBmffBox box;
    TbMediaFileResult result = read_header(file, header, &box);
    if (result != TB_MEDIA_FILE_OK)
      return result == TB_MEDIA_FILE_EOF ? TB_MEDIA_FILE_INVALID : result;
    if (box.type == TYPE('m','o','o','v')) {
      result = copy_box(file, header, &box, file->buffers.init,
                        file->buffers.init_capacity);
      if (result == TB_MEDIA_FILE_OK)
        file->init_size = box.end_offset;
      return result;
    }
    if (!padding(box.type) && box.type != TYPE('f','t','y','p'))
      return TB_MEDIA_FILE_INVALID;
    result = skip_box(file, &box);
    if (result != TB_MEDIA_FILE_OK)
      return result;
  }
  return TB_MEDIA_FILE_LIMIT;
}

static TbMediaFileResult reader_open(TbMediaReader *file, FILE *stream, const TbMediaSource *source,
                                     const TbMediaFileBuffers *buffers) {
  if (!file)
    return TB_MEDIA_FILE_INVALID;
  memset(file, 0, sizeof(*file));
  file->status = TB_MEDIA_FILE_INVALID;
  if ((!stream && (!source || !source->read_at)) || !buffers || !buffers->init ||
      !buffers->fragment || !buffers->samples || buffers->init_capacity < 8 ||
      buffers->init_capacity > TB_MEDIA_FILE_INIT_MAX ||
      buffers->fragment_capacity < 16 ||
      buffers->fragment_capacity > TB_MEDIA_FILE_FRAGMENT_MAX ||
      !buffers->sample_capacity || buffers->sample_capacity > TB_FMP4_SAMPLE_LIMIT)
    return file->status;
  if (stream) {
    long length;
    if (fseek(stream, 0, SEEK_END) || (length = ftell(stream)) < 0 ||
        fseek(stream, 0, SEEK_SET))
      return file->status = TB_MEDIA_FILE_IO_ERROR;
    if ((unsigned long)length > INT32_MAX)
      return file->status = TB_MEDIA_FILE_LIMIT;
    file->file_size = (uint32_t)length;
    file->stream = stream;
  } else {
    if (source->length > INT32_MAX) return file->status = TB_MEDIA_FILE_LIMIT;
    file->source = *source;
    file->file_size = source->length;
  }
  file->buffers = *buffers;
  file->status = load_init(file);
  if (file->status != TB_MEDIA_FILE_OK)
    return file->status;
  if (!tb_fmp4_parse_init(buffers->init, file->init_size, file->tracks, 2,
                          &file->track_count))
    return file->status = TB_MEDIA_FILE_INVALID;
  return TB_MEDIA_FILE_OK;
}

TbMediaFileResult tb_media_reader_open(TbMediaReader *reader, const TbMediaSource *source,
                                       const TbMediaFileBuffers *buffers) {
  return reader_open(reader, NULL, source, buffers);
}

static TbMediaFileResult file_open(TbMediaFile *file, FILE *stream, const TbMediaSource *source,
                                   const TbMediaFileBuffers *buffers,
                                   const TbMediaSessionConfig *queues) {
  if (!file) return TB_MEDIA_FILE_INVALID;
  memset(file, 0, sizeof(*file));
  file->status = reader_open(&file->reader, stream, source, buffers);
  if (file->status == TB_MEDIA_FILE_OK &&
      !tb_media_session_init_tracks(&file->session, queues, file->reader.tracks,
                                    file->reader.track_count))
    file->status = TB_MEDIA_FILE_INVALID;
  return file->status;
}

TbMediaFileResult tb_media_file_init(TbMediaFile *file, FILE *stream,
                                    const TbMediaFileBuffers *buffers,
                                    const TbMediaSessionConfig *queues) {
  return file_open(file, stream, NULL, buffers, queues);
}

TbMediaFileResult tb_media_source_init(TbMediaFile *file, const TbMediaSource *source,
                                      const TbMediaFileBuffers *buffers,
                                      const TbMediaSessionConfig *queues) {
  return file_open(file, NULL, source, buffers, queues);
}

static TbMediaFileResult load_fragment(TbMediaReader *file, TbMediaFragment *out) {
  uint32_t count, origin = 0, used = 0;
  for (count = 0; count < TB_BMFF_BOX_LIMIT; ++count) {
    uint8_t header[32];
    TbBmffBox box;
    TbMediaFileResult result = read_header(file, header, &box);
    if (result != TB_MEDIA_FILE_OK)
      return result == TB_MEDIA_FILE_EOF && used ? TB_MEDIA_FILE_INVALID : result;
    if (!used && (padding(box.type) || box.type == TYPE('s','t','y','p') ||
                  box.type == TYPE('s','i','d','x') || box.type == TYPE('m','f','r','a'))) {
      result = skip_box(file, &box);
      if (result != TB_MEDIA_FILE_OK)
        return result;
      continue;
    }
    if ((!used && box.type != TYPE('m','o','o','f')) ||
        (used && box.type != TYPE('m','d','a','t') && !padding(box.type)))
      return TB_MEDIA_FILE_INVALID;
    if (!used)
      origin = file->offset;
    result = copy_box(file, header, &box, file->buffers.fragment + used,
                      file->buffers.fragment_capacity - used);
    if (result != TB_MEDIA_FILE_OK)
      return result;
    used += box.end_offset;
    if (box.type == TYPE('m','d','a','t')) {
      uint32_t samples;
      if (!tb_fmp4_parse_fragment_at(file->buffers.fragment, used, origin,
                                     file->tracks, file->track_count, file->buffers.samples,
                                     file->buffers.sample_capacity, &samples))
        return TB_MEDIA_FILE_INVALID;
      out->data = file->buffers.fragment;
      out->samples = file->buffers.samples;
      out->size = used;
      out->count = samples;
      out->last = file->offset == file->file_size;
      return TB_MEDIA_FILE_OK;
    }
  }
  return TB_MEDIA_FILE_LIMIT;
}

TbMediaFileResult tb_media_reader_pull(TbMediaReader *file, TbMediaFragment *out) {
  if (!out) return TB_MEDIA_FILE_INVALID;
  memset(out, 0, sizeof(*out));
  if (!file) return TB_MEDIA_FILE_INVALID;
  if (file->status == TB_MEDIA_FILE_OK)
    file->status = load_fragment(file, out);
  return file->status;
}

TbMediaFileResult tb_media_fragment_commit(TbMediaSession *s, const TbMediaFragment *f, int playing) {
  if (!f) return TB_MEDIA_FILE_INVALID;
  switch (tb_media_session_enqueue_fragment(s, f->data, f->size, f->samples, f->count)) {
  case TB_MEDIA_SESSION_OK: return TB_MEDIA_FILE_OK;
  case TB_MEDIA_SESSION_FULL: return playing ? TB_MEDIA_FILE_WAIT : TB_MEDIA_FILE_START_BLOCKED;
  case TB_MEDIA_SESSION_LIMIT: return TB_MEDIA_FILE_LIMIT;
  case TB_MEDIA_SESSION_DISCONTINUITY: return TB_MEDIA_FILE_DISCONTINUITY;
  default: return TB_MEDIA_FILE_INVALID;
  }
}

TbMediaFileResult tb_media_file_pump(TbMediaFile *file, int playing) {
  TbMediaFileResult result;
  if (!file) return TB_MEDIA_FILE_INVALID;
  if (file->status != TB_MEDIA_FILE_OK) return file->status;
  if (!file->fragment.count) {
    TbMediaSessionInput input;
    /* Signify a clean end even if the last enqueued fragment reached watermarks. */
    if (file->reader.offset == file->reader.file_size) {
      tb_media_session_mark_eof(&file->session);
      return file->status = TB_MEDIA_FILE_EOF;
    }
    input = tb_media_session_input(&file->session, playing);
    if (input == TB_MEDIA_INPUT_START_BLOCKED) return TB_MEDIA_FILE_START_BLOCKED;
    if (input != TB_MEDIA_INPUT_READ) return TB_MEDIA_FILE_WAIT;
    file->status = tb_media_reader_pull(&file->reader, &file->fragment);
    if (file->status == TB_MEDIA_FILE_EOF) tb_media_session_mark_eof(&file->session);
    if (file->status != TB_MEDIA_FILE_OK) return file->status;
  }
  result = tb_media_fragment_commit(&file->session, &file->fragment, playing);
  if (result == TB_MEDIA_FILE_OK) file->fragment.count = 0;
  else if (result < 0) file->status = result;
  return result;
}
