#ifndef TB_LINE_INDEX_H
#define TB_LINE_INDEX_H

#include <stddef.h>
#include <stdint.h>

#include "layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/* All errors are sticky: once set, later writes and checkpoint changes are
 * ignored until the index is initialized again. */
enum TbLineIndexError {
    TB_LINE_INDEX_OK = 0,
    TB_LINE_INDEX_EINVAL = -1,     /* NULL or otherwise malformed argument. */
    TB_LINE_INDEX_ECAPACITY = -2,  /* BEGIN would exceed caller storage. */
    TB_LINE_INDEX_ESEQUENCE = -3,  /* Bad fragment order or noncontiguous line. */
    TB_LINE_INDEX_ESOURCE = -4     /* Invalid or inconsistent source range. */
};

typedef struct TbLineRecord {
    uint32_t line_index;
    uint32_t source_begin;
    uint32_t source_end;
    uint32_t checkpoint_index;
    TbFixed baseline_y;
    TbFixed width;
} TbLineRecord;

typedef struct TbLineIndex {
    /* Caller-owned storage; it must outlive this index. */
    TbLineRecord *records;
    size_t capacity;
    size_t count;
    uint32_t current_checkpoint;
    int error;

    /* Internal fragment state. A BEGIN makes its record visible immediately;
     * width and source_end are provisional until that line's END. */
    int active;
    size_t active_index;
} TbLineIndex;

/* records may be NULL only when capacity is zero. No storage is allocated. */
int tb_line_index_init(TbLineIndex *index,
                       TbLineRecord *records,
                       size_t capacity);

/* Change the checkpoint captured by subsequent BEGIN events. In particular,
 * this never changes the checkpoint of a line whose BEGIN was already seen. */
int tb_line_index_set_checkpoint(TbLineIndex *index,
                                 uint32_t checkpoint_index);

/* TbLineWrite-compatible sink. BEGIN allocates one flat record, DATA adds no
 * record, and END completes its width/source_end. BEGIN|END is one-line atomic.
 * Any malformed event or invalid sequence sets index->error and later events
 * are ignored. No error path writes beyond records[capacity]. */
void tb_line_index_write(void *user, const TbLineEvent *event);

/* Zero-based lookup. Returns NULL for NULL, out-of-range, or absent lines. */
const TbLineRecord *tb_line_index_get(const TbLineIndex *index,
                                      uint32_t line_number);

/* Binary-search the nondecreasing baselines for the first baseline_y > y.
 * Returns NULL when no such record exists. Equal baselines are skipped. */
const TbLineRecord *tb_line_index_first_baseline_after(
    const TbLineIndex *index, TbFixed y);

#ifdef __cplusplus
}
#endif

#endif
