#ifndef TB_GIF_IMAGE_H
#define TB_GIF_IMAGE_H
#include "image.h"

#define TB_GIF_DIM 8192u
#define TB_GIF_AREA (4u*1024u*1024u)
#define TB_GIF_INTERLACE (64u*1024u)
#define TB_GIF_CODES 4096u
/* Single worker, overlaid with the PNG/JPEG/SVG workspaces. */
typedef struct {
    uint32_t palette[256];
    uint16_t prefix[TB_GIF_CODES];
    unsigned char suffix[TB_GIF_CODES], reverse[TB_GIF_CODES];
    unsigned char line[TB_GIF_DIM], interlace[TB_GIF_INTERLACE];
} TbGifWorkspace;

typedef struct {
    unsigned w,h,x,y,fw,fh,interlaced,colors;
    uint32_t backdrop;
    const unsigned char *data,*end;
    unsigned minimum;
} TbGifFrame;
int tb_gif_open(TbGifWorkspace *work,TbGifFrame *frame,const unsigned char *src,size_t len,
                uint32_t matte,int (*cancel)(void *),void *ctx);
/* Success requires a complete first image. The caller must not publish rows
 * until this returns success. Later images never influence the first frame. */
int tb_gif_rows(TbGifWorkspace *work,const TbGifFrame *frame,
                void (*row)(void *,const unsigned char *),void *row_ctx,
                int (*cancel)(void *),void *ctx);
#endif
