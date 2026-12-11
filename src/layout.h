#ifndef TB_LAYOUT_H
#define TB_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Unsigned 16.16 is not needed: browser coordinates fit in signed 16.16. */
typedef int32_t TbFixed;

#define TB_FP_ONE ((TbFixed)INT32_C(65536))
/* Valid input range for TB_FP_FROM_INT is 0..32767. */
#define TB_FP_FROM_INT(v) ((TbFixed)((uint32_t)(v) << 16))
/* This conversion is intended for non-negative values. */
#define TB_FP_TO_INT(v) ((int32_t)((uint32_t)(v) >> 16))

#define TB_LAYOUT_WORD_CAP ((size_t)256)
#define TB_LAYOUT_LINE_CAP ((size_t)1024)

#define TB_LINE_BEGIN 0x01u
#define TB_LINE_END   0x02u

enum TbLayoutError {
    TB_LAYOUT_OK = 0,
    TB_LAYOUT_EINVAL = -1,
    TB_LAYOUT_EWIDTH = -2,
    TB_LAYOUT_EWORD = -3,
    TB_LAYOUT_ELINE = -4,
    TB_LAYOUT_ERANGE = -5
};

enum TbLayoutState {
    TB_LAYOUT_NORMAL = 0,
    TB_LAYOUT_OVERFLOW_WORD = 1
};

typedef struct TbLineEvent {
    /* Zero-based line number. All fragments of one line share this number. */
    uint32_t line_index;
    TbFixed baseline_y;

    /* Valid on END; intermediate fragments set it to zero. */
    TbFixed width;

    /* Absolute byte offsets in the original source stream. For a complete
     * buffered line this is the first/last committed word range; discarded
     * leading/wrap/trailing spaces are excluded. Each overflow fragment has
     * its own exact range, while its END repeats the whole line range. */
    uint32_t source_begin;
    uint32_t source_end;

    /* Valid only during the callback; copy it if it must be retained. */
    const char *data;
    size_t length;
    unsigned flags;
} TbLineEvent;

typedef void (*TbLineWrite)(void *user, const TbLineEvent *event);

typedef struct TbLayoutCtx {
    TbFixed max_width;
    TbFixed line_height;
    TbFixed baseline_y;

    /* Width committed to the current line, excluding the pending word/spaces. */
    TbFixed x;

    /* 256 entries indexed by an unsigned input byte; owned by the caller. */
    const TbFixed *glyph_width;
    TbLineWrite write;
    void *write_user;

    /* Set only while write() is active; a renderer may consume this event. */
    const TbLineEvent *active_event;
    TbFixed render_pen_x;

    uint32_t line_index;
    uint32_t source_offset; /* Absolute index of the next source byte. */
    uint32_t line_source_begin;
    uint32_t line_source_end;
    uint32_t word_source_begin;
    uint32_t word_source_end;
    size_t line_length;
    size_t word_length;
    size_t pending_spaces;

    TbFixed word_width;
    TbFixed pending_space_width;

    int state;
    int error; /* Sticky: after an error, feed/finish return the same code. */

    /* Fixed storage: no allocation, realloc, free, DOM, or hidden growth. */
    char line[TB_LAYOUT_LINE_CAP];
    char word[TB_LAYOUT_WORD_CAP];
} TbLayoutCtx;

#define TB_LAYOUT_CHECKPOINT_MAGIC UINT32_C(0x54424331)

/* A flat, fixed-size snapshot of every deterministic piece of layout state.
 * It is valid only between feed calls, in NORMAL state and with no sticky
 * error. OVERFLOW_WORD has already emitted a prefix and therefore cannot be
 * resumed as a self-contained line; the caller waits until that line closes. */
typedef struct TbLayoutCheckpoint {
    uint32_t magic;
    TbFixed max_width;
    TbFixed line_height;
    TbFixed baseline_y;
    TbFixed x;
    uint32_t line_index;
    uint32_t source_offset;
    uint32_t line_source_begin;
    uint32_t line_source_end;
    uint32_t word_source_begin;
    uint32_t word_source_end;
    size_t line_length;
    size_t word_length;
    size_t pending_spaces;
    TbFixed word_width;
    TbFixed pending_space_width;
    int state;
    char line[TB_LAYOUT_LINE_CAP];
    char word[TB_LAYOUT_WORD_CAP];
} TbLayoutCheckpoint;

int tb_layout_save_checkpoint(const TbLayoutCtx *ctx,
                              TbLayoutCheckpoint *checkpoint);
int tb_layout_restore_checkpoint(TbLayoutCtx *ctx,
                                 const TbLayoutCheckpoint *checkpoint,
                                 const TbFixed glyph_width[256],
                                 TbLineWrite write,
                                 void *write_user);

/*
 * glyph_width must contain 256 non-negative 16.16 advances and outlive ctx.
 * max_width and line_height must be positive. The callback must not call
 * layout init/feed/finish again on the same context.
 */
int tb_layout_init(TbLayoutCtx *ctx,
                   TbFixed max_width,
                   TbFixed line_height,
                   TbFixed first_baseline,
                   const TbFixed glyph_width[256],
                   TbLineWrite write,
                   void *write_user);

/* A zero-length chunk is valid and may have chunk == NULL. */
/* LF terminates a line. Consecutive LF bytes preserve empty lines. */
int tb_layout_feed(TbLayoutCtx *ctx, const char *chunk, size_t length);

/* Commit the pending word, emit the final line, and discard trailing spaces. */
int tb_layout_finish(TbLayoutCtx *ctx);

#ifdef __cplusplus
}
#endif

#endif
