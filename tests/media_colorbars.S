    .section .rdata,"dr"
    .globl _tb_media_colorbars
_tb_media_colorbars:
    .incbin "tests/fixtures/media-colorbars.mp4"
    .globl _tb_media_colorbars_size
_tb_media_colorbars_size:
    .long . - _tb_media_colorbars
