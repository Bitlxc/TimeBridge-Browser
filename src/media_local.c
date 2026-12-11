#include "media_local.h"
#include <string.h>

#define TB_TAIL_LIMIT_US 500000u

static TbLocalResult stop(TbLocalMedia *m, TbLocalResult result) {
  return m->state = result;
}

static int config_ok(uint32_t size, const TbFmp4Track *t) {
  return !t->has_edits && t->config_offset <= size && t->config_size <= size - t->config_offset;
}

static int prepare(TbLocalMedia *m, const TbLocalMemory *mem, const TbLocalOutput *sink) {
  if (!m || m->sink_live || m->avc.codec || m->aac.codec || !mem || !sink ||
      !sink->present) return 0;
  memset(m, 0, sizeof(*m));
  return 1;
}

static TbLocalResult init_codecs(TbLocalMedia *m, const TbLocalMemory *mem, const TbLocalOutput *sink,
                                 const TbFmp4Track tracks[2], uint32_t init_size) {
  const TbFmp4Track *a = NULL, *v = &tracks[0];
  TbLocalResult error;
  if (m->input.session.audio_track_id) {
    m->audio_slot = tracks[0].track_id == m->input.session.audio_track_id ? 0u : 1u;
    a = &tracks[m->audio_slot];
    v = &tracks[1u-m->audio_slot];
  }
  if (!mem->file.init || init_size > mem->file.init_capacity ||
      !config_ok(init_size, v) || (a && !config_ok(init_size, a))) return stop(m, TB_LOCAL_INPUT);
  if (a) {
    if (!sink->open || !sink->close || !sink->pause || !sink->acquire || !sink->commit ||
        !sink->pending || !sink->position) return stop(m, TB_LOCAL_INVALID);
    if (sink->audio_available && !sink->audio_available(sink->ctx))
      return stop(m, TB_LOCAL_NO_SOUND);
  }
  error = TB_LOCAL_CODEC;
  if (tb_avc_open(&m->avc, v, mem->file.init + v->config_offset, v->config_size, &mem->avc) != TB_AVC_OK)
    goto fail;
  m->sink = *sink;
  if (!a) return stop(m, TB_LOCAL_WAIT);
  if (!tb_aac_open(&m->aac, a, mem->file.init + a->config_offset, a->config_size,
                   mem->aac_wrap, mem->aac_wrap_capacity)) goto fail;
  m->sink_live = 1;
  error = TB_LOCAL_DEVICE;
  if (!m->sink.open(m->sink.ctx, m->aac.rate, m->aac.channels)) goto fail;
  return stop(m, TB_LOCAL_WAIT);
fail:
  (void)tb_local_close(m);
  return stop(m, error);
}

TbLocalResult tb_local_open(TbLocalMedia *m, FILE *f, const TbLocalMemory *mem, const TbLocalOutput *sink) {
  if (!prepare(m, mem, sink)) return TB_LOCAL_INVALID;
  if (tb_media_file_init(&m->input, f, &mem->file, &mem->queues) != TB_MEDIA_FILE_OK)
    return stop(m, TB_LOCAL_INPUT);
  return init_codecs(m, mem, sink, m->input.reader.tracks, m->input.reader.init_size);
}

TbLocalResult tb_local_open_async(TbLocalMedia *m, const TbLocalMemory *mem, const TbLocalOutput *sink,
                                  const TbFmp4Track *tracks, uint32_t track_count, uint32_t init_size,
                                  TbLocalPump pump, void *ctx) {
  if (!pump || !prepare(m, mem, sink)) return TB_LOCAL_INVALID;
  if (!tb_media_session_init_tracks(&m->input.session, &mem->queues, tracks, track_count))
    return stop(m, TB_LOCAL_INPUT);
  m->pump = pump; m->pump_context = ctx;
  return init_codecs(m, mem, sink, tracks, init_size);
}

static TbLocalResult fill(TbLocalMedia *m, TbMediaQueue *audio) {
  unsigned count;
  for (count = 0; count < TB_LOCAL_AUDIO_BLOCKS; ++count) {
    TbMediaQueueView v;
    int16_t *pcm;
    unsigned frames;
    int gap = m->zero_left != 0;
    if (!gap) {
      if (!tb_media_queue_peek(audio, &v)) break;
      if (v.pts < 0 || (uint64_t)v.pts != v.dts || !v.duration ||
          v.duration > TB_AAC_FRAMES + m->aac.rate / 4u ||
          (m->have_audio && ((uint64_t)v.pts < m->audio_anchor ||
                   (uint64_t)v.pts - m->audio_anchor != m->stats.pcm_submitted)))
        return TB_LOCAL_BAD_TIME;
    }
    pcm = m->sink.acquire(m->sink.ctx);
    if (!pcm) break;
    if (gap) {
      frames = m->zero_left >= TB_AAC_FRAMES ? TB_AAC_FRAMES : (unsigned)m->zero_left;
      memset(pcm, 0, frames * m->aac.channels * sizeof(*pcm));
      m->zero_left -= frames; m->stats.padded += frames;
    } else {
      if (!tb_aac_decode(&m->aac, &v, pcm)) {
        (void)m->sink.commit(m->sink.ctx, 0);
        return TB_LOCAL_CODEC;
      }
      if (!m->have_audio) { m->audio_anchor = (uint64_t)v.pts; m->have_audio = 1; }
      frames = v.duration < TB_AAC_FRAMES ? v.duration : TB_AAC_FRAMES;
      m->stats.trimmed += TB_AAC_FRAMES - frames;
      m->zero_left = v.duration - frames;
      if (!tb_media_queue_consume(audio)) {
        (void)m->sink.commit(m->sink.ctx, 0);
        return TB_LOCAL_INPUT;
      }
    }
    if (!m->sink.commit(m->sink.ctx, frames)) return TB_LOCAL_DEVICE;
    m->stats.pcm_submitted += frames;
  }
  return TB_LOCAL_MORE;
}

static int update_clock(TbLocalMedia *m, uint64_t played) {
  uint64_t tick, whole, frac;
  if (played > m->stats.pcm_submitted || played < m->stats.pcm_played ||
      played > UINT64_MAX - m->audio_anchor) return 0;
  tick = m->audio_anchor + played;
  whole = tick / m->aac.rate;
  frac = (tick % m->aac.rate) * 1000000u / m->aac.rate;
  if (whole > (UINT64_MAX - frac) / 1000000u) return 0;
  m->clock_us = whole * 1000000u + frac;
  m->stats.pcm_played = played;
  return 1;
}

TbLocalResult tb_local_step(TbLocalMedia *m, uint64_t now) {
  TbMediaQueue *audio, *video;
  TbMediaFileResult pump = TB_MEDIA_FILE_WAIT;
  TbLocalResult rc;
  uint64_t played, elapsed;
  unsigned pending = 0;
  int audio_end = 1, refill_blocked = 0;
  if (!m) return TB_LOCAL_INVALID;
  if (m->state < 0 || m->state == TB_LOCAL_DONE) return m->state;
  if (!m->avc.codec) return TB_LOCAL_INVALID;
  if (now < m->last_now) return stop(m, TB_LOCAL_BAD_TIME);
  elapsed = now - m->last_now;
  m->last_now = now;
  if (m->paused) return TB_LOCAL_WAIT;
  audio = m->sink_live ? &m->input.session.queues[m->audio_slot] : NULL;
  video = &m->input.session.queues[audio ? 1u-m->audio_slot : 0u];
  if (audio && m->started) {
    pending = m->sink.pending(m->sink.ctx);
    if (pending > TB_LOCAL_AUDIO_BLOCKS) return stop(m, TB_LOCAL_DEVICE);
    if (!pending && (audio->item_count || m->zero_left || !m->input.session.eof) && !m->buffering) {
      ++m->stats.underruns;
      if (m->pump && !m->input.session.eof && !m->zero_left &&
          tb_media_queue_duration_us(audio) < TB_LOCAL_REBUFFER_US) {
        m->buffering = 1;
        ++m->stats.rebuffers;
      }
    }
    refill_blocked = m->buffering && !m->input.session.eof && !m->zero_left &&
                     tb_media_queue_duration_us(audio) < TB_LOCAL_REBUFFER_US;
    if (!refill_blocked) m->buffering = 0;
  }
  /* When input is already queued, service the sink before touching disk. */
  if (audio && !refill_blocked && (m->started || tb_media_session_ready(&m->input.session))) {
    rc = fill(m, audio);
    if (rc < 0) return stop(m, rc);
  }
  if (!m->input.session.eof) {
    int consuming = m->started || m->video_primed;
    pump = m->pump ? m->pump(m->pump_context, &m->input.session, consuming) :
                     tb_media_file_pump(&m->input, consuming);
    if (pump < 0 || pump == TB_MEDIA_FILE_START_BLOCKED) return stop(m, TB_LOCAL_INPUT);
    if (pump == TB_MEDIA_FILE_OK) ++m->stats.refills;
  }
  if (audio && !m->started) {
    if (!m->have_audio) {
      if (m->input.session.eof && !tb_media_session_ready(&m->input.session))
        return stop(m, TB_LOCAL_INPUT);
      return pump == TB_MEDIA_FILE_IN_FLIGHT ? TB_LOCAL_WAIT : TB_LOCAL_MORE;
    }
    if (!m->sink.pause(m->sink.ctx, 0)) return stop(m, TB_LOCAL_DEVICE);
    m->started = 1;
  }
  if (audio) {
    if (!m->sink.position(m->sink.ctx, &played, &pending) || pending > TB_LOCAL_AUDIO_BLOCKS)
      return stop(m, TB_LOCAL_DEVICE);
    if (!update_clock(m, played)) return stop(m, TB_LOCAL_BAD_TIME);
    audio_end = m->input.session.eof && !pending && !audio->item_count && !m->zero_left;
    if (audio_end) {
      uint64_t tail;
      if (m->stats.pcm_submitted - played > (m->aac.rate + 999u) / 1000u)
        return stop(m, TB_LOCAL_DEVICE);
      if (!m->tail) { m->tail = 1; m->tail_at = now; m->tail_clock = m->clock_us; }
      tail = now - m->tail_at;
      if (tail > TB_TAIL_LIMIT_US || UINT64_MAX - m->tail_clock < tail)
        return stop(m, TB_LOCAL_BAD_TIME);
      m->clock_us = m->tail_clock + tail;
    } else if (m->tail) return stop(m, TB_LOCAL_BAD_TIME);
  } else if (!m->video_primed) {
    if (!tb_media_session_ready(&m->input.session)) {
      if (m->input.session.eof) return stop(m, TB_LOCAL_INPUT);
      return pump == TB_MEDIA_FILE_IN_FLIGHT ? TB_LOCAL_WAIT : TB_LOCAL_MORE;
    }
    /* Decoding can consume packets before producing the first frame. Do not
     * reapply the startup watermark while waiting for codec output or drain. */
    m->video_primed = 1;
  }
  if (!m->have_frame && !m->video_done) {
    TbMediaQueueView v;
    TbAvcResult vr = TB_AVC_OK;
    if (tb_media_queue_peek(video, &v)) {
      vr = tb_avc_submit(&m->avc, &v, &m->frame);
      if (vr < 0) return stop(m, TB_LOCAL_CODEC);
      if (!tb_media_queue_consume(video)) return stop(m, TB_LOCAL_INPUT);
      ++m->stats.video_submitted;
    } else if (m->input.session.eof) vr = tb_avc_drain(&m->avc, &m->frame);
    if (vr < 0) return stop(m, TB_LOCAL_CODEC);
    if (vr == TB_AVC_END) m->video_done = 1;
    if (vr == TB_AVC_FRAME) {
      if (!tb_video_interval(m->frame.stamp.pts, m->frame.stamp.duration, m->frame.stamp.timescale, &m->interval) ||
          (m->video_end_seen && m->interval.start_us < m->video_end)) return stop(m, TB_LOCAL_BAD_TIME);
      m->have_frame = 1;
    }
  }
  /* A full multiplexed queue can block input before the rebuffer target.
   * Drain the available audio instead of waiting for an impossible watermark. */
  if (refill_blocked && pump == TB_MEDIA_FILE_WAIT) {
    m->buffering = 0;
    if (!audio->item_count && m->have_frame && m->interval.start_us > m->clock_us)
      return stop(m, TB_LOCAL_STARVED);
    rc = fill(m, audio);
    if (rc < 0) return stop(m, rc);
  }
  if (!audio) {
    int dry = !m->input.session.eof && !m->have_frame && !video->item_count;
    if (!m->started && m->have_frame) {
      m->started = 1;
      m->clock_us = m->interval.start_us;
    } else if (m->started && !m->buffering) {
      if (UINT64_MAX - m->clock_us < elapsed) return stop(m, TB_LOCAL_BAD_TIME);
      m->clock_us += elapsed;
    }
    /* The displayed interval remains valid while fetching the next fragment.
     * Freeze at its end, and ignore time spent waiting once decoding resumes. */
    if (dry && m->video_end_seen && m->clock_us >= m->video_end) {
      m->clock_us = m->video_end;
      if (!m->buffering) {
        ++m->stats.underruns;
        ++m->stats.rebuffers;
      }
      m->buffering = 1;
    } else if (!dry) m->buffering = 0;
    if (m->video_done && !m->video_end_seen) return stop(m, TB_LOCAL_INPUT);
  }
  if (m->have_frame) {
    TbVideoAction action = tb_video_action(&m->interval, m->clock_us);
    if (action == TB_VIDEO_WAIT) {
      if (audio && !pending && !audio_end && !audio->item_count && !m->zero_left && pump == TB_MEDIA_FILE_WAIT)
        return stop(m, TB_LOCAL_STARVED);
      return TB_LOCAL_WAIT;
    }
    if (action == TB_VIDEO_SHOW) {
      if (!m->sink.present(m->sink.ctx, &m->frame, &m->interval, m->clock_us)) return stop(m, TB_LOCAL_DEVICE);
      ++m->stats.shown;
    } else if (action == TB_VIDEO_DROP) ++m->stats.dropped;
    else return stop(m, TB_LOCAL_BAD_TIME);
    m->video_end = m->interval.end_us; m->video_end_seen = 1; m->have_frame = 0;
  }
  if (audio_end && m->video_done && m->video_end_seen && m->clock_us >= m->video_end)
    return stop(m, TB_LOCAL_DONE);
  return pump == TB_MEDIA_FILE_IN_FLIGHT && !pending && !m->have_frame && !video->item_count ?
         TB_LOCAL_WAIT : TB_LOCAL_MORE;
}

TbLocalResult tb_local_pause(TbLocalMedia *m, int paused, uint64_t now) {
  if (!m || !m->avc.codec) return TB_LOCAL_INVALID;
  if (m->state < 0 || m->state == TB_LOCAL_DONE) return m->state;
  if (now < m->last_now) return stop(m, TB_LOCAL_BAD_TIME);
  m->last_now = now;
  if (m->paused == !!paused) return TB_LOCAL_WAIT;
  if (m->sink_live && m->started && !m->sink.pause(m->sink.ctx, !!paused)) return stop(m, TB_LOCAL_DEVICE);
  if (paused) m->paused_at = now;
  else if (m->tail) m->tail_at += now - m->paused_at;
  m->paused = !!paused;
  return TB_LOCAL_WAIT;
}

int tb_local_close(TbLocalMedia *m) {
  if (!m) return 0;
  if (m->sink_live && !m->sink.close(m->sink.ctx)) return 0;
  m->sink_live = 0;
  tb_avc_close(&m->avc);
  if (!tb_aac_close(&m->aac)) return 0;
  memset(m, 0, sizeof(*m));
  return 1;
}
