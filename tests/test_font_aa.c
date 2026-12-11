#include "../demo/font8x8.h"

#include <stdio.h>
#include <string.h>

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "CHECK failed at %s:%d: %s\n",                 \
                    __FILE__, __LINE__, #condition);                         \
            return 0;                                                        \
        }                                                                    \
    } while (0)

static int test_gray_alpha_atlas(void)
{
    uint8_t seen[256];
    uint8_t saved_a[DEMO_FONT_WIDTH * DEMO_FONT_HEIGHT];
    size_t middle_count = 0;
    size_t distinct_count = 0;
    int width = 0;
    int height = 0;
    uint8_t *a;
    uint8_t *b;
    int c;
    int i;

    memset(seen, 0, sizeof(seen));
    demo_font_init();
    a = get_glyph_bitmap('A', &width, &height);
    b = get_glyph_bitmap('B', &width, &height);
    CHECK(a != NULL && b != NULL && a != b);
    CHECK(width == DEMO_FONT_WIDTH && height == DEMO_FONT_HEIGHT);
    CHECK(get_glyph_bitmap('A', &width, &height) == a);
    memcpy(saved_a, a, sizeof(saved_a));

    for (c = 32; c <= 126; ++c) {
        uint8_t *glyph = get_glyph_bitmap((char)c, &width, &height);
        CHECK(width == DEMO_FONT_WIDTH && height == DEMO_FONT_HEIGHT);
        for (i = 0; i < DEMO_FONT_WIDTH * DEMO_FONT_HEIGHT; ++i) {
            uint8_t alpha = glyph[i];
            if (!seen[alpha]) {
                seen[alpha] = 1;
                ++distinct_count;
            }
            if (alpha != 0 && alpha != 255) {
                ++middle_count;
            }
        }
    }

    CHECK(seen[0] && seen[255]);
    CHECK(middle_count > 1000);
    CHECK(distinct_count >= 8);
    CHECK(get_glyph_bitmap(1, &width, &height) ==
          get_glyph_bitmap('?', &width, &height));

    demo_font_init();
    CHECK(memcmp(a, saved_a, sizeof(saved_a)) == 0);
    for (i = 0; i < DEMO_FONT_WIDTH * DEMO_FONT_HEIGHT; ++i) {
        uint8_t *space = get_glyph_bitmap(' ', &width, &height);
        CHECK(space[i] == 0);
    }

    printf("font_aa: %u intermediate bytes, %u alpha levels\n",
           (unsigned)middle_count, (unsigned)distinct_count);
    return 1;
}

int main(void)
{
    if (!test_gray_alpha_atlas()) {
        return 1;
    }
    puts("font_aa: stable pointers and deterministic generation passed");
    return 0;
}
