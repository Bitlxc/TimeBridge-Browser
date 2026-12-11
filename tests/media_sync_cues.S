    .section .rdata,"dr"
    .globl _tb_media_sync_cues
_tb_media_sync_cues:
    .incbin "tests/fixtures/media-sync-cues.mp4"
    .globl _tb_media_sync_cues_size
_tb_media_sync_cues_size:
    .long . - _tb_media_sync_cues
