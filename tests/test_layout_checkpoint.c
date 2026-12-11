#include <stdio.h>
#include <string.h>

#include "../src/layout.h"

#define CHECK(x) do { if (!(x)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); return 1; \
} } while (0)

#define MAX_EVENTS 512
#define MAX_EVENT_DATA 128

typedef struct TestEvent {
    uint32_t line_index;
    TbFixed baseline_y;
    TbFixed width;
    uint32_t source_begin;
    uint32_t source_end;
    unsigned flags;
    size_t length;
    char data[MAX_EVENT_DATA];
} TestEvent;

typedef struct EventList {
    size_t count;
    int overflow;
    TestEvent events[MAX_EVENTS];
} EventList;

static TbFixed g_widths[256];
static EventList g_reference;

static void discard_write(void *user, const TbLineEvent *event)
{
    (void)user;
    (void)event;
}

static void collect_write(void *user, const TbLineEvent *event)
{
    EventList *list = (EventList *)user;
    TestEvent *out;
    if (list->count == MAX_EVENTS || event->length > MAX_EVENT_DATA) {
        list->overflow = 1;
        return;
    }
    out = &list->events[list->count++];
    out->line_index = event->line_index;
    out->baseline_y = event->baseline_y;
    out->width = event->width;
    out->source_begin = event->source_begin;
    out->source_end = event->source_end;
    out->flags = event->flags;
    out->length = event->length;
    if (event->length != 0) {
        memcpy(out->data, event->data, event->length);
    }
}

static int canonicalize(const EventList *input, EventList *output)
{
    size_t i;
    memset(output, 0, sizeof(*output));
    for (i = 0; i < input->count; ++i) {
        const TestEvent *event = &input->events[i];
        TestEvent *line;
        if ((event->flags & TB_LINE_BEGIN) != 0) {
            if (output->count == MAX_EVENTS) {
                return 0;
            }
            line = &output->events[output->count++];
            memset(line, 0, sizeof(*line));
            line->line_index = event->line_index;
            line->source_begin = event->source_begin;
            line->flags = TB_LINE_BEGIN | TB_LINE_END;
        }
        if (output->count == 0) {
            return 0;
        }
        line = &output->events[output->count - 1];
        if (line->line_index != event->line_index ||
            (line->baseline_y != 0 &&
             line->baseline_y != event->baseline_y)) {
            return 0;
        }
        line->baseline_y = event->baseline_y;
        if (event->length > MAX_EVENT_DATA - line->length) {
            return 0;
        }
        if (event->length != 0) {
            memcpy(line->data + line->length, event->data, event->length);
            line->length += event->length;
        }
        if ((event->flags & TB_LINE_END) != 0) {
            line->source_end = event->source_end;
            line->width = event->width;
        }
    }
    return input->overflow == 0;
}

static int same_event(const TestEvent *a, const TestEvent *b)
{
    return a->line_index == b->line_index &&
           a->baseline_y == b->baseline_y &&
           a->width == b->width &&
           a->source_begin == b->source_begin &&
           a->source_end == b->source_end &&
           a->flags == b->flags && a->length == b->length &&
           (a->length == 0 || memcmp(a->data, b->data, a->length) == 0);
}

static int test_source_ranges(void)
{
    static const char text[] = "  alpha beta   gamma ";
    TbLayoutCtx ctx;
    EventList list;
    memset(&list, 0, sizeof(list));
    CHECK(tb_layout_init(&ctx, TB_FP_FROM_INT(160), TB_FP_FROM_INT(32),
                         TB_FP_FROM_INT(32), g_widths,
                         collect_write, &list) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, text, sizeof(text) - 1U) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(list.overflow == 0);
    CHECK(list.count == 2);
    CHECK(list.events[0].source_begin == 2);
    CHECK(list.events[0].source_end == 12);
    CHECK(list.events[1].source_begin == 15);
    CHECK(list.events[1].source_end == 20);
    CHECK(list.events[0].length == 10);
    CHECK(memcmp(list.events[0].data, "alpha beta", 10) == 0);
    CHECK(ctx.source_offset == sizeof(text) - 1U);
    return 0;
}

static int test_overflow_ranges(void)
{
    static const char text[] = "abc defghij ";
    TbLayoutCtx ctx;
    EventList list;
    size_t i;
    memset(&list, 0, sizeof(list));
    CHECK(tb_layout_init(&ctx, TB_FP_FROM_INT(48), TB_FP_FROM_INT(32),
                         TB_FP_FROM_INT(32), g_widths,
                         collect_write, &list) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, text, sizeof(text) - 1U) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(list.overflow == 0);
    CHECK(list.count >= 5);
    CHECK(list.events[0].source_begin == 0);
    CHECK(list.events[0].source_end == 3);
    for (i = 1; i < list.count; ++i) {
        CHECK(list.events[i].line_index == 1);
    }
    CHECK(list.events[1].flags == TB_LINE_BEGIN);
    CHECK(list.events[1].source_begin == 4);
    CHECK(list.events[1].source_end == 7);
    CHECK(list.events[1].length == 3);
    CHECK(memcmp(list.events[1].data, "def", 3) == 0);
    CHECK(list.events[2].source_begin == 7);
    CHECK(list.events[2].source_end == 8);
    CHECK(list.events[list.count - 1].flags == TB_LINE_END);
    CHECK(list.events[list.count - 1].source_begin == 4);
    CHECK(list.events[list.count - 1].source_end == 11);
    return 0;
}

static int make_reference(const char *text, size_t length)
{
    static EventList raw;
    TbLayoutCtx ctx;
    memset(&raw, 0, sizeof(raw));
    CHECK(tb_layout_init(&ctx, TB_FP_FROM_INT(173), TB_FP_FROM_INT(29),
                         TB_FP_FROM_INT(41), g_widths,
                         collect_write, &raw) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, text, length) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(canonicalize(&raw, &g_reference) != 0);
    return 0;
}

static int test_every_checkpoint(const char *text, size_t length)
{
    size_t split;
    int restored_cases = 0;
    CHECK(make_reference(text, length) == 0);

    for (split = 0; split <= length; ++split) {
        TbLayoutCtx prefix;
        TbLayoutCtx replay;
        TbLayoutCheckpoint checkpoint;
        EventList raw;
        EventList actual;
        size_t reference_index = 0;
        size_t i;

        CHECK(tb_layout_init(&prefix, TB_FP_FROM_INT(173), TB_FP_FROM_INT(29),
                             TB_FP_FROM_INT(41), g_widths,
                             discard_write, NULL) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&prefix, text, split) == TB_LAYOUT_OK);
        CHECK(prefix.source_offset == split);
        if (tb_layout_save_checkpoint(&prefix, &checkpoint) != TB_LAYOUT_OK) {
            CHECK(prefix.state == TB_LAYOUT_OVERFLOW_WORD);
            continue;
        }
        CHECK(checkpoint.source_offset == split);
        memset(&raw, 0, sizeof(raw));
        CHECK(tb_layout_restore_checkpoint(&replay, &checkpoint, g_widths,
                                           collect_write, &raw) ==
              TB_LAYOUT_OK);
        for (i = split; i < length; ++i) {
            CHECK(tb_layout_feed(&replay, text + i, 1) == TB_LAYOUT_OK);
        }
        CHECK(tb_layout_finish(&replay) == TB_LAYOUT_OK);
        CHECK(canonicalize(&raw, &actual) != 0);

        while (reference_index < g_reference.count &&
               g_reference.events[reference_index].line_index <
               checkpoint.line_index) {
            ++reference_index;
        }
        if (actual.count != g_reference.count - reference_index) {
            printf("count split=%lu line=%lu actual=%lu expected=%lu refindex=%lu\n",
                   (unsigned long)split, (unsigned long)checkpoint.line_index,
                   (unsigned long)actual.count,
                   (unsigned long)(g_reference.count - reference_index),
                   (unsigned long)reference_index);
        }
        CHECK(actual.count == g_reference.count - reference_index);
        for (i = 0; i < actual.count; ++i) {
            if (!same_event(&actual.events[i],
                            &g_reference.events[reference_index + i])) {
                printf("checkpoint split=%lu event=%lu\n",
                       (unsigned long)split, (unsigned long)i);
                return 1;
            }
        }
        ++restored_cases;
    }
    CHECK(restored_cases > 20);
    printf("checkpoint replay: %d safe split points passed\n", restored_cases);
    return 0;
}

static int test_invalid_and_range(void)
{
    TbLayoutCtx ctx;
    TbLayoutCheckpoint checkpoint;
    CHECK(tb_layout_init(&ctx, TB_FP_FROM_INT(16), TB_FP_FROM_INT(32),
                         TB_FP_FROM_INT(32), g_widths,
                         discard_write, NULL) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, "ab", 2) == TB_LAYOUT_OK);
    CHECK(ctx.state == TB_LAYOUT_OVERFLOW_WORD);
    CHECK(tb_layout_save_checkpoint(&ctx, &checkpoint) == TB_LAYOUT_EINVAL);
    memset(&checkpoint, 0, sizeof(checkpoint));
    CHECK(tb_layout_restore_checkpoint(&ctx, &checkpoint, g_widths,
                                       discard_write, NULL) == TB_LAYOUT_EINVAL);

    CHECK(tb_layout_init(&ctx, TB_FP_FROM_INT(160), TB_FP_FROM_INT(32),
                         TB_FP_FROM_INT(32), g_widths,
                         discard_write, NULL) == TB_LAYOUT_OK);
    ctx.source_offset = UINT32_MAX;
    CHECK(tb_layout_feed(&ctx, "x", 1) == TB_LAYOUT_ERANGE);
    CHECK(ctx.source_offset == UINT32_MAX);
    return 0;
}

int main(void)
{
    static const char stress[] =
        "  Deterministic checkpoints preserve partial words and lines.  \n\n"
        "Consecutive     spaces disappear at wrap points. "
        "abcdefghijklmnopqrstuvwxyz0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ\n"
        "Then ordinary text resumes with another deliberately long tail "
        "so every safe source split can be restored and fed byte by byte.";
    int i;
    for (i = 0; i < 256; ++i) {
        g_widths[i] = TB_FP_FROM_INT(16);
    }
    CHECK(test_source_ranges() == 0);
    CHECK(test_overflow_ranges() == 0);
    CHECK(test_every_checkpoint(stress, sizeof(stress) - 1U) == 0);
    CHECK(test_invalid_and_range() == 0);
    printf("All layout checkpoint/source-offset tests passed.\n");
    return 0;
}
