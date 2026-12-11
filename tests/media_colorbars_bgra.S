    .section .rdata,"dr"
    .globl _tb_media_colorbars_bgra
_tb_media_colorbars_bgra:
    .incbin "tests/fixtures/media-colorbars-bt601.bgra"
    .globl _tb_media_colorbars_bgra_size
_tb_media_colorbars_bgra_size:
    .long . - _tb_media_colorbars_bgra
