#include "video_timing.h"

static int ticks_to_us(uint64_t ticks, uint32_t timescale, uint64_t *value)
{
    uint64_t sec = ticks / timescale, rem = ticks % timescale;
    uint64_t frac = (rem * 1000000u + timescale - 1u) / timescale;
    if (sec > (UINT64_MAX - frac) / 1000000u) return 0;
    *value = sec * 1000000u + frac;
    return 1;
}

int tb_video_interval(int64_t pts, uint32_t duration, uint32_t timescale,
                      TbVideoInterval *out)
{
    TbVideoInterval tmp;
    if (!out || pts < 0 || !duration || !timescale ||
        !ticks_to_us((uint64_t)pts, timescale, &tmp.start_us) ||
        !ticks_to_us((uint64_t)pts + duration, timescale, &tmp.end_us) ||
        tmp.start_us >= tmp.end_us) return 0;
    *out = tmp;
    return 1;
}

TbVideoAction tb_video_action(const TbVideoInterval *frame, uint64_t clock_us)
{
    if (!frame || frame->start_us >= frame->end_us) return TB_VIDEO_INVALID;
    if (clock_us < frame->start_us) return TB_VIDEO_WAIT;
    return clock_us < frame->end_us ? TB_VIDEO_SHOW : TB_VIDEO_DROP;
}
