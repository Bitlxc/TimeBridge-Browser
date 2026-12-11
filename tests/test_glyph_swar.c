#include <stdint.h>
#include <stdio.h>

#include "../src/glyph_swar.h"

#define MAX_PIXELS 64
#define GUARD      UINT32_C(0xDEADBEEF)

static uint32_t rng_state = UINT32_C(0x12345678);

static uint32_t next_random(void)
{
    uint32_t x = rng_state;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng_state = x;
    return x;
}

static uint32_t reference_pixel(uint32_t dest, uint32_t alpha, uint32_t color)
{
    uint32_t inverse = 255U - alpha;
    uint32_t result = dest & UINT32_C(0xFF000000);
    uint32_t shift;

    /* Deliberately simple scalar reference used only by the test. */
    for (shift = 0U; shift < 24U; shift += 8U) {
        uint32_t s = (color >> shift) & 255U;
        uint32_t d = (dest >> shift) & 255U;
        uint32_t x = s * alpha + d * inverse;
        uint32_t rounded = (x + 127U) / 255U;
        result |= rounded << shift;
    }
    return result;
}

static int run_case(int width, int height, uint32_t color, int exhaustive_alpha)
{
    uint32_t storage[MAX_PIXELS + 2];
    uint32_t *actual = storage + 1;
#ifdef TB_USE_MMX
    uint32_t mmx_storage[MAX_PIXELS + 2];
    uint32_t *mmx = mmx_storage + 1;
#endif
    uint32_t expected[MAX_PIXELS + 1];
    uint8_t alpha[MAX_PIXELS];
    int count = width * height;
    int i;

    if (count > MAX_PIXELS) {
        return 1;
    }

    for (i = 0; i < count; ++i) {
        uint32_t d = next_random();
        actual[i] = d;
#ifdef TB_USE_MMX
        mmx[i] = d;
#endif
        alpha[i] = exhaustive_alpha ? (uint8_t)i : (uint8_t)next_random();
        expected[i] = reference_pixel(d, alpha[i], color);
    }
    storage[0] = actual[count] = GUARD;
#ifdef TB_USE_MMX
    mmx_storage[0] = mmx[count] = GUARD;
    if (tb_mmx_available) {
        for (i = 0; i < height; ++i) {
            tb_mmx_blend_scanline(mmx + i * width, alpha + i * width, width, color);
        }
        if (mmx_storage[0] != GUARD || mmx[count] != GUARD) return 1;
        for (i = 0; i < count; ++i) {
            if (mmx[i] != expected[i]) {
                printf("MMX mismatch at index=%d width=%d alpha=%u\n", i, width, (unsigned)alpha[i]);
                return 1;
            }
        }
    }
#endif

    blend_glyph_swar(actual, alpha, width, height, color);

    if (storage[0] != GUARD || actual[count] != GUARD) {
        printf("guard overwrite: width=%d height=%d\n", width, height);
        return 1;
    }
    for (i = 0; i < count; ++i) {
        if (actual[i] != expected[i]) {
            printf("mismatch: width=%d height=%d index=%d alpha=%u\n",
                   width, height, i, (unsigned)alpha[i]);
            printf("  got=%08lX expected=%08lX color=%08lX\n",
                   (unsigned long)actual[i],
                   (unsigned long)expected[i],
                   (unsigned long)color);
            return 1;
        }
    }
    return 0;
}

int main(void)
{
    static const uint32_t colors[] = {
        UINT32_C(0x00000000), UINT32_C(0xFFFFFFFF),
        UINT32_C(0x80123456), UINT32_C(0xFF00FF00),
        UINT32_C(0x00AA557F)
    };
    uint32_t guard = GUARD;
    int width;
    int height;
    int iteration;
    int color_index;
    int alpha;

#ifdef TB_USE_MMX
    tb_mmx_init();
    if (!tb_mmx_available) puts("CPU has no MMX, testing SWAR only");
#endif

    /* No-op API cases must not touch the destination. */
    blend_glyph_swar(0, 0, 1, 1, colors[0]);
    blend_glyph_swar(&guard, 0, 1, 1, colors[0]);
    blend_glyph_swar(&guard, (const uint8_t *)&guard, 0, 1, colors[0]);
    blend_glyph_swar(&guard, (const uint8_t *)&guard, 1, 0, colors[0]);
    if (guard != GUARD) {
        printf("invalid-argument case modified destination\n");
        return 1;
    }

    /* Every coverage value through both the pair and odd-tail paths. */
    for (alpha = 0; alpha < 256; ++alpha) {
        uint32_t actual[9];
        uint32_t expected[9];
        uint8_t a[9];
        int i;
        for (i = 0; i < 9; ++i) {
            actual[i] = UINT32_C(0x7F102030) + (uint32_t)i * UINT32_C(0x01010101);
            expected[i] = reference_pixel(actual[i], (uint32_t)alpha, colors[2]);
            a[i] = (uint8_t)alpha;
        }
        tb_blend_scanline(actual, a, 9, colors[2]);
        for (i = 0; i < 9; ++i) {
            if (actual[i] != expected[i]) {
                printf("exhaustive alpha failure at %d, pixel %d: got=%08lX expected=%08lX\n",
                       alpha, i, (unsigned long)actual[i],
                       (unsigned long)expected[i]);
                return 1;
            }
        }
    }

    /* Widths exercise 4-pixel unrolling, pairs, tails, and multiple rows. */
    for (width = 1; width <= 16; ++width) {
        for (height = 1; height <= 3; ++height) {
            for (color_index = 0; color_index < 5; ++color_index) {
                if (run_case(width, height, colors[color_index], 0)) {
                    return 1;
                }
            }
        }
    }

    /* Deterministic randomized differential test. */
    for (iteration = 0; iteration < 20000; ++iteration) {
        width = 1 + (int)(next_random() % 16U);
        height = 1 + (int)(next_random() % 3U);
        if (run_case(width, height, next_random(), 0)) {
            return 1;
        }
    }

    printf("glyph_swar: all tests passed\n");
    return 0;
}
