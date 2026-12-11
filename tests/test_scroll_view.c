#include "../src/scroll_view.h"

#include <stdio.h>
#include <string.h>

#define WIDTH 7
#define HEIGHT 6
#define DOCUMENT_HEIGHT 20
#define GUARD_COUNT 16
#define GUARD_VALUE UINT32_C(0xA5C3F09E)

static uint32_t document[WIDTH * DOCUMENT_HEIGHT];
static uint32_t guarded[GUARD_COUNT + WIDTH * HEIGHT + GUARD_COUNT];

static int check_guards(void)
{
    int i;
    for (i = 0; i < GUARD_COUNT; ++i) {
        if (guarded[i] != GUARD_VALUE ||
            guarded[GUARD_COUNT + WIDTH * HEIGHT + i] != GUARD_VALUE) {
            return 0;
        }
    }
    return 1;
}

int main(void)
{
    uint32_t *view = guarded + GUARD_COUNT;
    int old_offset;
    int new_offset;
    int i;
    int cases = 0;

    for (i = 0; i < WIDTH * DOCUMENT_HEIGHT; ++i) {
        document[i] = UINT32_C(0xFF000000) | (uint32_t)i * UINT32_C(0x010305);
    }
    memset(guarded, 0, sizeof(guarded));
    for (i = 0; i < GUARD_COUNT; ++i) {
        guarded[i] = GUARD_VALUE;
        guarded[GUARD_COUNT + WIDTH * HEIGHT + i] = GUARD_VALUE;
    }

    /* Exhaust every source/destination pair: zero, small and full jumps. */
    for (old_offset = 0; old_offset <= DOCUMENT_HEIGHT - HEIGHT; ++old_offset) {
        for (new_offset = 0; new_offset <= DOCUMENT_HEIGHT - HEIGHT; ++new_offset) {
            memcpy(view,
                   document + old_offset * WIDTH,
                   sizeof(uint32_t) * WIDTH * HEIGHT);
            tb_scroll_view(view, WIDTH, HEIGHT, document,
                           old_offset, new_offset);
            if (memcmp(view,
                       document + new_offset * WIDTH,
                       sizeof(uint32_t) * WIDTH * HEIGHT) != 0) {
                fprintf(stderr, "scroll mismatch: old=%d new=%d\n",
                        old_offset, new_offset);
                return 1;
            }
            if (!check_guards()) {
                fputs("scroll guard overwrite\n", stderr);
                return 1;
            }
            ++cases;
        }
    }

    printf("PASS: %d scroll cases; pixels and guards match full-cache reference\n",
           cases);
    return 0;
}
