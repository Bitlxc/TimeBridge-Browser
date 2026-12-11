#include "../src/line_index.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define GUARD_A UINT32_C(0x13579BDF)
#define GUARD_B UINT32_C(0x2468ACE0)
#define REF_MAX_LINES 512u

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "CHECK failed at %s:%d: %s\n",                 \
                    __FILE__, __LINE__, #condition);                         \
            return 0;                                                        \
        }                                                                    \
    } while (0)

typedef struct GuardedRecords {
    uint32_t before;
    TbLineRecord records[8];
    uint32_t after;
} GuardedRecords;

typedef struct ReferenceSink {
    TbLineRecord lines[REF_MAX_LINES];
    size_t count;
    size_t active_index;
    int active;
    int failed;
} ReferenceSink;

static TbFixed g_widths[256];

static TbLineEvent make_event(uint32_t line_index,
                              TbFixed baseline_y,
                              TbFixed width,
                              uint32_t source_begin,
                              uint32_t source_end,
                              unsigned flags)
{
    TbLineEvent event;
    event.line_index = line_index;
    event.baseline_y = baseline_y;
    event.width = width;
    event.source_begin = source_begin;
    event.source_end = source_end;
    event.data = NULL;
    event.length = 0;
    event.flags = flags;
    return event;
}

static void set_uniform_width(TbFixed width)
{
    size_t i;
    for (i = 0; i < 256; ++i) {
        g_widths[i] = width;
    }
}

static void reference_write(void *user, const TbLineEvent *event)
{
    ReferenceSink *sink = (ReferenceSink *)user;
    TbLineRecord *line;

    if (sink->failed) {
        return;
    }
    if ((event->flags & TB_LINE_BEGIN) != 0) {
        if (sink->active || sink->count == REF_MAX_LINES) {
            sink->failed = 1;
            return;
        }
        sink->active = 1;
        sink->active_index = sink->count;
        line = &sink->lines[sink->count++];
        line->line_index = event->line_index;
        line->source_begin = event->source_begin;
        line->source_end = event->source_end;
        line->checkpoint_index = 0;
        line->baseline_y = event->baseline_y;
        line->width = 0;
    }
    if (!sink->active) {
        sink->failed = 1;
        return;
    }
    line = &sink->lines[sink->active_index];
    if (line->line_index != event->line_index ||
        line->baseline_y != event->baseline_y) {
        sink->failed = 1;
        return;
    }
    if ((event->flags & TB_LINE_END) != 0) {
        if (event->source_begin != line->source_begin ||
            event->source_end < line->source_begin) {
            sink->failed = 1;
            return;
        }
        line->source_end = event->source_end;
        line->width = event->width;
        sink->active = 0;
    }
}

static int test_init_and_ordinary_lines(void)
{
    GuardedRecords guarded;
    TbLineIndex index;
    TbLineEvent event;
    const TbLineRecord *line;

    CHECK(tb_line_index_init(NULL, guarded.records, 8) == TB_LINE_INDEX_EINVAL);
    CHECK(tb_line_index_init(&index, NULL, 1) == TB_LINE_INDEX_EINVAL);
    CHECK(index.error == TB_LINE_INDEX_EINVAL);
    CHECK(tb_line_index_init(&index, NULL, 0) == TB_LINE_INDEX_OK);
    CHECK(index.count == 0 && index.capacity == 0);
    CHECK(tb_line_index_get(&index, 0) == NULL);
    CHECK(tb_line_index_first_baseline_after(&index, 0) == NULL);
    CHECK(tb_line_index_get(NULL, 0) == NULL);
    CHECK(tb_line_index_first_baseline_after(NULL, 0) == NULL);

    guarded.before = GUARD_A;
    guarded.after = GUARD_B;
    memset(guarded.records, 0, sizeof(guarded.records));
    CHECK(tb_line_index_init(&index, guarded.records, 8) == TB_LINE_INDEX_OK);
    CHECK(tb_line_index_set_checkpoint(&index, 7) == TB_LINE_INDEX_OK);

    event = make_event(0, TB_FP_FROM_INT(20), TB_FP_FROM_INT(3),
                       2, 5, TB_LINE_BEGIN | TB_LINE_END);
    event.data = "abc";
    event.length = 3;
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_OK);
    CHECK(index.count == 1 && !index.active);
    line = tb_line_index_get(&index, 0);
    CHECK(line != NULL);
    CHECK(line->line_index == 0);
    CHECK(line->source_begin == 2 && line->source_end == 5);
    CHECK(line->checkpoint_index == 7);
    CHECK(line->baseline_y == TB_FP_FROM_INT(20));
    CHECK(line->width == TB_FP_FROM_INT(3));

    CHECK(tb_line_index_set_checkpoint(&index, 9) == TB_LINE_INDEX_OK);
    event = make_event(1, TB_FP_FROM_INT(34), TB_FP_FROM_INT(4),
                       8, 12, TB_LINE_BEGIN | TB_LINE_END);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_OK && index.count == 2);
    line = tb_line_index_get(&index, 1);
    CHECK(line != NULL && line->checkpoint_index == 9);
    CHECK(line->source_begin == 8 && line->source_end == 12);
    CHECK(line->baseline_y == TB_FP_FROM_INT(34));
    CHECK(line->width == TB_FP_FROM_INT(4));
    CHECK(tb_line_index_get(&index, 2) == NULL);
    CHECK(tb_line_index_get(&index, UINT32_MAX) == NULL);
    CHECK(index.error == TB_LINE_INDEX_OK);
    CHECK(guarded.before == GUARD_A && guarded.after == GUARD_B);
    return 1;
}

static int test_long_word_across_chunks(void)
{
    static char input[4 + 4096 + 8];
    static const size_t chunks[] = { 1, 2, 7, 3, 257, 5, 31, 4 };
    GuardedRecords guarded;
    TbLineIndex index;
    TbLayoutCtx layout;
    size_t input_length = 0;
    size_t position = 0;
    size_t step = 0;
    const TbLineRecord *line;

    memcpy(input + input_length, "pre ", 4);
    input_length += 4;
    memset(input + input_length, 'W', 4096);
    input_length += 4096;
    memcpy(input + input_length, " tail ok", 8);
    input_length += 8;

    guarded.before = GUARD_A;
    guarded.after = GUARD_B;
    set_uniform_width(TB_FP_ONE);
    CHECK(tb_line_index_init(&index, guarded.records, 8) == TB_LINE_INDEX_OK);
    CHECK(tb_line_index_set_checkpoint(&index, 3) == TB_LINE_INDEX_OK);
    CHECK(tb_layout_init(&layout, TB_FP_FROM_INT(10), TB_FP_FROM_INT(14),
                         TB_FP_FROM_INT(20), g_widths,
                         tb_line_index_write, &index) == TB_LAYOUT_OK);
    while (position < input_length) {
        size_t amount = chunks[step % (sizeof(chunks) / sizeof(chunks[0]))];
        if (amount > input_length - position) {
            amount = input_length - position;
        }
        CHECK(tb_layout_feed(&layout, input + position, amount) == TB_LAYOUT_OK);
        position += amount;
        ++step;
    }
    CHECK(tb_layout_finish(&layout) == TB_LAYOUT_OK);
    CHECK(index.error == TB_LINE_INDEX_OK);
    CHECK(index.count == 3 && !index.active);

    line = tb_line_index_get(&index, 0);
    CHECK(line != NULL && line->source_begin == 0 && line->source_end == 3);
    CHECK(line->width == TB_FP_FROM_INT(3));
    CHECK(line->baseline_y == TB_FP_FROM_INT(20));
    CHECK(line->checkpoint_index == 3);

    line = tb_line_index_get(&index, 1);
    CHECK(line != NULL && line->source_begin == 4 && line->source_end == 4100);
    CHECK(line->width == TB_FP_FROM_INT(4096));
    CHECK(line->baseline_y == TB_FP_FROM_INT(34));
    CHECK(line->checkpoint_index == 3);

    line = tb_line_index_get(&index, 2);
    CHECK(line != NULL && line->source_begin == 4101 && line->source_end == 4108);
    CHECK(line->width == TB_FP_FROM_INT(7));
    CHECK(line->baseline_y == TB_FP_FROM_INT(48));
    CHECK(line->checkpoint_index == 3);
    CHECK(guarded.before == GUARD_A && guarded.after == GUARD_B);
    return 1;
}

static int test_checkpoint_captured_at_begin(void)
{
    TbLineRecord records[2];
    TbLineIndex index;
    TbLineEvent event;

    CHECK(tb_line_index_init(&index, records, 2) == TB_LINE_INDEX_OK);
    CHECK(tb_line_index_set_checkpoint(&index, 11) == TB_LINE_INDEX_OK);
    event = make_event(0, 100, 0, 5, 8, TB_LINE_BEGIN);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_OK && index.active && index.count == 1);
    CHECK(records[0].checkpoint_index == 11);
    CHECK(records[0].source_begin == 5 && records[0].source_end == 8);
    CHECK(records[0].width == 0);

    CHECK(tb_line_index_set_checkpoint(&index, 22) == TB_LINE_INDEX_OK);
    event = make_event(0, 100, 0, 8, 10, 0);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_OK && index.count == 1);
    CHECK(records[0].checkpoint_index == 11);
    CHECK(records[0].source_end == 8); /* DATA does not complete the range. */

    CHECK(tb_line_index_set_checkpoint(&index, 33) == TB_LINE_INDEX_OK);
    event = make_event(0, 100, 500, 5, 10, TB_LINE_END);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_OK && !index.active);
    CHECK(records[0].checkpoint_index == 11);
    CHECK(records[0].source_end == 10 && records[0].width == 500);

    CHECK(tb_line_index_set_checkpoint(&index, 44) == TB_LINE_INDEX_OK);
    event = make_event(1, 120, 20, 12, 14, TB_LINE_BEGIN | TB_LINE_END);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_OK && index.count == 2);
    CHECK(records[0].checkpoint_index == 11);
    CHECK(records[1].checkpoint_index == 44);
    return 1;
}

static uint32_t test_random(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static int test_random_text_and_chunks(void)
{
    static ReferenceSink reference;
    char input[512];
    uint32_t random_state = UINT32_C(0x51A7C0DE);
    size_t test_case;

    set_uniform_width(TB_FP_ONE);
    for (test_case = 0; test_case < 400; ++test_case) {
        TbLineRecord records[REF_MAX_LINES];
        TbLineIndex index;
        TbLayoutCtx layout;
        size_t length = 1 + test_random(&random_state) % sizeof(input);
        size_t max_width = 1 + test_random(&random_state) % 64;
        size_t position = 0;
        size_t i;

        for (i = 0; i < length; ++i) {
            uint32_t value = test_random(&random_state);
            if (test_case % 7 != 0 && value % 5 == 0) {
                input[i] = ' ';
            } else {
                input[i] = (char)('a' + value % 26);
            }
        }

        /* Independent fragment-collapsing reference, fed in one chunk. */
        memset(&reference, 0, sizeof(reference));
        CHECK(tb_layout_init(&layout, TB_FP_FROM_INT(max_width),
                             TB_FP_FROM_INT(14), TB_FP_FROM_INT(20),
                             g_widths, reference_write, &reference) ==
              TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&layout, input, length) == TB_LAYOUT_OK);
        CHECK(tb_layout_finish(&layout) == TB_LAYOUT_OK);
        CHECK(!reference.failed && !reference.active);

        CHECK(tb_line_index_init(&index, records, REF_MAX_LINES) ==
              TB_LINE_INDEX_OK);
        CHECK(tb_line_index_set_checkpoint(&index, (uint32_t)test_case + 1000U) ==
              TB_LINE_INDEX_OK);
        CHECK(tb_layout_init(&layout, TB_FP_FROM_INT(max_width),
                             TB_FP_FROM_INT(14), TB_FP_FROM_INT(20),
                             g_widths, tb_line_index_write, &index) ==
              TB_LAYOUT_OK);
        while (position < length) {
            size_t amount = 1 + test_random(&random_state) % 29;
            if (amount > length - position) {
                amount = length - position;
            }
            CHECK(tb_layout_feed(&layout, input + position, amount) ==
                  TB_LAYOUT_OK);
            position += amount;
        }
        CHECK(tb_layout_finish(&layout) == TB_LAYOUT_OK);
        CHECK(index.error == TB_LINE_INDEX_OK && !index.active);
        CHECK(index.count == reference.count);

        for (i = 0; i < reference.count; ++i) {
            const TbLineRecord *actual = tb_line_index_get(&index, (uint32_t)i);
            const TbLineRecord *expected = &reference.lines[i];
            CHECK(actual != NULL);
            CHECK(actual->line_index == expected->line_index);
            CHECK(actual->source_begin == expected->source_begin);
            CHECK(actual->source_end == expected->source_end);
            CHECK(actual->baseline_y == expected->baseline_y);
            CHECK(actual->width == expected->width);
            CHECK(actual->checkpoint_index == (uint32_t)test_case + 1000U);
        }
        CHECK(tb_line_index_get(&index, (uint32_t)index.count) == NULL);
    }
    return 1;
}

static int test_capacity_and_sticky_error(void)
{
    struct SmallGuard {
        uint32_t before;
        TbLineRecord record[1];
        uint32_t after;
    } guarded;
    TbLineRecord before_error;
    TbLineIndex index;
    TbLineEvent event;

    guarded.before = GUARD_A;
    guarded.after = GUARD_B;
    memset(&guarded.record[0], 0, sizeof(guarded.record[0]));
    CHECK(tb_line_index_init(&index, guarded.record, 1) == TB_LINE_INDEX_OK);
    event = make_event(0, 10, 3, 0, 1, TB_LINE_BEGIN | TB_LINE_END);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_OK && index.count == 1);
    before_error = guarded.record[0];

    event = make_event(1, 20, 4, 1, 2, TB_LINE_BEGIN | TB_LINE_END);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_ECAPACITY);
    CHECK(index.count == 1 && !index.active);
    CHECK(memcmp(&before_error, &guarded.record[0], sizeof(before_error)) == 0);
    event = make_event(99, 30, 0, 9, 2, 0x80u);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_ECAPACITY); /* First error wins. */
    CHECK(tb_line_index_set_checkpoint(&index, 8) == TB_LINE_INDEX_ECAPACITY);
    CHECK(index.current_checkpoint == 0);
    CHECK(guarded.before == GUARD_A && guarded.after == GUARD_B);

    CHECK(tb_line_index_init(&index, NULL, 0) == TB_LINE_INDEX_OK);
    event = make_event(0, 10, 1, 0, 1, TB_LINE_BEGIN | TB_LINE_END);
    tb_line_index_write(&index, &event);
    CHECK(index.error == TB_LINE_INDEX_ECAPACITY && index.count == 0);
    return 1;
}

static int expect_sequence_error(TbLineIndex *index,
                                 TbLineRecord records[2],
                                 const TbLineEvent *first,
                                 const TbLineEvent *second,
                                 int expected_error)
{
    CHECK(tb_line_index_init(index, records, 2) == TB_LINE_INDEX_OK);
    if (first != NULL) {
        tb_line_index_write(index, first);
        CHECK(index->error == TB_LINE_INDEX_OK);
    }
    tb_line_index_write(index, second);
    CHECK(index->error == expected_error);
    return 1;
}

static int test_sequence_and_invalid_guards(void)
{
    GuardedRecords guarded;
    TbLineIndex index;
    TbLineEvent begin;
    TbLineEvent event;

    guarded.before = GUARD_A;
    guarded.after = GUARD_B;
    begin = make_event(0, 10, 0, 2, 3, TB_LINE_BEGIN);

    event = make_event(0, 10, 0, 2, 3, 0);
    CHECK(expect_sequence_error(&index, guarded.records, NULL, &event,
                                TB_LINE_INDEX_ESEQUENCE));
    CHECK(index.count == 0);

    event = make_event(0, 10, 1, 2, 3, TB_LINE_END);
    CHECK(expect_sequence_error(&index, guarded.records, NULL, &event,
                                TB_LINE_INDEX_ESEQUENCE));
    CHECK(index.count == 0);

    event = make_event(0, 10, 0, 3, 4, TB_LINE_BEGIN);
    CHECK(expect_sequence_error(&index, guarded.records, &begin, &event,
                                TB_LINE_INDEX_ESEQUENCE));
    CHECK(index.count == 1 && index.active);

    event = make_event(1, 10, 0, 0, 1, TB_LINE_BEGIN);
    CHECK(expect_sequence_error(&index, guarded.records, NULL, &event,
                                TB_LINE_INDEX_ESEQUENCE));
    CHECK(index.count == 0);

    event = make_event(1, 10, 0, 3, 4, 0);
    CHECK(expect_sequence_error(&index, guarded.records, &begin, &event,
                                TB_LINE_INDEX_ESEQUENCE));

    event = make_event(0, 11, 0, 3, 4, 0);
    CHECK(expect_sequence_error(&index, guarded.records, &begin, &event,
                                TB_LINE_INDEX_ESEQUENCE));

    event = make_event(0, 10, 5, 0, 4, TB_LINE_END);
    CHECK(expect_sequence_error(&index, guarded.records, &begin, &event,
                                TB_LINE_INDEX_ESOURCE));
    CHECK(index.active); /* Failed END did not forge a completed line. */

    CHECK(tb_line_index_init(&index, guarded.records, 2) == TB_LINE_INDEX_OK);
    tb_line_index_write(&index, NULL);
    CHECK(index.error == TB_LINE_INDEX_EINVAL && index.count == 0);

    event = make_event(0, 10, 0, 0, 1, 0x80u);
    CHECK(expect_sequence_error(&index, guarded.records, NULL, &event,
                                TB_LINE_INDEX_EINVAL));

    event = make_event(0, 10, 0, 0, 1, TB_LINE_BEGIN | TB_LINE_END);
    event.length = 1;
    event.data = NULL;
    CHECK(expect_sequence_error(&index, guarded.records, NULL, &event,
                                TB_LINE_INDEX_EINVAL));

    event = make_event(0, 10, 0, 5, 4, TB_LINE_BEGIN | TB_LINE_END);
    CHECK(expect_sequence_error(&index, guarded.records, NULL, &event,
                                TB_LINE_INDEX_ESOURCE));
    CHECK(index.count == 0);
    CHECK(guarded.before == GUARD_A && guarded.after == GUARD_B);
    return 1;
}

static int check_baseline_result(const TbLineIndex *index,
                                 TbFixed y,
                                 size_t expected)
{
    const TbLineRecord *line = tb_line_index_first_baseline_after(index, y);
    CHECK(line != NULL);
    CHECK((size_t)(line - index->records) == expected);
    CHECK(line->baseline_y > y);
    return 1;
}

static int test_baseline_binary_search_boundaries(void)
{
    static const TbFixed baselines[] = {
        -20, -20, 0, 20, 20, 20, INT32_MAX
    };
    TbLineRecord records[sizeof(baselines) / sizeof(baselines[0])];
    TbLineIndex index;
    TbLineEvent event;
    size_t i;

    CHECK(tb_line_index_init(&index, records,
                             sizeof(records) / sizeof(records[0])) ==
          TB_LINE_INDEX_OK);
    CHECK(tb_line_index_first_baseline_after(&index, INT32_MIN) == NULL);
    for (i = 0; i < sizeof(baselines) / sizeof(baselines[0]); ++i) {
        event = make_event((uint32_t)i, baselines[i], (TbFixed)i,
                           (uint32_t)i, (uint32_t)i + 1U,
                           TB_LINE_BEGIN | TB_LINE_END);
        tb_line_index_write(&index, &event);
        CHECK(index.error == TB_LINE_INDEX_OK);
    }
    CHECK(index.count == sizeof(baselines) / sizeof(baselines[0]));

    CHECK(check_baseline_result(&index, INT32_MIN, 0));
    CHECK(check_baseline_result(&index, -21, 0));
    CHECK(check_baseline_result(&index, -20, 2)); /* Skip equal baselines. */
    CHECK(check_baseline_result(&index, -1, 2));
    CHECK(check_baseline_result(&index, 0, 3));
    CHECK(check_baseline_result(&index, 19, 3));
    CHECK(check_baseline_result(&index, 20, 6));
    CHECK(check_baseline_result(&index, INT32_MAX - 1, 6));
    CHECK(tb_line_index_first_baseline_after(&index, INT32_MAX) == NULL);
    return 1;
}

typedef int (*TestFunction)(void);

typedef struct TestCase {
    const char *name;
    TestFunction function;
} TestCase;

int main(void)
{
    static const TestCase tests[] = {
        { "init and ordinary lines", test_init_and_ordinary_lines },
        { "4096-byte word across chunks", test_long_word_across_chunks },
        { "checkpoint captured at BEGIN", test_checkpoint_captured_at_begin },
        { "400 random texts and chunkings", test_random_text_and_chunks },
        { "capacity and sticky errors", test_capacity_and_sticky_error },
        { "sequence and invalid event guards", test_sequence_and_invalid_guards },
        { "baseline binary-search boundaries", test_baseline_binary_search_boundaries }
    };
    size_t i;

    for (i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (!tests[i].function()) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            return 1;
        }
        printf("PASS: %s\n", tests[i].name);
    }
    printf("All line index tests passed.\n");
    return 0;
}
