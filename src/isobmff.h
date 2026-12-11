#ifndef TB_ISOBMFF_H
#define TB_ISOBMFF_H

#include <stdint.h>

#define TB_BMFF_BOX_LIMIT 4096u
#define TB_BMFF_TYPE(a, b, c, d) \
    (((uint32_t)(uint8_t)(a) << 24) | ((uint32_t)(uint8_t)(b) << 16) | \
     ((uint32_t)(uint8_t)(c) << 8) | (uint32_t)(uint8_t)(d))

typedef struct TbBmffCursor {
    const uint8_t *data;
    uint32_t length;
    uint32_t offset;
    uint32_t boxes_seen;
} TbBmffCursor;

typedef struct TbBmffBox {
    uint32_t type;
    uint32_t offset;
    uint32_t header_size;
    uint32_t payload_offset;
    uint32_t payload_size;
    uint32_t end_offset;
} TbBmffBox;

enum {
    TB_BMFF_MORE = -2,
    TB_BMFF_ERROR = -1,
    TB_BMFF_END = 0,
    TB_BMFF_BOX = 1
};

int tb_bmff_cursor_init(TbBmffCursor *cursor, const uint8_t *data,
                       uint32_t length);
/* Parses a header at offset 0. Extent zero means an unknown container size
 * and requires an explicit box length. MORE means the header is incomplete. */
int tb_bmff_header(const uint8_t *data, uint32_t available,
                   uint32_t extent, TbBmffBox *box);
int tb_bmff_next(TbBmffCursor *cursor, TbBmffBox *box);

#endif
