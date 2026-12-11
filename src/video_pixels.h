#ifndef TB_VIDEO_PIXELS_H
#define TB_VIDEO_PIXELS_H
#include <stdint.h>

#define TB_VIDEO_WIDTH_MAX 1024u
#define TB_VIDEO_HEIGHT_MAX 768u

typedef enum {
    TB_VIDEO_601_LIMITED, TB_VIDEO_601_FULL,
    TB_VIDEO_709_LIMITED, TB_VIDEO_709_FULL
} TbVideoColor;

typedef struct {
    const uint8_t *data;
    uint32_t pitch, bytes;
} TbVideoPlane;

typedef struct {
    uint16_t x[TB_VIDEO_WIDTH_MAX], y[TB_VIDEO_HEIGHT_MAX];
    uint16_t source_width, source_height, width, height;
    TbVideoColor color;
} TbVideoPlan;

/* Coordinates refer to the complete, uncropped I420 luma plane. Chroma is
 * paired by x/2,y/2 even for odd crop origins. Maps nearest source pixel
 * centers; the caller chooses destination size/aspect ratio. */
int tb_video_plan(TbVideoPlan *, unsigned source_width, unsigned source_height,
                  unsigned left, unsigned top, unsigned crop_width,
                  unsigned crop_height, unsigned width, unsigned height,
                  TbVideoColor);
/* Uses an unmodified plan from tb_video_plan. Writes only the BGRA rectangle,
 * top-down. Pitches are positive bytes;
 * dst must be uint32_t-aligned and may not alias the source planes. */
int tb_video_bgra(const TbVideoPlan *, const TbVideoPlane[3],
                  uint32_t *dst, uint32_t pitch, uint32_t bytes);

#endif
