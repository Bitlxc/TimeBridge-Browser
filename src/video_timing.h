#ifndef TB_VIDEO_TIMING_H
#define TB_VIDEO_TIMING_H
#include <stdint.h>

typedef enum {
    TB_VIDEO_INVALID, TB_VIDEO_WAIT, TB_VIDEO_SHOW, TB_VIDEO_DROP
} TbVideoAction;

typedef struct {
    uint64_t start_us, end_us;
} TbVideoInterval;

/* PTS must be normalized to a nonnegative media timeline before calling.
 * Uses ceil on both edges so no frame becomes eligible a microsecond early. */
int tb_video_interval(int64_t pts, uint32_t duration, uint32_t timescale,
                      TbVideoInterval *out);
TbVideoAction tb_video_action(const TbVideoInterval *, uint64_t clock_us);
#endif
