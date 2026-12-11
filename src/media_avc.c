#include "media_avc.h"
#include "../third_party/libavc/common/ih264_typedefs.h"
#include "../third_party/libavc/decoder/ih264d.h"
#include <string.h>

#define AVC_AU_NALS 64u
#define AVC_RUNNING 1u
#define AVC_FLUSHING 2u
#define AVC_FINISHED 3u
#define AVC_FAILED 4u

static void prefix(uint8_t *p) {
  p[0] = 0; p[1] = 0; p[2] = 0; p[3] = 1;
}

/* Only length fields and the NAL header take the two-span byte path. */
static uint8_t packet_byte(const TbMediaQueueView *v, uint32_t p) {
  return p < v->first_size ? v->first[p] : v->second[p - v->first_size];
}

static void packet_copy(uint8_t *dst, const TbMediaQueueView *v, uint32_t p, uint32_t n) {
  if (p < v->first_size) {
    uint32_t k = v->first_size - p;
    if (k >= n) { memcpy(dst, v->first + p, n); return; }
    memcpy(dst, v->first + p, k);
    dst += k; n -= k; p += k;
  }
  memcpy(dst, v->second + (p - v->first_size), n);
}

static int packet_matches(const TbMediaQueueView *v, uint32_t pos,
                          const uint8_t *expected, uint32_t bytes) {
  if (pos < v->first_size) {
    uint32_t first = v->first_size - pos;
    if (first >= bytes) return !memcmp(v->first + pos, expected, bytes);
    if (memcmp(v->first + pos, expected, first)) return 0;
    pos += first; expected += first; bytes -= first;
  }
  return !memcmp(v->second + (pos - v->first_size), expected, bytes);
}

/* avcc_pack validated this immutable configuration at decoder open. */
static int matches_parameter_set(const TbMediaQueueView *v, uint32_t pos, uint32_t bytes,
                                 const uint8_t *avcc, unsigned type) {
  const uint8_t *set = avcc + 6;
  unsigned count = avcc[5] & 31u;
  if (type == 8) {
    while (count--) set += 2u + ((unsigned)set[0] << 8) + set[1];
    count = *set++;
  }
  while (count--) {
    unsigned size = ((unsigned)set[0] << 8) + set[1];
    set += 2;
    if (size == bytes && packet_matches(v, pos, set, bytes)) return 1;
    set += size;
  }
  return 0;
}

static TbAvcResult pack_access_unit(const TbMediaQueueView *v, unsigned length,
                                   uint8_t *dst, uint32_t capacity, uint32_t *written,
                                   const uint8_t *avcc) {
  uint32_t p = 0, out = 0, count = 0;
  int have_slice = 0;
  if (!written) return TB_AVC_INVALID;
  *written = 0;
  if (!v || !dst || !capacity || capacity > TB_AVC_PACKET_MAX ||
      !v->size || !v->first || !v->first_size || v->first_size > v->size ||
      v->second_size != v->size - v->first_size || (v->second_size && !v->second) ||
      (length != 1 && length != 2 && length != 4)) return TB_AVC_INVALID;
  if (v->size > capacity) return TB_AVC_LIMIT;
  while (p < v->size) {
    uint32_t i, n = 0;
    uint8_t header, type;
    if (++count > AVC_AU_NALS) return TB_AVC_LIMIT;
    if (v->size - p < length) return TB_AVC_INVALID;
    for (i = 0; i < length; ++i) n = (n << 8) | packet_byte(v, p + i);
    p += length;
    if (!n || n > v->size - p) return TB_AVC_INVALID;
    header = packet_byte(v, p); type = header & 31u;
    if (header & 128u) return TB_AVC_INVALID;
    if (type == 1 || type == 5) have_slice = 1;
    else if (type != 6 && type != 9 && type != 12) {
      if (!avcc || have_slice || (type != 7 && type != 8) ||
          !matches_parameter_set(v, p, n, avcc, type)) return TB_AVC_INVALID;
      p += n;
      continue; /* the decoder already has this exact parameter set */
    }
    if (capacity - out < 4u || n > capacity - out - 4u) return TB_AVC_LIMIT;
    prefix(dst + out);
    packet_copy(dst + out + 4u, v, p, n);
    out += 4u + n; p += n;
  }
  if (!have_slice) return TB_AVC_INVALID;
  *written = out;
  return TB_AVC_OK;
}

TbAvcResult tb_avc_pack(const TbMediaQueueView *v, unsigned length,
                        uint8_t *dst, uint32_t capacity, uint32_t *written) {
  return pack_access_unit(v, length, dst, capacity, written, NULL);
}

static TbAvcResult avcc_pack(const uint8_t *data, uint32_t size, unsigned length,
                              uint8_t *dst, uint32_t capacity, uint32_t *written) {
  uint32_t pass, p = 6, out = 0, count;
  if (!data || size < 7 || size > 65536u || data[0] != 1 ||
      (data[4] & 0xfcu) != 0xfcu || (data[5] & 0xe0u) != 0xe0u ||
      (data[4] & 3u) + 1u != length || (length != 1 && length != 2 && length != 4))
    return TB_AVC_INVALID;
  count = data[5] & 31u;
  for (pass = 0; pass < 2; ++pass) {
    if (pass) {
      if (p >= size) return TB_AVC_INVALID;
      count = data[p++];
    }
    if (!count) return TB_AVC_INVALID;
    while (count--) {
      uint32_t n;
      if (size - p < 2) return TB_AVC_INVALID;
      n = ((uint32_t)data[p] << 8) | data[p+1]; p += 2;
      if (!n || n > size - p || (data[p] & 0x9fu) != 7u + pass)
        return TB_AVC_INVALID;
      if (capacity - out < 4u || n > capacity - out - 4u) return TB_AVC_LIMIT;
      prefix(dst + out);
      memcpy(dst + out + 4u, data + p, n);
      out += 4u + n; p += n;
    }
  }
  if (!tb_fmp4_avcc_tail_supported(data, size, p)) return TB_AVC_INVALID;
  *written = out;
  return TB_AVC_OK;
}

static int mode(TbAvcDecoder *d, IVD_VIDEO_DECODE_MODE_T wanted) {
  ih264d_ctl_set_config_ip_t in = {0};
  ih264d_ctl_set_config_op_t out = {0};
  in.s_ivd_ctl_set_config_ip_t.u4_size = sizeof(in);
  in.s_ivd_ctl_set_config_ip_t.e_cmd = IVD_CMD_VIDEO_CTL;
  in.s_ivd_ctl_set_config_ip_t.e_sub_cmd = IVD_CMD_CTL_SETPARAMS;
  in.s_ivd_ctl_set_config_ip_t.e_vid_dec_mode = wanted;
  in.s_ivd_ctl_set_config_ip_t.e_frm_skip_mode = IVD_SKIP_NONE;
  in.s_ivd_ctl_set_config_ip_t.e_frm_out_mode = IVD_DISPLAY_FRAME_OUT;
  out.s_ivd_ctl_set_config_op_t.u4_size = sizeof(out);
  if (ih264d_api_function(d->codec, &in, &out) != IV_SUCCESS || out.s_ivd_ctl_set_config_op_t.u4_error_code) {
    d->codec_error = out.s_ivd_ctl_set_config_op_t.u4_error_code;
    return 0;
  }
  return 1;
}

static IV_API_CALL_STATUS_T decode(TbAvcDecoder *d, uint32_t len, uint32_t serial,
                                   ih264d_video_decode_op_t *out) {
  ih264d_video_decode_ip_t in = {0};
  ivd_video_decode_ip_t *v = &in.s_ivd_video_decode_ip_t;
  unsigned i;
  uint32_t offset = 0;
  v->u4_size = sizeof(in); v->e_cmd = IVD_CMD_VIDEO_DECODE;
  v->pv_stream_buffer = d->mem.packet;
  v->u4_num_Bytes = len; v->u4_ts = serial;
  if (d->state) {
    v->s_out_buffer.u4_num_bufs = 3;
    for (i = 0; i < 3; ++i) {
      v->s_out_buffer.u4_min_out_buf_size[i] = d->plane_bytes[i];
      v->s_out_buffer.pu1_bufs[i] = d->mem.picture + offset;
      offset += d->plane_bytes[i];
    }
  }
  memset(out, 0, sizeof(*out));
  out->s_ivd_video_decode_op_t.u4_size = sizeof(*out);
  {
    IV_API_CALL_STATUS_T status = ih264d_api_function(d->codec, &in, out);
    d->codec_error = out->s_ivd_video_decode_op_t.u4_error_code;
    return status;
  }
}

TbAvcResult tb_avc_open(TbAvcDecoder *d, const TbFmp4Track *track,
                        const uint8_t *avcc, uint32_t size, const TbAvcMemory *mem) {
  ih264d_create_ip_t create = {0};
  ih264d_create_op_t instance = {0};
  ih264d_video_decode_op_t header;
  ivd_ctl_getbufinfo_ip_t info = {0};
  ivd_ctl_getbufinfo_op_t needed = {0};
  uint32_t length, i, err;
  TbAvcResult rc;
  if (!d || d->codec || !track || track->codec != TB_BMFF_TYPE('a','v','c','1') ||
      !track->track_id || !track->timescale || !track->width || !track->height ||
      track->width > TB_VIDEO_WIDTH_MAX || track->height > TB_VIDEO_HEIGHT_MAX ||
      !mem || !mem->packet || !mem->picture || !mem->packet_capacity ||
      mem->packet_capacity > TB_AVC_PACKET_MAX || !mem->picture_capacity ||
      !mem->allocate || !mem->release) return TB_AVC_INVALID;
  rc = avcc_pack(avcc, size, track->nal_length_size, mem->packet, mem->packet_capacity, &length);
  if (rc != TB_AVC_OK) return rc;
  memset(d, 0, sizeof(*d));
  d->mem = *mem; d->packet_peak = length;
  create.s_ivd_create_ip_t.u4_size = sizeof(create);
  create.s_ivd_create_ip_t.e_cmd = IVD_CMD_CREATE;
  create.s_ivd_create_ip_t.e_output_format = IV_YUV_420P;
  create.s_ivd_create_ip_t.pf_aligned_alloc = mem->allocate;
  create.s_ivd_create_ip_t.pf_aligned_free = mem->release;
  create.s_ivd_create_ip_t.pv_mem_ctxt = mem->context;
  instance.s_ivd_create_op_t.u4_size = sizeof(instance);
  if (ih264d_api_function(NULL, &create, &instance) != IV_SUCCESS ||
      !instance.s_ivd_create_op_t.pv_handle) {
    d->codec_error = instance.s_ivd_create_op_t.u4_error_code;
    return TB_AVC_CODEC;
  }
  {
    union { IV_API_CALL_STATUS_T (*api)(iv_obj_t *, void *, void *); void *ptr; } u;
    iv_obj_t *codec = instance.s_ivd_create_op_t.pv_handle;
    u.api = ih264d_api_function;
    codec->u4_size = sizeof(*codec); codec->pv_fxns = u.ptr; d->codec = codec;
  }
  rc = TB_AVC_CODEC;
  if (!mode(d, IVD_DECODE_HEADER) || decode(d, length, 0, &header) != IV_SUCCESS || d->codec_error ||
      header.s_ivd_video_decode_op_t.u4_num_bytes_consumed != length ||
      header.s_ivd_video_decode_op_t.u4_output_present) goto fail;
  if (header.s_ivd_video_decode_op_t.u4_pic_wd != track->width ||
      header.s_ivd_video_decode_op_t.u4_pic_ht != track->height) { rc = TB_AVC_INVALID; goto fail; }
  info.u4_size = sizeof(info); info.e_cmd = IVD_CMD_VIDEO_CTL;
  info.e_sub_cmd = IVD_CMD_CTL_GETBUFINFO; needed.u4_size = sizeof(needed);
  if (ih264d_api_function(d->codec, &info, &needed) != IV_SUCCESS || needed.u4_error_code ||
      needed.u4_min_num_out_bufs != 3) { d->codec_error = needed.u4_error_code; goto fail; }
  for (i = 0; i < 3; ++i) {
    uint32_t n = needed.u4_min_out_buf_size[i];
    if (!n || n > mem->picture_capacity - d->picture_bytes) { rc = TB_AVC_LIMIT; goto fail; }
    d->plane_bytes[i] = n; d->picture_bytes += n;
  }
  if (!mode(d, IVD_DECODE_FRAME)) goto fail;
  d->avcc = avcc;
  d->track_id = track->track_id; d->timescale = track->timescale;
  d->width = track->width; d->height = track->height; d->nal_length = track->nal_length_size;
  d->state = AVC_RUNNING;
  return TB_AVC_OK;
fail:
  err = d->codec_error;
  tb_avc_close(d);
  d->codec_error = err;
  return rc;
}

static TbAvcResult fatal(TbAvcDecoder *d) {
  d->state = AVC_FAILED;
  return TB_AVC_CODEC;
}

static TbAvcResult output(TbAvcDecoder *d, const ivd_video_decode_op_t *out, TbAvcFrame *frame) {
  const iv_yuv_buf_t *y = &out->s_disp_frm_buf;
  const void *planes[3] = {y->pv_y_buf, y->pv_u_buf, y->pv_v_buf};
  const uint32_t strides[3] = {y->u4_y_strd, y->u4_u_strd, y->u4_v_strd};
  const uint32_t widths[3] = {y->u4_y_wd, y->u4_u_wd, y->u4_v_wd};
  const uint32_t heights[3] = {y->u4_y_ht, y->u4_u_ht, y->u4_v_ht};
  uint32_t i, offset = 0;
  TbAvcPending *slot;
  TbAvcFrame pic = {0};
  if (!out->u4_output_present) return TB_AVC_OK;
  slot = &d->pending[out->u4_ts % TB_AVC_PENDING_MAX];
  if (!out->u4_ts || slot->serial != out->u4_ts || !d->delay) return fatal(d);
  for (i = 0; i < 3; ++i) {
    uintptr_t base = (uintptr_t)(d->mem.picture + offset), address = (uintptr_t)planes[i];
    uint32_t w = i ? (d->width + 1u) / 2u : d->width;
    uint32_t h = i ? (d->height + 1u) / 2u : d->height;
    uint32_t n;
    if (widths[i] != w || heights[i] != h || strides[i] < w ||
        address < base || address - base >= d->plane_bytes[i]) return fatal(d);
    n = d->plane_bytes[i] - (uint32_t)(address - base);
    if (n < w || h - 1u > (n - w) / strides[i]) return fatal(d);
    pic.planes[i].data = planes[i]; pic.planes[i].bytes = n; pic.planes[i].pitch = strides[i];
    offset += d->plane_bytes[i];
  }
  pic.width = d->width; pic.height = d->height;
  pic.serial = slot->serial; pic.stamp = slot->stamp;
  slot->serial = 0; --d->delay;
  *frame = pic;
  return TB_AVC_FRAME;
}

TbAvcResult tb_avc_submit(TbAvcDecoder *d, const TbMediaQueueView *v, TbAvcFrame *frame) {
  ih264d_video_decode_op_t result;
  TbAvcPending *slot;
  TbAvcResult rc;
  uint32_t size, serial;
  if (!d || d->state != AVC_RUNNING || !frame || !v || v->track_id != d->track_id ||
      v->timescale != d->timescale || !v->duration) return TB_AVC_INVALID;
  serial = d->serial + 1u;
  if (!serial) return TB_AVC_LIMIT;
  slot = &d->pending[serial % TB_AVC_PENDING_MAX];
  if (slot->serial) return TB_AVC_LIMIT;
  rc = pack_access_unit(v, d->nal_length, d->mem.packet, d->mem.packet_capacity, &size, d->avcc);
  if (rc != TB_AVC_OK) return rc;
  if (size > d->packet_peak) d->packet_peak = size;
  slot->stamp.pts = v->pts; slot->stamp.duration = v->duration; slot->stamp.timescale = v->timescale;
  slot->serial = d->serial = serial; ++d->delay;
  if (decode(d, size, serial, &result) != IV_SUCCESS || d->codec_error ||
      result.s_ivd_video_decode_op_t.u4_num_bytes_consumed != size ||
      !result.s_ivd_video_decode_op_t.u4_frame_decoded_flag) return fatal(d);
  return output(d, &result.s_ivd_video_decode_op_t, frame);
}

TbAvcResult tb_avc_drain(TbAvcDecoder *d, TbAvcFrame *frame) {
  ih264d_video_decode_op_t result;
  if (!d || !frame) return TB_AVC_INVALID;
  if (d->state == AVC_FINISHED) return TB_AVC_END;
  if (d->state == AVC_RUNNING) {
    ih264d_ctl_flush_ip_t in = {0};
    ih264d_ctl_flush_op_t out = {0};
    in.s_ivd_ctl_flush_ip_t.u4_size = sizeof(in); in.s_ivd_ctl_flush_ip_t.e_cmd = IVD_CMD_VIDEO_CTL;
    in.s_ivd_ctl_flush_ip_t.e_sub_cmd = IVD_CMD_CTL_FLUSH;
    out.s_ivd_ctl_flush_op_t.u4_size = sizeof(out);
    if (ih264d_api_function(d->codec, &in, &out) != IV_SUCCESS || out.s_ivd_ctl_flush_op_t.u4_error_code) {
      d->codec_error = out.s_ivd_ctl_flush_op_t.u4_error_code;
      return fatal(d);
    }
    d->state = AVC_FLUSHING;
  }
  if (d->state != AVC_FLUSHING) return TB_AVC_INVALID;
  if (decode(d, 0, 0, &result) != IV_SUCCESS) {
    if (d->codec_error || d->delay || result.s_ivd_video_decode_op_t.u4_output_present) return fatal(d);
    d->state = AVC_FINISHED;
    return TB_AVC_END;
  }
  if (d->codec_error || !result.s_ivd_video_decode_op_t.u4_output_present) return fatal(d);
  return output(d, &result.s_ivd_video_decode_op_t, frame);
}

void tb_avc_close(TbAvcDecoder *d) {
  if (!d) return;
  if (d->codec) {
    ih264d_delete_ip_t in = {0};
    ih264d_delete_op_t out = {0};
    in.s_ivd_delete_ip_t.u4_size = sizeof(in); in.s_ivd_delete_ip_t.e_cmd = IVD_CMD_DELETE;
    out.s_ivd_delete_op_t.u4_size = sizeof(out);
    (void)ih264d_api_function(d->codec, &in, &out);
  }
  memset(d, 0, sizeof(*d));
}
