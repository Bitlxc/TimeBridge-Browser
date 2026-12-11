    .section .rdata,"dr"
    .globl _tb_media_colorbars_pcm
_tb_media_colorbars_pcm:
    .incbin "tests/fixtures/media-colorbars.s16le"
    .globl _tb_media_colorbars_pcm_size
_tb_media_colorbars_pcm_size:
    .long . - _tb_media_colorbars_pcm
