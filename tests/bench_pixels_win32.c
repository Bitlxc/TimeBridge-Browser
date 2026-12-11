/* Run the standalone benchmark on the target PC. Timings use the same buffers
 * and coverage data for both implementations, with no drawing or file I/O
 * inside a timed batch. */
#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0400
#define _WIN32_WINNT 0x0400
#include <windows.h>

#include <stdio.h>
#include <string.h>

#include "../src/glyph_swar.h"
#include "../win32/folio.h"
#include "../src/render_layout.h"

#include "../build/score_bench.inc"

#define WIDTH 1024
#define VIEW_ROWS 648
#define STEP_ROWS 48
#define OFFSET (WIDTH * STEP_ROWS)
#define RETAINED (WIDTH * (VIEW_ROWS - STEP_ROWS))
#define BATCH_MS 300
#define SAMPLES 3

static uint32_t view[WIDTH * VIEW_ROWS];
static uint32_t exposed[OFFSET];

static void crt_move(uint32_t *dst, const uint32_t *src, size_t count)
{
    memmove(dst, src, count * sizeof(*dst));
}

static void swar_blend(uint32_t *dst, const uint8_t *alpha, int width, uint32_t color)
{
    tb_blend_scanline_swar(dst, alpha, width, color);
}

static void selected_blend(uint32_t *dst, const uint8_t *alpha, int width, uint32_t color)
{
    tb_blend_scanline(dst, alpha, width, color);
}

typedef void (*Move)(uint32_t *, const uint32_t *, size_t);
typedef void (*Blend)(uint32_t *, const uint8_t *, int, uint32_t);

static int verify_copy_case(size_t dst, size_t src, size_t count)
{
    uint32_t reference[384];
    uint32_t actual[384];
    size_t i;
    for (i = 0; i < 384; ++i) actual[i] = reference[i] = 17u * i + 1u;
    crt_move(reference + dst, reference + src, count);
    tb_x86_move_words(actual + dst, actual + src, count);
    return memcmp(actual, reference, sizeof(actual)) == 0;
}

static int verify_copy(void)
{
    static const size_t offsets[] = {1, 63, 64, 65, 127, 128, 129};
    size_t src, dst, count, i;
    for (src = 0; src < 20; ++src) {
        for (dst = 0; dst < 20; ++dst) {
            for (count = 0; count <= 24; ++count) {
                if (!verify_copy_case(dst, src, count)) return 0;
            }
        }
    }
    for (i = 0; i < sizeof(offsets) / sizeof(offsets[0]); ++i) {
        for (count = 200; count <= 204; ++count) {
            if (!verify_copy_case(1 + offsets[i], 1, count) ||
                !verify_copy_case(1, 1 + offsets[i], count)) return 0;
        }
    }
    return 1;
}

static void time_scroll(FILE *file, const char *label, Move move, int toward_top)
{
    unsigned sample;
    for (sample = 0; sample < SAMPLES; ++sample) {
        DWORD start = GetTickCount();
        DWORD elapsed;
        unsigned long count = 0;
        do {
            if (toward_top) {
                move(view, view + OFFSET, RETAINED);
                move(view + RETAINED, exposed, OFFSET);
            } else {
                move(view + OFFSET, view, RETAINED);
                move(view, exposed, OFFSET);
            }
            ++count;
            elapsed = GetTickCount() - start;
        } while (elapsed < BATCH_MS);
        fprintf(file, "%s,%u,%lu,%lu\r\n", label, sample + 1,
                (unsigned long)elapsed, count);
    }
}

static void time_glyphs(FILE *file, const char *label, Blend blend)
{
    enum { FIRST = '!', LAST = '~', GLYPH_COUNT = LAST - FIRST + 1, TILE = 32 };
    struct {
        const uint8_t *mask;
        int width, height;
    } glyphs[GLYPH_COUNT];
    unsigned sample;
    int i;
    for (i = 0; i < GLYPH_COUNT; ++i) {
        glyphs[i].mask = get_glyph_bitmap((char)(FIRST + i), &glyphs[i].width, &glyphs[i].height);
    }
    for (i = 0; i < WIDTH * VIEW_ROWS; ++i) view[i] = UINT32_C(0xFFFAFBFC);
    for (sample = 0; sample < SAMPLES; ++sample) {
        DWORD start = GetTickCount();
        DWORD elapsed;
        unsigned long count = 0;
        do {
            for (i = 0; i < GLYPH_COUNT; ++i) {
                int y;
                int width = glyphs[i].width;
                for (y = 0; y < glyphs[i].height; ++y) {
                    blend(view + TILE * (i + y * GLYPH_COUNT),
                          glyphs[i].mask + y * width, width, UINT32_C(0xFF3A4149));
                }
            }
            ++count;
            elapsed = GetTickCount() - start;
        } while (elapsed < BATCH_MS);
        fprintf(file, "%s,%u,%lu,%lu\r\n", label, sample + 1,
                (unsigned long)elapsed, count);
    }
}

/* One repetition scrolls 48px. Both cases visit exactly the same alternating
 * positions on the actual page. Timed work targets the memory DIB only. */
static void time_folio(FILE *file, int incremental)
{
    unsigned sample;
    int origin = 0;
    tb_folio_draw(view, -1, origin);
    for (sample = 0; sample < SAMPLES; ++sample) {
        DWORD start = GetTickCount();
        DWORD elapsed;
        unsigned long count = 0;
        do {
            int next = origin == 0 ? STEP_ROWS : 0;
            tb_folio_draw(view, incremental ? origin : -1, next);
            origin = next;
            ++count;
            elapsed = GetTickCount() - start;
        } while (elapsed < BATCH_MS);
        fprintf(file, "folio_%s,%u,%lu,%lu\r\n", incremental ? "strip" : "full",
                sample + 1, (unsigned long)elapsed, count);
    }
}

/* Replay the sample's two versions at the same footer scroll position.
 * Exclude comparison, networking, GDI invalidation and CSV writes from timing. */
static void update_score(int state, int origin, int patch)
{
    const TbFolioScene *scene = &scoreboard[state];
    tb_folio_select(scene);
    if (patch) tb_folio_patch(view, origin, &scene->sprites[SCORE_SLOT], NULL);
    else tb_folio_draw(view, -1, origin);
}

static int verify_score(int origin)
{
    static uint32_t reference[WIDTH * VIEW_ROWS];
    int state;
    update_score(0, origin, 0);
    for (state = 1; state >= 0; --state) {
        update_score(state, origin, 1);
        tb_folio_draw(reference, -1, origin);
        if (memcmp(reference, view, sizeof(view)) != 0) return 0;
        tb_folio_select(&scoreboard[1-state]);
        tb_folio_draw(reference, -1, origin);
        if (memcmp(reference, view, sizeof(view)) == 0) return 0;
    }
    return 1;
}

static void time_score(FILE *file, int origin, int patch)
{
    int state = 0;
    unsigned sample;
    update_score(state, origin, 0);
    for (sample = 0; sample < SAMPLES; ++sample) {
        DWORD elapsed, start = GetTickCount();
        unsigned long count = 0;
        do {
            state ^= 1;
            update_score(state, origin, patch);
            ++count;
            elapsed = GetTickCount() - start;
        } while (elapsed < BATCH_MS);
        fprintf(file, "h5_score_%s,%u,%lu,%lu\r\n", patch ? "patch" : "full",
                sample + 1, (unsigned long)elapsed, count);
    }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command_line, int show)
{
    FILE *report;
    size_t i;
    (void)instance;
    (void)previous;
    (void)command_line;
    (void)show;
    report = fopen("pixel_bench.csv", "wb");
    if (!report) return 1;
    if (!verify_copy()) {
        fputs("Copy differential check failed.\r\n", report);
        fclose(report);
        return 2;
    }
    tb_mmx_init();
    for (i = 0; i < WIDTH * VIEW_ROWS; ++i) view[i] = UINT32_C(0xFFFAFBFC);
    for (i = 0; i < OFFSET; ++i) exposed[i] = UINT32_C(0xFFFDFCFB);
    fputs("case,sample,elapsed_ms,repetitions\r\n", report);
    time_scroll(report, "scroll_down_crt", crt_move, 1);
    time_scroll(report, "scroll_down_x86", tb_x86_move_words, 1);
    time_scroll(report, "scroll_up_crt", crt_move, 0);
    time_scroll(report, "scroll_up_x86", tb_x86_move_words, 0);
    time_glyphs(report, "glyph_swar", swar_blend);
    if (tb_mmx_available) time_glyphs(report, "glyph_mmx", selected_blend);
    tb_folio_init(0xFFFAFBFCu, 0xFF3A4149u, 0xFF646E7Bu, 0xFF4A5568u);
    time_folio(report, 0);
    time_folio(report, 1);
    {
        int origin = scoreboard[0].height - VIEW_ROWS;
        if (!verify_score(origin)) {
            fputs("Score patch differential check failed.\r\n", report);
            fclose(report);
            return 4;
        }
        time_score(report, origin, 0);
        time_score(report, origin, 1);
    }
    return fclose(report) == 0 ? 0 : 3;
}
