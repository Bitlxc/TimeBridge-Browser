    .section .rdata,"dr"
    .globl _tb_media_reordered
_tb_media_reordered:
    .incbin "tests/fixtures/media-reordered.mp4"
    .globl _tb_media_reordered_size
_tb_media_reordered_size:
    .long . - _tb_media_reordered
