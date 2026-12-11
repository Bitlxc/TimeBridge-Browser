    .section .rdata,"dr"
    .globl _tb_media_video_only
_tb_media_video_only:
    .incbin "tests/fixtures/media-video-only.mp4"
    .globl _tb_media_video_only_size
_tb_media_video_only_size:
    .long . - _tb_media_video_only
