#include "line_index.h"

#include <string.h>

static int tb_line_index_fail(TbLineIndex *index, int error)
{
    if (index->error == TB_LINE_INDEX_OK) {
        index->error = error;
    }
    return index->error;
}

int tb_line_index_init(TbLineIndex *index,
                       TbLineRecord *records,
                       size_t capacity)
{
    if (index == NULL) {
        return TB_LINE_INDEX_EINVAL;
    }
    memset(index, 0, sizeof(*index));
    if (capacity != 0 && records == NULL) {
        return tb_line_index_fail(index, TB_LINE_INDEX_EINVAL);
    }
    index->records = records;
    index->capacity = capacity;
    return TB_LINE_INDEX_OK;
}

int tb_line_index_set_checkpoint(TbLineIndex *index,
                                 uint32_t checkpoint_index)
{
    if (index == NULL) {
        return TB_LINE_INDEX_EINVAL;
    }
    if (index->error != TB_LINE_INDEX_OK) {
        return index->error;
    }
    index->current_checkpoint = checkpoint_index;
    return TB_LINE_INDEX_OK;
}

void tb_line_index_write(void *user, const TbLineEvent *event)
{
    TbLineIndex *index = (TbLineIndex *)user;
    TbLineRecord *record;
    unsigned flags;
    int begins;
    int ends;

    if (index == NULL) {
        return;
    }
    if (index->error != TB_LINE_INDEX_OK) {
        return;
    }
    if (event == NULL ||
        (event->length != 0 && event->data == NULL)) {
        (void)tb_line_index_fail(index, TB_LINE_INDEX_EINVAL);
        return;
    }

    flags = event->flags;
    if ((flags & ~(unsigned)(TB_LINE_BEGIN | TB_LINE_END)) != 0) {
        (void)tb_line_index_fail(index, TB_LINE_INDEX_EINVAL);
        return;
    }
    begins = (flags & TB_LINE_BEGIN) != 0;
    ends = (flags & TB_LINE_END) != 0;
    if (event->source_end < event->source_begin) {
        (void)tb_line_index_fail(index, TB_LINE_INDEX_ESOURCE);
        return;
    }

    if (begins) {
        size_t record_index;

        if (index->active || index->count > (size_t)UINT32_MAX ||
            event->line_index != (uint32_t)index->count) {
            (void)tb_line_index_fail(index, TB_LINE_INDEX_ESEQUENCE);
            return;
        }
        if (index->count == index->capacity) {
            (void)tb_line_index_fail(index, TB_LINE_INDEX_ECAPACITY);
            return;
        }

        record_index = index->count;
        record = &index->records[record_index];
        record->line_index = event->line_index;
        record->source_begin = event->source_begin;
        record->source_end = event->source_end;
        record->checkpoint_index = index->current_checkpoint;
        record->baseline_y = event->baseline_y;
        record->width = 0;
        index->active_index = record_index;
        ++index->count;
    } else {
        if (!index->active) {
            (void)tb_line_index_fail(index, TB_LINE_INDEX_ESEQUENCE);
            return;
        }
        record = &index->records[index->active_index];
        if (event->line_index != record->line_index ||
            event->baseline_y != record->baseline_y) {
            (void)tb_line_index_fail(index, TB_LINE_INDEX_ESEQUENCE);
            return;
        }
        if (ends && event->source_begin != record->source_begin) {
            (void)tb_line_index_fail(index, TB_LINE_INDEX_ESOURCE);
            return;
        }
    }

    if (ends) {
        if (event->source_end < record->source_begin) {
            (void)tb_line_index_fail(index, TB_LINE_INDEX_ESOURCE);
            return;
        }
        record->width = event->width;
        record->source_end = event->source_end;
        index->active = 0;
    } else {
        /* A plain BEGIN starts the one active fragment sequence; DATA leaves
         * it active and does not alter any line-index record. */
        index->active = 1;
    }
}

const TbLineRecord *tb_line_index_get(const TbLineIndex *index,
                                      uint32_t line_number)
{
    if (index == NULL || (size_t)line_number >= index->count) {
        return NULL;
    }
    return &index->records[(size_t)line_number];
}

const TbLineRecord *tb_line_index_first_baseline_after(
    const TbLineIndex *index, TbFixed y)
{
    size_t lower = 0;
    size_t upper;

    if (index == NULL) {
        return NULL;
    }
    upper = index->count;
    while (lower < upper) {
        size_t middle = lower + (upper - lower) / 2;
        if (index->records[middle].baseline_y <= y) {
            lower = middle + 1;
        } else {
            upper = middle;
        }
    }
    if (lower == index->count) {
        return NULL;
    }
    return &index->records[lower];
}
