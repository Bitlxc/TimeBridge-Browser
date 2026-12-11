    .section .rdata,"dr"
    .globl _tb_media_colorbars_yuv
_tb_media_colorbars_yuv:
    .incbin "tests/fixtures/media-colorbars.yuv420p"
    .globl _tb_media_colorbars_yuv_size
_tb_media_colorbars_yuv_size:
    .long . - _tb_media_colorbars_yuv
