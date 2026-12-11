#include "test_video_present.h"
#include <string.h>

#define W 160u
#define H 120u
#define BYTES (W*H*4u)
#define GUARD UINT32_C(0xbaadbeef)
#define ASSERT(expr) do { if (!(expr)) { \
    fprintf(log, "Video present line %u: %s\n", (unsigned)__LINE__, #expr); return 0; \
} } while (0)

extern const uint8_t tb_media_colorbars_bgra[];
extern const uint32_t tb_media_colorbars_bgra_size;

static void dib_close(TbProbeDib *image)
{
    if (image->old && image->old != (HBITMAP)HGDI_ERROR) SelectObject(image->dc, image->old);
    if (image->bitmap) DeleteObject(image->bitmap);
    if (image->dc) DeleteDC(image->dc);
    memset(image, 0, sizeof(*image));
}

static int dib_open(TbProbeDib *image, LONG w, LONG h)
{
    BITMAPINFO info = {0};
    void *bits = NULL;
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;
    image->dc = CreateCompatibleDC(NULL);
    if (image->dc) image->bitmap = CreateDIBSection(image->dc, &info, DIB_RGB_COLORS, &bits, NULL, 0);
    if (image->bitmap) image->old = (HBITMAP)SelectObject(image->dc, image->bitmap);
    image->pixels = (uint32_t *)bits;
    if (image->old && image->old != (HBITMAP)HGDI_ERROR && bits) return 1;
    dib_close(image);
    return 0;
}

static COLORREF colorref(uint32_t px)
{
    return RGB((px >> 16) & 255u, (px >> 8) & 255u, px & 255u);
}

static int check_gdi(const TbProbeDib *image)
{
    TbProbeDib small = {0};
    const unsigned x = W/2u, y = 5u, y2 = H-6u;
    COLORREF a = colorref(image->pixels[y*W+x]), b = colorref(image->pixels[y2*W+x]);
    int ok;
    if (a == b || !dib_open(&small, 2, 1)) return 0;
    ok = BitBlt(small.dc, 0, 0, 1, 1, image->dc, x, y, SRCCOPY) &&
         BitBlt(small.dc, 1, 0, 1, 1, image->dc, x, y2, SRCCOPY) &&
         GetPixel(small.dc, 0, 0) == a && GetPixel(small.dc, 1, 0) == b;
    dib_close(&small);
    return ok;
}

static unsigned nearest_byte(double x)
{
    return x <= 0.0 ? 0u : x >= 255.0 ? 255u : (unsigned)(x + 0.5);
}

static int test_pixels(FILE *log)
{
    TbVideoPlan plan;
    uint8_t yy[8*5], uu[5*3], vv[7*3];
    TbVideoPlane p[3] = {{yy,8,sizeof(yy)}, {uu,5,sizeof(uu)}, {vv,7,sizeof(vv)}};
    uint32_t out[10*8];
    unsigned i, mode, y, x, order;
    memset(yy, 0x5a, sizeof(yy)); memset(uu, 0xa5, sizeof(uu)); memset(vv, 0x91, sizeof(vv));
    for (y = 0; y < 5; ++y) for (x = 0; x < 7; ++x) yy[y*8+x] = (uint8_t)(y*34 + x*29);
    for (i = 0; i < 12; ++i) {
        uu[(i/4)*5 + i%4] = (uint8_t)(i*31);
        vv[(i/4)*7 + i%4] = (uint8_t)(255-i*19);
    }
    for (mode = 0; mode < 4; ++mode) for (order = 0; order < 2; ++order) {
        unsigned dw = order ? 9u : 3u, dh = order ? 7u : 2u;
        double kr = mode < 2 ? 0.299 : 0.2126, kb = mode < 2 ? 0.114 : 0.0722;
        double kg = 1.0 - kr - kb;
        ASSERT(tb_video_plan(&plan, 7, 5, 1, 1, 5, 3, dw, dh, (TbVideoColor)mode));
        for (i = 0; i < sizeof(out)/sizeof(*out); ++i) out[i] = GUARD;
        ASSERT(tb_video_bgra(&plan, p, out, 40, sizeof(out)));
        for (y = 0; y < 8; ++y) for (x = 0; x < 10; ++x) {
            uint32_t got = out[y*10+x];
            unsigned sx, sy, rgb[3], j;
            double l, u, v, gain = (mode & 1u) ? 1.0 : 255.0/224.0;
            if (x >= dw || y >= dh) { ASSERT(got == GUARD); continue; }
            sx = 1u + (unsigned)((x + 0.5) * 5.0 / dw);
            sy = 1u + (unsigned)((y + 0.5) * 3.0 / dh);
            l = yy[sy*8+sx];
            if (!(mode & 1u)) l = (l-16.0)*255.0/219.0;
            u = (uu[(sy/2)*5+sx/2]-128.0)*gain;
            v = (vv[(sy/2)*7+sx/2]-128.0)*gain;
            rgb[0] = nearest_byte(l+2.0*(1.0-kb)*u);
            rgb[1] = nearest_byte(l-2.0*(kb*(1.0-kb)*u+kr*(1.0-kr)*v)/kg);
            rgb[2] = nearest_byte(l+2.0*(1.0-kr)*v);
            ASSERT((got >> 24) == 255);
            for (j = 0; j < 3; ++j) {
                int diff = (int)((got >> (8*j)) & 255u) - (int)rgb[j];
                ASSERT(diff >= -1 && diff <= 1);
            }
        }
    }
    ASSERT(!tb_video_plan(&plan, 7, 5, 6, 0, 2, 2, 2, 2, TB_VIDEO_601_LIMITED));
    ASSERT(!tb_video_bgra(&plan, p, out, 40, sizeof(out)));
    ASSERT(tb_video_plan(&plan, 7, 5, 0, 0, 7, 5, 7, 5, TB_VIDEO_601_LIMITED));
    ASSERT(!tb_video_bgra(&plan, p, out, 40, 187));
    ASSERT(!tb_video_bgra(&plan, p, out, 26, sizeof(out)));
    p[2].bytes = 17;
    ASSERT(!tb_video_bgra(&plan, p, out, 40, sizeof(out)));
    p[2].bytes = 18;
    ASSERT(tb_video_bgra(&plan, p, out, 40, 188));
    return 1;
}

int tb_video_probe_tests(FILE *log)
{
    TbVideoInterval t;
    ASSERT(test_pixels(log));
    ASSERT(tb_video_interval(1, 2, 3, &t));
    ASSERT(t.start_us == 333334 && t.end_us == 1000000);
    ASSERT(tb_video_action(&t, 333333) == TB_VIDEO_WAIT &&
           tb_video_action(&t, 333334) == TB_VIDEO_SHOW &&
           tb_video_action(&t, 999999) == TB_VIDEO_SHOW &&
           tb_video_action(&t, 1000000) == TB_VIDEO_DROP);
    ASSERT(!tb_video_interval(-1, 2, 3, &t) && !tb_video_interval(2, 0, 3, &t) &&
           !tb_video_interval(2, 1, 0, &t) &&
           !tb_video_interval(INT64_MAX, 1, 1, &t));
    ASSERT(tb_video_interval(INT64_MAX, UINT32_MAX, UINT32_MAX, &t));
    ASSERT(tb_video_interval(0, 1, UINT32_MAX, &t) && t.start_us == 0 && t.end_us == 1);
    fputs("Video C pixels: 601/709 limited/full, odd crop, scaled pitch and bounds passed; PTS boundaries passed\n", log);
    return 1;
}

int tb_video_probe_begin(TbVideoProbe *probe, int paced)
{
    memset(probe, 0, sizeof(*probe));
    probe->paced = paced != 0;
    /* Fixture explicitly identifies the SD (BT.470BG/601), limited matrix. */
    return tb_video_plan(&probe->plan, W, H, 0, 0, W, H, W, H, TB_VIDEO_601_LIMITED) &&
           dib_open(&probe->dib, W, H);
}

int tb_video_probe_frame(TbVideoProbe *probe, const TbVideoInterval *pts,
                         const TbVideoPlane planes[3])
{
    unsigned index = probe->frames, i;
    uint64_t clock_us = pts->start_us;
    TbVideoAction action;
    if (index && pts->start_us <= probe->last_pts) return 0;
    probe->last_pts = pts->start_us;
    ++probe->frames;
    if (probe->paced) {
        if (!probe->started) { probe->origin = GetTickCount(); probe->started = 1; }
        for (;;) {
            clock_us = (uint64_t)(GetTickCount() - probe->origin) * 1000u;
            if (clock_us > 8000000u) return 0;
            if (tb_video_action(pts, clock_us) != TB_VIDEO_WAIT) break;
            Sleep(1);
        }
    } else if (index % 7u == 6u) clock_us = pts->end_us; /* deterministic late frames */
    action = tb_video_action(pts, clock_us);
    if (action == TB_VIDEO_DROP) {
        ++probe->dropped;
        return 1; /* before conversion */
    }
    if (action != TB_VIDEO_SHOW || !tb_video_bgra(&probe->plan, planes, probe->dib.pixels, W*4u, BYTES))
        return 0;
    ++probe->shown;
    i = (unsigned)((clock_us - pts->start_us) / 1000u);
    if (i > probe->late_ms) probe->late_ms = i;
    if (!index) {
        const uint8_t *actual = (const uint8_t *)probe->dib.pixels;
        if (tb_media_colorbars_bgra_size != BYTES) return 0;
        for (i = 0; i < BYTES; ++i) {
            int d = (int)actual[i] - tb_media_colorbars_bgra[i];
            unsigned diff = (unsigned)(d < 0 ? -d : d);
            if (diff > ((i & 3u) == 3u ? 0u : 3u)) return 0;
            if (diff > probe->max_error) probe->max_error = diff;
        }
        if (!check_gdi(&probe->dib)) return 0;
    }
    return 1;
}

int tb_video_probe_end(TbVideoProbe *probe, FILE *log, int decoded)
{
    int ok = decoded && probe->frames == 30 && probe->shown + probe->dropped == 30;
    if (!probe->paced) ok = ok && probe->shown == 26 && probe->dropped == 4;
    else ok = ok && probe->shown >= 27 && probe->started &&
                   GetTickCount() - probe->origin >= 2400u;
    if (probe->dib.bitmap) {
        fprintf(log, "Video DIB (%s): %u decoded, %u converted, %u dropped before conversion, "
                     "reference max error %u, max submitted lateness %u ms, elapsed %lu ms, DIB %u bytes\n",
                probe->paced ? "wall clock" : "injected late", probe->frames, probe->shown,
                probe->dropped, probe->max_error, probe->late_ms,
                (unsigned long)(probe->started ? GetTickCount() - probe->origin : 0), BYTES);
    }
    dib_close(&probe->dib);
    return ok;
}
