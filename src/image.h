#ifndef TB_IMAGE_H
#define TB_IMAGE_H
#include <stdint.h>
#include <stddef.h>
#define TB_THUMB_W 608u
#define TB_THUMB_H 240u
#define TB_IMAGE_CAP (2u*1024u*1024u)
#define TB_SVG_CAP (64u*1024u)
#define TB_GIF_CAP (256u*1024u)
enum { TB_IMG_JPEG=1, TB_IMG_PNG=2, TB_IMG_SVG=3, TB_IMG_GIF=4 };
typedef struct { unsigned w,h; uint32_t pixels[TB_THUMB_W*TB_THUMB_H]; } TbThumb;
/* Read-only publication view, independent of the full decoder workspace. */
typedef struct { unsigned w,h; const uint32_t *pixels; } TbImageView;
/* Zero width or height means auto. Positioned fitting modes require both axes. */
enum { TB_IMAGE_FIT_FILL, TB_IMAGE_FIT_COVER, TB_IMAGE_FIT_CONTAIN, TB_IMAGE_FIT_NONE, TB_IMAGE_FIT_SCALE_DOWN };
/* Each axis stores 0–100% as tenths of a percent plus one. A zero axis
 * means 50%. Values outside that range use a tagged, signed percentage.
 * The length tag selects signed integer pixels from the start/end edge.
 * The low half is horizontal. */
#define TB_IMAGE_POSITION_SCALE 1000u
#define TB_IMAGE_POSITION_LENGTH 0x8000u
#define TB_IMAGE_POSITION_EXTENDED 0x4000u
#define TB_IMAGE_POSITION_END 0x4000u /* Only when LENGTH is also set. */
#define TB_IMAGE_POSITION_BIAS 0x2000u
#define TB_IMAGE_POSITION_VALUE 0x3fffu
#define TB_IMAGE_POSITION_CENTER (((TB_IMAGE_POSITION_SCALE/2+1)<<16)|(TB_IMAGE_POSITION_SCALE/2+1))
/* Optional signed 1/16px offsets (X low, Y high) add to the affine
 * percentage before pixel rounding. Existing packed positions use zero. */
#define TB_IMAGE_POSITION_SUBPIXEL 16u
typedef struct {unsigned width,height,limit,mode; uint32_t position,position_offset;} TbImageFit;
/* A filled object has no free space. Normalize its position to pixel
 * translations so equivalent declarations can share one decoded surface. */
uint32_t tb_image_fill_position(uint32_t position,uint32_t offset);
int tb_image_decode_fit(int kind,const unsigned char *src,size_t len,uint32_t bg,TbThumb *out,
                        TbImageFit fit,int (*cancel)(void *),void *ctx);
/* Single download worker; output is published only after a successful decode. */
int tb_image_decode(int kind,const unsigned char *src,size_t len,uint32_t bg,
                    TbThumb *out,int (*cancel)(void *),void *ctx);
int tb_image_decode_width(int kind,const unsigned char *src,size_t len,uint32_t bg,TbThumb *out,unsigned width,int (*cancel)(void *),void *ctx);
/* Two opaque or premultiplied AARRGGBB rows, ceil(width/2) output pixels.
 * Repeat the final row at an odd bottom edge; output must not overlap input. */
void tb_image_half_row(const uint32_t *a,const uint32_t *b,unsigned width,uint32_t *out);
#endif
