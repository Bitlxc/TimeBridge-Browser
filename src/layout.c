#include "layout.h"

#include <limits.h>
#include <string.h>

static TbFixed tb_add_sat(TbFixed a, TbFixed b)
{
    if (a > INT32_MAX - b) {
        return INT32_MAX;
    }
    return a + b;
}

static int tb_fail(TbLayoutCtx *ctx, int error)
{
    if (ctx->error == TB_LAYOUT_OK) {
        ctx->error = error;
    }
    return ctx->error;
}

static void tb_emit(TbLayoutCtx *ctx,
                    const char *data,
                    size_t length,
                    unsigned flags,
                    TbFixed width,
                    uint32_t source_begin,
                    uint32_t source_end)
{
    TbLineEvent event;

    event.line_index = ctx->line_index;
    event.baseline_y = ctx->baseline_y;
    event.width = width;
    event.source_begin = source_begin;
    event.source_end = source_end;
    event.data = data;
    event.length = length;
    event.flags = flags;
    ctx->active_event = &event;
    ctx->write(ctx->write_user, &event);
    ctx->active_event = NULL;
}

static void tb_advance_line(TbLayoutCtx *ctx)
{
    ctx->line_index++;
    ctx->baseline_y = tb_add_sat(ctx->baseline_y, ctx->line_height);
    ctx->x = 0;
    ctx->line_source_begin = 0;
    ctx->line_source_end = 0;
}

static void tb_close_buffered_line(TbLayoutCtx *ctx)
{
    tb_emit(ctx, ctx->line, ctx->line_length,
            TB_LINE_BEGIN | TB_LINE_END, ctx->x,
            ctx->line_source_begin, ctx->line_source_end);
    ctx->line_length = 0;
    tb_advance_line(ctx);
}

static void tb_close_overflow_line(TbLayoutCtx *ctx)
{
    /* The final fragment carries the exact saturated width and END flag. */
    tb_emit(ctx, NULL, 0, TB_LINE_END, ctx->x,
            ctx->line_source_begin, ctx->line_source_end);
    ctx->state = TB_LAYOUT_NORMAL;
    ctx->word_length = 0;
    ctx->word_width = 0;
    ctx->pending_spaces = 0;
    ctx->pending_space_width = 0;
    tb_advance_line(ctx);
}

/* Test (a + b + c <= limit) without ever overflowing a signed integer. */
static int tb_fits(TbFixed a, TbFixed b, TbFixed c, TbFixed limit)
{
    if (a > limit) {
        return 0;
    }
    if (b > limit - a) {
        return 0;
    }
    return c <= limit - a - b;
}

static int tb_commit_word(TbLayoutCtx *ctx)
{
    size_t spaces = 0;
    TbFixed space_width = 0;

    if (ctx->word_length == 0) {
        return TB_LAYOUT_OK;
    }

    /* Leading spaces and spaces at a wrap point are discarded. */
    if (ctx->line_length != 0) {
        spaces = ctx->pending_spaces;
        space_width = ctx->pending_space_width;

        if (!tb_fits(ctx->x, space_width, ctx->word_width,
                     ctx->max_width)) {
            /* The previous line ends at its last committed word, not mid-word. */
            tb_close_buffered_line(ctx);
            spaces = 0;
            space_width = 0;
        }
    }

    /* Check both additions before touching the fixed line buffer. */
    if (spaces > TB_LAYOUT_LINE_CAP - ctx->line_length) {
        return tb_fail(ctx, TB_LAYOUT_ELINE);
    }
    if (ctx->word_length >
        TB_LAYOUT_LINE_CAP - ctx->line_length - spaces) {
        return tb_fail(ctx, TB_LAYOUT_ELINE);
    }

    if (ctx->line_length == 0) {
        ctx->line_source_begin = ctx->word_source_begin;
    }
    if (spaces != 0) {
        memset(ctx->line + ctx->line_length, ' ', spaces);
        ctx->line_length += spaces;
    }
    memcpy(ctx->line + ctx->line_length, ctx->word, ctx->word_length);
    ctx->line_length += ctx->word_length;
    ctx->line_source_end = ctx->word_source_end;

    ctx->x = tb_add_sat(ctx->x, space_width);
    ctx->x = tb_add_sat(ctx->x, ctx->word_width);

    ctx->word_length = 0;
    ctx->word_width = 0;
    ctx->pending_spaces = 0;
    ctx->pending_space_width = 0;
    return TB_LAYOUT_OK;
}

static void tb_start_overflow_word(TbLayoutCtx *ctx,
                                   const char *current_byte,
                                   TbFixed new_width,
                                    uint32_t current_source)
{
    size_t prefix_length = ctx->word_length;
    uint32_t prefix_begin = ctx->word_source_begin;
    uint32_t prefix_end = prefix_length != 0 ? ctx->word_source_end
                                             : current_source;

    /* A pending overlong word never joins the preceding line. */
    if (ctx->line_length != 0) {
        tb_close_buffered_line(ctx);
    }

    ctx->pending_spaces = 0;
    ctx->pending_space_width = 0;
    ctx->state = TB_LAYOUT_OVERFLOW_WORD;
    ctx->x = new_width;
    ctx->line_source_begin = prefix_begin;
    ctx->line_source_end = current_source + 1U;

    /*
     * BEGIN owns the buffered prefix; the current input byte follows at once.
     * Subsequent bytes are emitted directly from their chunks. Thus a word of
     * any length needs no buffer larger than TB_LAYOUT_WORD_CAP.
     */
    tb_emit(ctx, ctx->word, prefix_length, TB_LINE_BEGIN, 0,
            prefix_begin, prefix_end);
    tb_emit(ctx, current_byte, 1, 0, 0,
            current_source, current_source + 1U);

    ctx->word_length = 0;
    ctx->word_width = 0;
}

int tb_layout_init(TbLayoutCtx *ctx,
                   TbFixed max_width,
                   TbFixed line_height,
                   TbFixed first_baseline,
                   const TbFixed glyph_width[256],
                   TbLineWrite write,
                   void *write_user)
{
    size_t i;

    if (ctx == NULL) {
        return TB_LAYOUT_EINVAL;
    }
    memset(ctx, 0, sizeof(*ctx));

    if (max_width <= 0 || line_height <= 0 ||
        glyph_width == NULL || write == NULL) {
        return tb_fail(ctx, TB_LAYOUT_EINVAL);
    }

    for (i = 0; i < 256; ++i) {
        if (glyph_width[i] < 0) {
            return tb_fail(ctx, TB_LAYOUT_EWIDTH);
        }
    }

    ctx->max_width = max_width;
    ctx->line_height = line_height;
    ctx->baseline_y = first_baseline;
    ctx->glyph_width = glyph_width;
    ctx->write = write;
    ctx->write_user = write_user;
    ctx->state = TB_LAYOUT_NORMAL;
    return TB_LAYOUT_OK;
}

int tb_layout_save_checkpoint(const TbLayoutCtx *ctx,
                              TbLayoutCheckpoint *checkpoint)
{
    if (ctx == NULL || checkpoint == NULL) {
        return TB_LAYOUT_EINVAL;
    }
    if (ctx->error != TB_LAYOUT_OK ||
        ctx->state != TB_LAYOUT_NORMAL || ctx->active_event != NULL) {
        return TB_LAYOUT_EINVAL;
    }

    checkpoint->magic = TB_LAYOUT_CHECKPOINT_MAGIC;
    checkpoint->max_width = ctx->max_width;
    checkpoint->line_height = ctx->line_height;
    checkpoint->baseline_y = ctx->baseline_y;
    checkpoint->x = ctx->x;
    checkpoint->line_index = ctx->line_index;
    checkpoint->source_offset = ctx->source_offset;
    checkpoint->line_source_begin = ctx->line_source_begin;
    checkpoint->line_source_end = ctx->line_source_end;
    checkpoint->word_source_begin = ctx->word_source_begin;
    checkpoint->word_source_end = ctx->word_source_end;
    checkpoint->line_length = ctx->line_length;
    checkpoint->word_length = ctx->word_length;
    checkpoint->pending_spaces = ctx->pending_spaces;
    checkpoint->word_width = ctx->word_width;
    checkpoint->pending_space_width = ctx->pending_space_width;
    checkpoint->state = ctx->state;
    memcpy(checkpoint->line, ctx->line, sizeof(checkpoint->line));
    memcpy(checkpoint->word, ctx->word, sizeof(checkpoint->word));
    return TB_LAYOUT_OK;
}

int tb_layout_restore_checkpoint(TbLayoutCtx *ctx,
                                 const TbLayoutCheckpoint *checkpoint,
                                 const TbFixed glyph_width[256],
                                 TbLineWrite write,
                                 void *write_user)
{
    int result;

    if (ctx == NULL || checkpoint == NULL ||
        checkpoint->magic != TB_LAYOUT_CHECKPOINT_MAGIC ||
        checkpoint->state != TB_LAYOUT_NORMAL ||
        checkpoint->line_length > TB_LAYOUT_LINE_CAP ||
        checkpoint->word_length > TB_LAYOUT_WORD_CAP) {
        return TB_LAYOUT_EINVAL;
    }

    result = tb_layout_init(ctx, checkpoint->max_width,
                            checkpoint->line_height, checkpoint->baseline_y,
                            glyph_width, write, write_user);
    if (result != TB_LAYOUT_OK) {
        return result;
    }
    ctx->x = checkpoint->x;
    ctx->line_index = checkpoint->line_index;
    ctx->source_offset = checkpoint->source_offset;
    ctx->line_source_begin = checkpoint->line_source_begin;
    ctx->line_source_end = checkpoint->line_source_end;
    ctx->word_source_begin = checkpoint->word_source_begin;
    ctx->word_source_end = checkpoint->word_source_end;
    ctx->line_length = checkpoint->line_length;
    ctx->word_length = checkpoint->word_length;
    ctx->pending_spaces = checkpoint->pending_spaces;
    ctx->word_width = checkpoint->word_width;
    ctx->pending_space_width = checkpoint->pending_space_width;
    ctx->state = checkpoint->state;
    memcpy(ctx->line, checkpoint->line, sizeof(ctx->line));
    memcpy(ctx->word, checkpoint->word, sizeof(ctx->word));
    return TB_LAYOUT_OK;
}

int tb_layout_feed(TbLayoutCtx *ctx, const char *chunk, size_t length)
{
    size_t offset = 0;

    if (ctx == NULL) {
        return TB_LAYOUT_EINVAL;
    }
    if (ctx->error != TB_LAYOUT_OK) {
        return ctx->error;
    }
    if (length != 0 && chunk == NULL) {
        return tb_fail(ctx, TB_LAYOUT_EINVAL);
    }
    if (length > (size_t)(UINT32_MAX - ctx->source_offset)) {
        return tb_fail(ctx, TB_LAYOUT_ERANGE);
    }

    while (offset < length) {
        unsigned char c;
        TbFixed advance;
        uint32_t current_source = ctx->source_offset;

        if (ctx->state == TB_LAYOUT_OVERFLOW_WORD) {
            size_t start = offset;
            uint32_t source_start = ctx->source_offset;

            /* Emit a whole non-space run, not one callback per byte. */
            while (offset < length && chunk[offset] != ' ' && chunk[offset] != '\n') {
                c = (unsigned char)chunk[offset];
                ctx->x = tb_add_sat(ctx->x, ctx->glyph_width[c]);
                ++offset;
            }
            if (offset != start) {
                ctx->source_offset += (uint32_t)(offset - start);
                ctx->line_source_end = ctx->source_offset;
                tb_emit(ctx, chunk + start, offset - start, 0, 0,
                        source_start, ctx->source_offset);
            }
            if (offset == length) {
                break;
            }

            /* Either delimiter closes the overlong word's line. */
            tb_close_overflow_line(ctx);
            if (chunk[offset++] == ' ') {
                ctx->pending_spaces = 1;
                ctx->pending_space_width = ctx->glyph_width[(unsigned char)' '];
            }
            ++ctx->source_offset;
            continue;
        }

        c = (unsigned char)chunk[offset];
        ++offset;
        ++ctx->source_offset;

        if (c == (unsigned char)'\n') {
            int result = tb_commit_word(ctx);
            if (result != TB_LAYOUT_OK) {
                return result;
            }
            ctx->pending_spaces = 0;
            ctx->pending_space_width = 0;
            if (ctx->line_length == 0) {
                /* A blank line remains indexable and replayable. */
                ctx->line_source_begin = current_source;
                ctx->line_source_end = current_source + 1U;
            }
            tb_close_buffered_line(ctx);
        } else if (c == (unsigned char)' ') {
            if (ctx->word_length != 0) {
                int result = tb_commit_word(ctx);
                if (result != TB_LAYOUT_OK) {
                    return result;
                }
            }
            if (ctx->pending_spaces == SIZE_MAX) {
                return tb_fail(ctx, TB_LAYOUT_ELINE);
            }
            ++ctx->pending_spaces;
            ctx->pending_space_width =
                tb_add_sat(ctx->pending_space_width,
                           ctx->glyph_width[(unsigned char)' ']);
        } else {
            TbFixed new_width;
            int addition_overflowed;

            if (ctx->word_length == 0) {
                ctx->word_source_begin = current_source;
            }
            advance = ctx->glyph_width[c];
            addition_overflowed = ctx->word_width > INT32_MAX - advance;
            new_width = tb_add_sat(ctx->word_width, advance);

            /* Treat arithmetic overflow as wider than every possible limit. */
            if (addition_overflowed || new_width > ctx->max_width) {
                tb_start_overflow_word(ctx, chunk + offset - 1, new_width,
                                       current_source);
            } else {
                if (ctx->word_length == TB_LAYOUT_WORD_CAP) {
                    /* Possible with tiny/zero advances: fail, never overwrite. */
                    return tb_fail(ctx, TB_LAYOUT_EWORD);
                }
                ctx->word[ctx->word_length] = (char)c;
                ++ctx->word_length;
                ctx->word_width = new_width;
                ctx->word_source_end = current_source + 1U;
            }
        }
    }

    return TB_LAYOUT_OK;
}

int tb_layout_finish(TbLayoutCtx *ctx)
{
    int result;

    if (ctx == NULL) {
        return TB_LAYOUT_EINVAL;
    }
    if (ctx->error != TB_LAYOUT_OK) {
        return ctx->error;
    }

    if (ctx->state == TB_LAYOUT_OVERFLOW_WORD) {
        tb_close_overflow_line(ctx);
        return TB_LAYOUT_OK;
    }

    result = tb_commit_word(ctx);
    if (result != TB_LAYOUT_OK) {
        return result;
    }

    /* Pending spaces here are trailing spaces and produce no blank line. */
    ctx->pending_spaces = 0;
    ctx->pending_space_width = 0;
    if (ctx->line_length != 0) {
        tb_close_buffered_line(ctx);
    } else {
        ctx->x = 0;
    }
    return TB_LAYOUT_OK;
}
