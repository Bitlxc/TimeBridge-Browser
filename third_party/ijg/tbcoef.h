/* Private TimeBridge extension. Include after jpeglib.h. */
#ifndef TB_JPEG_COEF_H
#define TB_JPEG_COEF_H

typedef struct {
  int (*transfer)(void *ctx, int writing, long offset, void *data, long bytes);
  void *ctx;
  long limit, reserved;
} TbJpegBacking;

/* The application owns the temporary object and closes it after JPEG destroy,
 * including after longjmp. The default memory manager never opens a file. */
void tb_jpeg_set_backing(j_common_ptr cinfo, TbJpegBacking *backing);
TbJpegBacking *tb_jpeg_get_backing(j_common_ptr cinfo);
#endif
