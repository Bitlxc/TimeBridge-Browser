#include "isobmff.h"

#include <stddef.h>

static uint32_t read_u32be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) |
           ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint64_t read_u64be(const uint8_t *p)
{
    return ((uint64_t)read_u32be(p) << 32) | read_u32be(p + 4);
}

int tb_bmff_cursor_init(TbBmffCursor *cursor, const uint8_t *data,
                       uint32_t length)
{
    if (cursor == NULL || (data == NULL && length != 0))
        return 0;

    cursor->data = data;
    cursor->length = length;
    cursor->offset = 0;
    cursor->boxes_seen = 0;
    return 1;
}

int tb_bmff_header(const uint8_t *data, uint32_t available,
                   uint32_t extent, TbBmffBox *box)
{
    uint32_t size32, type, header_size = 8;
    uint64_t box_size;
    if (data == NULL || box == NULL)
        return TB_BMFF_ERROR;
    if (available < 8)
        return TB_BMFF_MORE;
    size32 = read_u32be(data);
    type = read_u32be(data + 4);
    if (size32 == 1)
        header_size += 8;
    if (type == TB_BMFF_TYPE('u', 'u', 'i', 'd'))
        header_size += 16;
    if (available < header_size) {
        box->header_size = header_size;
        return TB_BMFF_MORE;
    }
    box_size = size32 == 1 ? read_u64be(data + 8) : size32;
    if (size32 == 0)
        box_size = extent;
    if (box_size < header_size || box_size > UINT32_MAX ||
        (extent && box_size > extent))
        return TB_BMFF_ERROR;
    box->type = type;
    box->offset = 0;
    box->header_size = header_size;
    box->payload_offset = header_size;
    box->payload_size = (uint32_t)box_size - header_size;
    box->end_offset = (uint32_t)box_size;
    return TB_BMFF_BOX;
}

int tb_bmff_next(TbBmffCursor *cursor, TbBmffBox *box)
{
    uint32_t remaining;
    if (cursor == NULL || box == NULL ||
        (cursor->data == NULL && cursor->length != 0) ||
        cursor->offset > cursor->length)
        return TB_BMFF_ERROR;
    remaining = cursor->length - cursor->offset;
    if (remaining == 0)
        return TB_BMFF_END;
    if (cursor->boxes_seen >= TB_BMFF_BOX_LIMIT ||
        tb_bmff_header(cursor->data + cursor->offset, remaining, remaining,
                       box) != TB_BMFF_BOX)
        return TB_BMFF_ERROR;
    box->offset = cursor->offset;
    box->payload_offset += cursor->offset;
    box->end_offset += cursor->offset;
    cursor->offset = box->end_offset;
    ++cursor->boxes_seen;
    return TB_BMFF_BOX;
}
