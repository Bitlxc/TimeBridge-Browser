#include "../src/isobmff.h"

#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL line %u: %s\n", (unsigned)__LINE__, #expr); \
        return 1; \
    } \
} while (0)

static void put_u32be(uint8_t *p, uint32_t value)
{
    p[0] = (uint8_t)(value >> 24);
    p[1] = (uint8_t)(value >> 16);
    p[2] = (uint8_t)(value >> 8);
    p[3] = (uint8_t)value;
}

static void put_type(uint8_t *p, uint32_t type)
{
    put_u32be(p, type);
}

int tb_test_isobmff(void)
{
    uint8_t data[96];
    uint8_t many_boxes[(TB_BMFF_BOX_LIMIT + 1u) * 8u];
    TbBmffCursor cursor;
    TbBmffBox box;
    unsigned i;

    memset(data, 0, sizeof(data));
    put_u32be(data, 12);
    put_type(data + 4, TB_BMFF_TYPE('f', 't', 'y', 'p'));
    memcpy(data + 8, "isom", 4);
    put_u32be(data + 12, 24);
    put_type(data + 16, TB_BMFF_TYPE('m', 'o', 'o', 'v'));
    put_u32be(data + 20, 8);
    put_type(data + 24, TB_BMFF_TYPE('m', 'v', 'h', 'd'));
    put_u32be(data + 28, 8);
    put_type(data + 32, TB_BMFF_TYPE('f', 'r', 'e', 'e'));
    CHECK(tb_bmff_cursor_init(&cursor, data, 36));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(box.type == TB_BMFF_TYPE('f', 't', 'y', 'p'));
    CHECK(box.offset == 0 && box.header_size == 8);
    CHECK(box.payload_offset == 8 && box.payload_size == 4 && box.end_offset == 12);
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(box.type == TB_BMFF_TYPE('m', 'o', 'o', 'v'));
    CHECK(box.payload_size == 16 && box.end_offset == 36);
    CHECK(tb_bmff_cursor_init(&cursor, data + 20, 16));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(box.type == TB_BMFF_TYPE('m', 'v', 'h', 'd'));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(box.type == TB_BMFF_TYPE('f', 'r', 'e', 'e'));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_END);

    memset(data, 0, sizeof(data));
    put_u32be(data, 1);
    put_type(data + 4, TB_BMFF_TYPE('m', 'd', 'a', 't'));
    put_u32be(data + 12, 20);
    CHECK(tb_bmff_cursor_init(&cursor, data, 20));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(box.header_size == 16 && box.payload_size == 4 && box.end_offset == 20);

    memset(data, 0, sizeof(data));
    put_u32be(data, 1);
    put_type(data + 4, TB_BMFF_TYPE('m', 'd', 'a', 't'));
    put_u32be(data + 8, 1);
    put_u32be(data + 12, 0);
    CHECK(tb_bmff_cursor_init(&cursor, data, 16));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_ERROR);

    memset(data, 0, sizeof(data));
    put_u32be(data, 0);
    put_type(data + 4, TB_BMFF_TYPE('m', 'd', 'a', 't'));
    CHECK(tb_bmff_cursor_init(&cursor, data, 13));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(box.payload_size == 5 && box.end_offset == 13);

    memset(data, 0, sizeof(data));
    put_u32be(data, 24);
    put_type(data + 4, TB_BMFF_TYPE('u', 'u', 'i', 'd'));
    CHECK(tb_bmff_cursor_init(&cursor, data, 24));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(box.header_size == 24 && box.payload_size == 0);

    CHECK(!tb_bmff_cursor_init(NULL, data, 1));
    CHECK(!tb_bmff_cursor_init(&cursor, NULL, 1));
    CHECK(tb_bmff_cursor_init(&cursor, NULL, 0));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_END);

    CHECK(tb_bmff_cursor_init(&cursor, data, 0));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_END);
    for (i = 1; i < 8; ++i) {
        CHECK(tb_bmff_cursor_init(&cursor, data, i));
        CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_ERROR);
    }

    memset(data, 0, sizeof(data));
    put_u32be(data, 7);
    put_type(data + 4, TB_BMFF_TYPE('f', 't', 'y', 'p'));
    CHECK(tb_bmff_cursor_init(&cursor, data, 8));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_ERROR);

    memset(data, 0, sizeof(data));
    put_u32be(data, 1);
    put_type(data + 4, TB_BMFF_TYPE('m', 'd', 'a', 't'));
    put_u32be(data + 12, 0);
    put_u32be(data + 16, 15);
    CHECK(tb_bmff_cursor_init(&cursor, data, 20));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_ERROR);

    memset(data, 0, sizeof(data));
    put_u32be(data, 16);
    put_type(data + 4, TB_BMFF_TYPE('u', 'u', 'i', 'd'));
    CHECK(tb_bmff_cursor_init(&cursor, data, 16));
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_ERROR);

    memset(many_boxes, 0, sizeof(many_boxes));
    for (i = 0; i < TB_BMFF_BOX_LIMIT + 1u; ++i) {
        put_u32be(many_boxes + i * 8, 8);
        put_type(many_boxes + i * 8 + 4, TB_BMFF_TYPE('f', 'r', 'e', 'e'));
    }
    CHECK(tb_bmff_cursor_init(&cursor, many_boxes, (TB_BMFF_BOX_LIMIT + 1u) * 8u));
    for (i = 0; i < TB_BMFF_BOX_LIMIT; ++i)
        CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_BOX);
    CHECK(tb_bmff_next(&cursor, &box) == TB_BMFF_ERROR);
    puts("ISO BMFF box cursor tests passed");
    return 0;
}

#ifndef TB_ISOBMFF_EMBEDDED_TEST
int main(void)
{
    return tb_test_isobmff();
}
#endif
