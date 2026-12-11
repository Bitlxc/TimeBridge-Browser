#ifndef TB_TEST_VIDEO_PRESENT_H
#define TB_TEST_VIDEO_PRESENT_H
#include "../src/video_pixels.h"
#include "../src/video_timing.h"
#include <windows.h>
#include <stdio.h>

typedef struct {
    HDC dc;
    HBITMAP bitmap, old;
    uint32_t *pixels;
} TbProbeDib;

typedef struct {
    TbProbeDib dib;
    TbVideoPlan plan;
    DWORD origin;
    uint64_t last_pts;
    unsigned frames, shown, dropped, late_ms, started, paced, max_error;
} TbVideoProbe;

int tb_video_probe_tests(FILE *);
int tb_video_probe_begin(TbVideoProbe *, int);
int tb_video_probe_frame(TbVideoProbe *, const TbVideoInterval *, const TbVideoPlane[3]);
int tb_video_probe_end(TbVideoProbe *, FILE *, int);
#endif
