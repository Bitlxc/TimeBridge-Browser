#include "document.h"

#include <limits.h>
#include <string.h>

#include "render_layout.h"

#define TB_DOCUMENT_REPLAY_CHUNK ((size_t)17)

static void tb_document_write(void *user, const TbLineEvent *event)
{
    TbDocument *document = (TbDocument *)user;

    if (!document->replaying) {
        if (event->baseline_y == INT32_MAX) {
            document->error = TB_DOCUMENT_ERANGE;
            return;
        }
        tb_line_index_write(&document->lines, event);
        if ((event->flags & TB_LINE_END) != 0 && event->baseline_y >= 0) {
            document->indexed_height =
                (uint32_t)TB_FP_TO_INT(event->baseline_y);
        }
        return;
    }
    if (document->render_error == 0) {
        uint32_t band_top = document->target_band *
                            (uint32_t)document->cache->band_height;
        uint32_t band_bottom = band_top + (uint32_t)document->cache->band_height;
        int line_top = TB_FP_TO_INT(event->baseline_y) -
                       TB_FP_TO_INT(document->line_height);

        if (TB_FP_TO_INT(event->baseline_y) > (int)band_top &&
            line_top < (int)band_bottom) {
            int result = tb_render_layout_band_at(
                &document->replay, document->target_pixels,
                document->cache->width, document->content_x, (int)band_top,
                document->cache->band_height);
            if (result != TB_RENDER_OK) {
                document->render_error = result;
            }
        }
    }
}

static int tb_document_save_checkpoint(TbDocument *document)
{
    TbLayoutCheckpoint *checkpoint;

    if (document->layout.state != TB_LAYOUT_NORMAL ||
        document->layout.line_index < document->next_checkpoint_line ||
        document->checkpoint_count == document->checkpoint_capacity) {
        return TB_DOCUMENT_OK;
    }
    if (document->checkpoint_count != 0) {
        const TbLayoutCheckpoint *previous =
            &document->checkpoints[document->checkpoint_count - 1U];
        if (previous->line_index == document->layout.line_index) {
            document->next_checkpoint_line =
                document->layout.line_index > UINT32_MAX -
                (uint32_t)document->checkpoint_interval_lines
                    ? UINT32_MAX
                    : document->layout.line_index +
                      (uint32_t)document->checkpoint_interval_lines;
            return TB_DOCUMENT_OK;
        }
    }

    checkpoint = &document->checkpoints[document->checkpoint_count];
    if (tb_layout_save_checkpoint(&document->layout, checkpoint) !=
        TB_LAYOUT_OK) {
        return TB_DOCUMENT_ELAYOUT;
    }
    ++document->checkpoint_count;
    tb_line_index_set_checkpoint(&document->lines,
                                 (uint32_t)(document->checkpoint_count - 1U));
    document->next_checkpoint_line =
        document->layout.line_index > UINT32_MAX -
        (uint32_t)document->checkpoint_interval_lines
            ? UINT32_MAX
            : document->layout.line_index +
              (uint32_t)document->checkpoint_interval_lines;
    return TB_DOCUMENT_OK;
}

int tb_document_init(TbDocument *document,
                     const char *source,
                     size_t source_length,
                     const TbFixed glyph_width[256],
                     TbFixed max_width,
                     TbFixed line_height,
                     TbFixed first_baseline,
                     TbBandCache *cache,
                     TbLineRecord *line_storage,
                     size_t line_capacity,
                     TbLayoutCheckpoint *checkpoint_storage,
                     size_t checkpoint_capacity,
                     size_t checkpoint_interval_lines)
{
    int result;

    if (document == NULL || cache == NULL || glyph_width == NULL ||
        line_storage == NULL || checkpoint_storage == NULL ||
        line_capacity == 0 || checkpoint_capacity == 0 ||
        checkpoint_interval_lines == 0 ||
        checkpoint_interval_lines > UINT32_MAX ||
        (source_length != 0 && source == NULL) ||
        source_length > UINT32_MAX || cache->pixels == NULL ||
        cache->width <= 0 || cache->band_height <= 0 ||
        cache->band_height > 32768 || cache->band_count <= 0) {
        return TB_DOCUMENT_EINVAL;
    }
    memset(document, 0, sizeof(*document));
    document->source = source;
    document->source_length = source_length;
    document->glyph_width = glyph_width;
    document->max_width = max_width;
    document->line_height = line_height;
    document->first_baseline = first_baseline;
    document->cache = cache;
    document->checkpoints = checkpoint_storage;
    document->checkpoint_capacity = checkpoint_capacity;
    document->checkpoint_interval_lines = checkpoint_interval_lines;
    document->next_checkpoint_line = (uint32_t)checkpoint_interval_lines;
    document->background = UINT32_C(0xFFF0F0F0);

    result = tb_line_index_init(&document->lines, line_storage, line_capacity);
    if (result != 0) {
        return TB_DOCUMENT_EINDEX;
    }
    result = tb_layout_init(&document->layout, max_width, line_height,
                            first_baseline, glyph_width,
                            tb_document_write, document);
    if (result != TB_LAYOUT_OK) {
        document->error = TB_DOCUMENT_ELAYOUT;
        return document->error;
    }
    if (tb_layout_save_checkpoint(&document->layout,
                                  &document->checkpoints[0]) != TB_LAYOUT_OK) {
        document->error = TB_DOCUMENT_ELAYOUT;
        return document->error;
    }
    document->checkpoint_count = 1;
    tb_line_index_set_checkpoint(&document->lines, 0);
    return TB_DOCUMENT_OK;
}

void tb_document_set_cancel(TbDocument *document, volatile uint32_t *cancel)
{
    if (document != NULL) {
        document->cancel = cancel;
    }
}

int tb_document_step(TbDocument *document, size_t max_bytes)
{
    size_t remaining;
    int result;

    if (document == NULL) {
        return TB_DOCUMENT_EINVAL;
    }
    if (document->error != TB_DOCUMENT_OK) {
        return document->error;
    }
    if (document->finished || max_bytes == 0) {
        return TB_DOCUMENT_OK;
    }
    if (document->cancel != NULL && *document->cancel != 0) {
        return TB_DOCUMENT_ECANCEL;
    }

    remaining = document->source_length - document->position;
    if (max_bytes > remaining) {
        max_bytes = remaining;
    }
    result = tb_layout_feed(
        &document->layout,
        max_bytes != 0 ? document->source + document->position : NULL,
        max_bytes);
    document->position = document->layout.source_offset;
    if (document->error != TB_DOCUMENT_OK) {
        return document->error;
    }
    if (result != TB_LAYOUT_OK) {
        document->error = TB_DOCUMENT_ELAYOUT;
        return document->error;
    }
    if (document->lines.error != 0) {
        document->error = TB_DOCUMENT_EINDEX;
        return document->error;
    }
    result = tb_document_save_checkpoint(document);
    if (result != TB_DOCUMENT_OK) {
        document->error = result;
        return result;
    }

    if (document->position == document->source_length) {
        result = tb_layout_finish(&document->layout);
        if (document->error != TB_DOCUMENT_OK) {
            return document->error;
        }
        if (result != TB_LAYOUT_OK) {
            document->error = TB_DOCUMENT_ELAYOUT;
            return document->error;
        }
        if (document->lines.error != 0) {
            document->error = TB_DOCUMENT_EINDEX;
            return document->error;
        }
        document->finished = 1;
    }
    return TB_DOCUMENT_OK;
}

int tb_document_build(TbDocument *document, size_t chunk_size)
{
    if (document == NULL || chunk_size == 0) {
        return TB_DOCUMENT_EINVAL;
    }
    while (!document->finished) {
        int result = tb_document_step(document, chunk_size);
        if (result != TB_DOCUMENT_OK) {
            return result;
        }
    }
    return TB_DOCUMENT_OK;
}

static int tb_document_target_done(const TbDocument *document)
{
    uint32_t band_top = document->target_band *
                        (uint32_t)document->cache->band_height;
    uint32_t band_bottom = band_top + (uint32_t)document->cache->band_height;
    int next_line_top = TB_FP_TO_INT(document->replay.baseline_y) -
                        TB_FP_TO_INT(document->line_height);
    return next_line_top >= (int)band_bottom;
}

static void tb_document_clear_band(TbDocument *document, uint32_t *pixels)
{
    size_t count = (size_t)document->cache->width *
                   (size_t)document->cache->band_height;
    size_t i = 0;
    uint32_t color = document->background;
    for (; i + 4U <= count; i += 4U) {
        pixels[i] = color;
        pixels[i + 1U] = color;
        pixels[i + 2U] = color;
        pixels[i + 3U] = color;
    }
    for (; i < count; ++i) {
        pixels[i] = color;
    }
}

int tb_document_ensure_band(TbDocument *document,
                            uint32_t band_index,
                            const uint32_t *protected_bands,
                            size_t protected_count)
{
    const TbLineRecord *line;
    const TbLayoutCheckpoint *checkpoint;
    uint32_t band_top;
    uint32_t band_bottom;
    uint32_t *pixels;
    int result = TB_DOCUMENT_OK;

    if (document == NULL ||
        (protected_count != 0 && protected_bands == NULL)) {
        return TB_DOCUMENT_EINVAL;
    }
    if (document->error != TB_DOCUMENT_OK) {
        return document->error;
    }
    if (tb_band_cache_lookup(document->cache, band_index) != NULL) {
        return TB_DOCUMENT_OK;
    }
    if (document->cancel != NULL && *document->cancel != 0) {
        return TB_DOCUMENT_ECANCEL;
    }
    if (band_index > 32767U / (uint32_t)document->cache->band_height ||
        document->content_x < 0 || document->content_x >= document->cache->width) {
        return TB_DOCUMENT_ERANGE;
    }
    band_top = band_index * (uint32_t)document->cache->band_height;
    band_bottom = band_top + (uint32_t)document->cache->band_height;
    if (band_bottom > 32768U) {
        return TB_DOCUMENT_ERANGE;
    }

    line = tb_line_index_first_baseline_after(
        &document->lines, (TbFixed)(band_top * TB_FP_ONE));
    while (line == NULL && !document->finished) {
        result = tb_document_step(document, TB_DOCUMENT_REPLAY_CHUNK);
        if (result != TB_DOCUMENT_OK) {
            return result;
        }
        line = tb_line_index_first_baseline_after(
            &document->lines, (TbFixed)(band_top * TB_FP_ONE));
    }

    pixels = tb_band_cache_begin_protected(document->cache, band_index,
                                            protected_bands, protected_count);
    if (pixels == NULL) {
        return TB_DOCUMENT_ECACHE;
    }
    tb_document_clear_band(document, pixels);

    /* No line intersects this band, including all bands past end of source. */
    if (line == NULL || TB_FP_TO_INT(line->baseline_y) -
                        TB_FP_TO_INT(document->line_height) >= (int)band_bottom) {
        if (document->cancel != NULL && *document->cancel != 0) {
            tb_band_cache_cancel(document->cache, band_index);
            return TB_DOCUMENT_ECANCEL;
        }
        return tb_band_cache_publish(document->cache, band_index)
            ? TB_DOCUMENT_OK : TB_DOCUMENT_ECACHE;
    }
    if (line->checkpoint_index >= document->checkpoint_count) {
        tb_band_cache_cancel(document->cache, band_index);
        return TB_DOCUMENT_EINDEX;
    }
    checkpoint = &document->checkpoints[line->checkpoint_index];

    document->target_pixels = pixels;
    document->target_band = band_index;
    document->render_error = 0;
    document->replaying = 1;
    result = tb_layout_restore_checkpoint(&document->replay, checkpoint,
                                          document->glyph_width,
                                          tb_document_write, document);
    if (result != TB_LAYOUT_OK) {
        result = TB_DOCUMENT_ELAYOUT;
    }

    while (result == TB_DOCUMENT_OK && !tb_document_target_done(document)) {
        size_t offset = document->replay.source_offset;
        if (document->cancel != NULL && *document->cancel != 0) {
            result = TB_DOCUMENT_ECANCEL;
            break;
        }
        size_t remaining;
        size_t chunk;
        int layout_result;

        if (offset > document->source_length) {
            result = TB_DOCUMENT_ERANGE;
            break;
        }
        remaining = document->source_length - offset;
        if (remaining == 0) {
            layout_result = tb_layout_finish(&document->replay);
            if (layout_result != TB_LAYOUT_OK) {
                result = TB_DOCUMENT_ELAYOUT;
            }
            break;
        }
        chunk = remaining < TB_DOCUMENT_REPLAY_CHUNK ? remaining
                                                     : TB_DOCUMENT_REPLAY_CHUNK;
        layout_result = tb_layout_feed(&document->replay,
                                       document->source + offset, chunk);
        if (layout_result != TB_LAYOUT_OK) {
            result = TB_DOCUMENT_ELAYOUT;
        }
        if (document->render_error != 0) {
            result = TB_DOCUMENT_ERENDER;
        }
    }

    if (document->render_error != 0) {
        result = TB_DOCUMENT_ERENDER;
    } else if (document->cancel != NULL && *document->cancel != 0) {
        result = TB_DOCUMENT_ECANCEL;
    }
    document->replaying = 0;
    document->target_pixels = NULL;
    if (result != TB_DOCUMENT_OK) {
        tb_band_cache_cancel(document->cache, band_index);
        return result;
    }
    if (!tb_band_cache_publish(document->cache, band_index)) {
        return TB_DOCUMENT_ECACHE;
    }
    return TB_DOCUMENT_OK;
}

int tb_document_ensure_range(TbDocument *document,
                             uint32_t document_y,
                             int height,
                             const uint32_t *protected_bands,
                             size_t protected_count)
{
    uint32_t protected_set[TB_BAND_MAX_SLOTS * 2];
    size_t set_count = 0;
    uint32_t last_y;
    uint32_t first_band;
    uint32_t last_band;
    uint32_t band;
    size_t i;

    if (document == NULL || height <= 0 ||
        (protected_count != 0 && protected_bands == NULL) ||
        protected_count > TB_BAND_MAX_SLOTS * 2 ||
        document_y > UINT32_MAX - (uint32_t)(height - 1)) {
        return TB_DOCUMENT_EINVAL;
    }
    last_y = document_y + (uint32_t)(height - 1);
    first_band = document_y / (uint32_t)document->cache->band_height;
    last_band = last_y / (uint32_t)document->cache->band_height;
    if (last_band - first_band + 1U >
        (uint32_t)document->cache->band_count) {
        return TB_DOCUMENT_ECACHE;
    }

    for (i = 0; i < protected_count; ++i) {
        protected_set[set_count++] = protected_bands[i];
    }
    for (band = first_band;; ++band) {
        int found = 0;
        for (i = 0; i < set_count; ++i) {
            if (protected_set[i] == band) {
                found = 1;
                break;
            }
        }
        if (!found) {
            if (set_count == TB_BAND_MAX_SLOTS * 2) {
                return TB_DOCUMENT_EINVAL;
            }
            protected_set[set_count++] = band;
        }
        if (band == last_band) {
            break;
        }
    }

    for (band = first_band;; ++band) {
        int result = tb_document_ensure_band(document, band,
                                             protected_set, set_count);
        if (result != TB_DOCUMENT_OK) {
            return result;
        }
        if (band == last_band) {
            break;
        }
    }
    return TB_DOCUMENT_OK;
}
