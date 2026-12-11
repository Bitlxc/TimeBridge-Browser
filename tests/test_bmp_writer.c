#include "../demo/bmp_writer.h"

#include <stdint.h>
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

static uint32_t read_le32(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int test_bottom_up_and_padding(void)
{
    static const uint32_t canvas[4] = {
        UINT32_C(0xFFFF0000), UINT32_C(0xFF00FF00), /* Top: red, green. */
        UINT32_C(0xFF0000FF), UINT32_C(0xFFFFFFFF)  /* Bottom: blue, white. */
    };
    static const uint8_t expected_pixels[16] = {
        255,0,0,  255,255,255,  0,0, /* Bottom row + two padding bytes. */
        0,0,255,  0,255,0,      0,0  /* Top row + two padding bytes. */
    };
    const char *filename = "test_bmp_writer.bmp";
    uint8_t bytes[70];
    FILE *file;

    CHECK(save_bmp_24(canvas, 2, 2, filename) == 0);
    file = fopen(filename, "rb");
    CHECK(file != NULL);
    CHECK(fread(bytes, 1, sizeof(bytes), file) == sizeof(bytes));
    CHECK(fgetc(file) == EOF);
    CHECK(fclose(file) == 0);
    CHECK(remove(filename) == 0);

    CHECK(bytes[0] == 'B' && bytes[1] == 'M');
    CHECK(read_le32(bytes + 2) == 70);
    CHECK(read_le32(bytes + 10) == 54);
    CHECK(read_le32(bytes + 14) == 40);
    CHECK(read_le32(bytes + 18) == 2);
    CHECK(read_le32(bytes + 22) == 2);
    CHECK(bytes[26] == 1 && bytes[27] == 0);
    CHECK(bytes[28] == 24 && bytes[29] == 0);
    CHECK(read_le32(bytes + 30) == 0);
    CHECK(read_le32(bytes + 34) == 16);
    CHECK(memcmp(bytes + 54, expected_pixels, 16) == 0);
    CHECK(save_bmp_24(NULL, 2, 2, filename) != 0);
    CHECK(save_bmp_24(canvas, 0, 2, filename) != 0);
    return 1;
}

int main(void)
{
    if (!test_bottom_up_and_padding()) {
        return 1;
    }
    puts("bmp_writer: bottom-up BGR and row padding passed");
    return 0;
}
