#include "../src/layout.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define TEST_MAX_LINES 1024u
#define TEST_STORAGE 131072u
#define GUARD_A UINT32_C(0x13579BDF)
#define GUARD_B UINT32_C(0x2468ACE0)

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            fprintf(stderr, "CHECK failed at %s:%d: %s\n",                 \
                    __FILE__, __LINE__, #condition);                         \
            return 0;                                                        \
        }                                                                    \
    } while (0)

typedef struct TestLine {
    uint32_t line_index;
    size_t offset;
    size_t length;
    TbFixed width;
    TbFixed baseline_y;
} TestLine;

typedef struct TestSink {
    TestLine lines[TEST_MAX_LINES];
    size_t line_count;
    int active;
    size_t active_line;
    char storage[TEST_STORAGE];
    size_t used;
    int failed;
} TestSink;

typedef struct OutputWordCursor {
    const TestSink *sink;
    size_t line;
    size_t position;
} OutputWordCursor;

static TestSink g_sink_a;
static TestSink g_sink_b;
static TbFixed g_widths[256];

static void test_sink_write(void *user, const TbLineEvent *event)
{
    TestSink *sink = (TestSink *)user;
    TestLine *line;

    if (sink->failed) {
        return;
    }
    if ((event->flags & ~(TB_LINE_BEGIN | TB_LINE_END)) != 0 ||
        (event->length != 0 && event->data == NULL)) {
        sink->failed = 1;
        return;
    }

    if ((event->flags & TB_LINE_BEGIN) != 0) {
        if (sink->active || sink->line_count == TEST_MAX_LINES) {
            sink->failed = 1;
            return;
        }
        sink->active = 1;
        sink->active_line = sink->line_count;
        line = &sink->lines[sink->line_count++];
        line->line_index = event->line_index;
        line->offset = sink->used;
        line->length = 0;
        line->width = 0;
        line->baseline_y = event->baseline_y;
    }

    if (!sink->active) {
        sink->failed = 1;
        return;
    }
    line = &sink->lines[sink->active_line];
    if (line->line_index != event->line_index ||
        line->baseline_y != event->baseline_y) {
        sink->failed = 1;
        return;
    }

    if (event->length != 0) {
        if (sink->used >= TEST_STORAGE ||
            event->length > TEST_STORAGE - sink->used - 1) {
            sink->failed = 1;
            return;
        }
        memcpy(sink->storage + sink->used, event->data, event->length);
        sink->used += event->length;
        line->length += event->length;
    }

    if ((event->flags & TB_LINE_END) != 0) {
        if (sink->used >= TEST_STORAGE) {
            sink->failed = 1;
            return;
        }
        line->width = event->width;
        sink->storage[sink->used++] = '\0';
        sink->active = 0;
    }
}

static void set_uniform_width(TbFixed width)
{
    size_t i;
    for (i = 0; i < 256; ++i) {
        g_widths[i] = width;
    }
}

static int init_layout(TbLayoutCtx *ctx, TestSink *sink, TbFixed max_width)
{
    memset(sink, 0, sizeof(*sink));
    return tb_layout_init(ctx, max_width, TB_FP_FROM_INT(14),
                          TB_FP_FROM_INT(20), g_widths,
                          test_sink_write, sink);
}

static int sink_complete(const TestSink *sink)
{
    return !sink->failed && !sink->active;
}

static int expect_line_bytes(const TestSink *sink,
                             size_t index,
                             const char *expected,
                             size_t expected_length,
                             TbFixed expected_width,
                             TbFixed expected_baseline)
{
    const TestLine *line;

    CHECK(index < sink->line_count);
    line = &sink->lines[index];
    CHECK(line->line_index == (uint32_t)index);
    CHECK(line->length == expected_length);
    CHECK(line->width == expected_width);
    CHECK(line->baseline_y == expected_baseline);
    CHECK(memcmp(sink->storage + line->offset, expected, expected_length) == 0);
    CHECK(sink->storage[line->offset + line->length] == '\0');
    return 1;
}

static int expect_line(const TestSink *sink,
                       size_t index,
                       const char *expected,
                       int width_px,
                       int baseline_px)
{
    return expect_line_bytes(sink, index, expected, strlen(expected),
                             TB_FP_FROM_INT(width_px),
                             TB_FP_FROM_INT(baseline_px));
}

static int feed_pattern(TbLayoutCtx *ctx, const char *data, size_t length)
{
    static const size_t pattern[] = { 1, 2, 7, 3, 19, 4, 11, 5, 31 };
    size_t position = 0;
    size_t step = 0;

    while (position < length) {
        size_t amount = pattern[step % (sizeof(pattern) / sizeof(pattern[0]))];
        if (amount > length - position) {
            amount = length - position;
        }
        CHECK(tb_layout_feed(ctx, data + position, amount) == TB_LAYOUT_OK);
        position += amount;
        ++step;
    }
    return 1;
}

static int test_basic_wrap(void)
{
    static const char input[] = "hello world from TimeBridge";
    TbLayoutCtx ctx;

    set_uniform_width(TB_FP_ONE);
    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(10)) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, input, strlen(input)) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(sink_complete(&g_sink_a));
    CHECK(g_sink_a.line_count == 3);
    CHECK(expect_line(&g_sink_a, 0, "hello", 5, 20));
    CHECK(expect_line(&g_sink_a, 1, "world from", 10, 34));
    CHECK(expect_line(&g_sink_a, 2, "TimeBridge", 10, 48));
    CHECK(ctx.x == 0);
    CHECK(ctx.baseline_y == TB_FP_FROM_INT(62));
    return 1;
}

static int test_exact_fit_and_spaces(void)
{
    static const char exact[] = "abc def";
    static const char internal[] = "aa   bb cc";
    static const char wrapping_spaces[] = "  aa    b  ";
    static const char only_spaces[] = "     ";
    TbLayoutCtx ctx;

    set_uniform_width(TB_FP_ONE);

    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(7)) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, exact, strlen(exact)) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(g_sink_a.line_count == 1);
    CHECK(expect_line(&g_sink_a, 0, "abc def", 7, 20));

    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(8)) == TB_LAYOUT_OK);
    CHECK(feed_pattern(&ctx, internal, strlen(internal)));
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(g_sink_a.line_count == 2);
    CHECK(expect_line(&g_sink_a, 0, "aa   bb", 7, 20));
    CHECK(expect_line(&g_sink_a, 1, "cc", 2, 34));

    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(5)) == TB_LAYOUT_OK);
    CHECK(feed_pattern(&ctx, wrapping_spaces, strlen(wrapping_spaces)));
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(g_sink_a.line_count == 2);
    CHECK(expect_line(&g_sink_a, 0, "aa", 2, 20));
    CHECK(expect_line(&g_sink_a, 1, "b", 1, 34));

    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(5)) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, only_spaces, strlen(only_spaces)) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(sink_complete(&g_sink_a));
    CHECK(g_sink_a.line_count == 0);
    CHECK(ctx.x == 0);
    return 1;
}

static int test_very_long_word_across_chunks(void)
{
    static char input[4 + 4096 + 8];
    static char expected_word[4096];
    TbLayoutCtx ctx;
    size_t position = 0;

    memcpy(input + position, "pre ", 4);
    position += 4;
    memset(input + position, 'W', sizeof(expected_word));
    memset(expected_word, 'W', sizeof(expected_word));
    position += sizeof(expected_word);
    memcpy(input + position, " tail ok", 8);
    position += 8;

    set_uniform_width(TB_FP_ONE);
    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(10)) == TB_LAYOUT_OK);
    CHECK(feed_pattern(&ctx, input, position));
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(sink_complete(&g_sink_a));
    CHECK(g_sink_a.line_count == 3);
    CHECK(expect_line(&g_sink_a, 0, "pre", 3, 20));
    CHECK(expect_line_bytes(&g_sink_a, 1, expected_word,
                            sizeof(expected_word), TB_FP_FROM_INT(4096),
                            TB_FP_FROM_INT(34)));
    CHECK(expect_line(&g_sink_a, 2, "tail ok", 7, 48));
    return 1;
}

static int test_narrower_than_one_glyph(void)
{
    static const char input[] = "ab cd";
    TbLayoutCtx ctx;

    set_uniform_width(TB_FP_ONE);
    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_ONE / 2) == TB_LAYOUT_OK);
    CHECK(feed_pattern(&ctx, input, strlen(input)));
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(sink_complete(&g_sink_a));
    CHECK(g_sink_a.line_count == 2);
    CHECK(expect_line(&g_sink_a, 0, "ab", 2, 20));
    CHECK(expect_line(&g_sink_a, 1, "cd", 2, 34));
    return 1;
}

static int sinks_equal(const TestSink *a, const TestSink *b)
{
    size_t i;

    CHECK(sink_complete(a));
    CHECK(sink_complete(b));
    CHECK(a->line_count == b->line_count);
    for (i = 0; i < a->line_count; ++i) {
        const TestLine *left = &a->lines[i];
        const TestLine *right = &b->lines[i];
        CHECK(left->line_index == right->line_index);
        CHECK(left->length == right->length);
        CHECK(left->width == right->width);
        CHECK(left->baseline_y == right->baseline_y);
        CHECK(memcmp(a->storage + left->offset,
                     b->storage + right->offset, left->length) == 0);
    }
    return 1;
}

static int test_every_chunk_boundary(void)
{
    static const char input[] = "alpha beta gamma";
    const size_t length = strlen(input);
    TbLayoutCtx ctx;
    size_t split;
    size_t i;

    set_uniform_width(TB_FP_ONE);
    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(11)) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, input, length) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);

    for (split = 0; split <= length; ++split) {
        CHECK(init_layout(&ctx, &g_sink_b, TB_FP_FROM_INT(11)) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&ctx, input, split) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&ctx, NULL, 0) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&ctx, input + split, length - split) == TB_LAYOUT_OK);
        CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
        CHECK(sinks_equal(&g_sink_a, &g_sink_b));
    }

    CHECK(init_layout(&ctx, &g_sink_b, TB_FP_FROM_INT(11)) == TB_LAYOUT_OK);
    for (i = 0; i < length; ++i) {
        CHECK(tb_layout_feed(&ctx, input + i, 1) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&ctx, NULL, 0) == TB_LAYOUT_OK);
    }
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(sinks_equal(&g_sink_a, &g_sink_b));
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK); /* Idempotent. */
    CHECK(g_sink_b.line_count == 2);
    CHECK(expect_line(&g_sink_b, 0, "alpha beta", 10, 20));
    CHECK(expect_line(&g_sink_b, 1, "gamma", 5, 34));
    return 1;
}

static int next_output_word(OutputWordCursor *cursor,
                            const char **word,
                            size_t *word_length)
{
    while (cursor->line < cursor->sink->line_count) {
        const TestLine *line = &cursor->sink->lines[cursor->line];
        const char *text = cursor->sink->storage + line->offset;
        size_t start;

        while (cursor->position < line->length &&
               text[cursor->position] == ' ') {
            ++cursor->position;
        }
        if (cursor->position == line->length) {
            ++cursor->line;
            cursor->position = 0;
            continue;
        }

        start = cursor->position;
        while (cursor->position < line->length &&
               text[cursor->position] != ' ') {
            ++cursor->position;
        }
        *word = text + start;
        *word_length = cursor->position - start;
        return 1;
    }
    return 0;
}

static int words_preserved(const char *input, size_t length,
                           const TestSink *sink)
{
    size_t position = 0;
    OutputWordCursor cursor;
    const char *output_word;
    size_t output_length;

    cursor.sink = sink;
    cursor.line = 0;
    cursor.position = 0;

    while (position < length) {
        size_t start;
        while (position < length && input[position] == ' ') {
            ++position;
        }
        if (position == length) {
            break;
        }
        start = position;
        while (position < length && input[position] != ' ') {
            ++position;
        }
        CHECK(next_output_word(&cursor, &output_word, &output_length));
        CHECK(output_length == position - start);
        CHECK(memcmp(output_word, input + start, output_length) == 0);
    }
    CHECK(!next_output_word(&cursor, &output_word, &output_length));
    return 1;
}

static uint32_t test_random(uint32_t *state)
{
    *state = *state * UINT32_C(1664525) + UINT32_C(1013904223);
    return *state;
}

static int test_random_streams_and_chunks(void)
{
    char input[512];
    uint32_t random_state = UINT32_C(0xC001D00D);
    size_t test_case;

    set_uniform_width(TB_FP_ONE);
    for (test_case = 0; test_case < 500; ++test_case) {
        TbLayoutCtx ctx;
        size_t length = 1 + test_random(&random_state) % sizeof(input);
        size_t max_width = 1 + test_random(&random_state) % 64;
        size_t position = 0;
        size_t i;

        for (i = 0; i < length; ++i) {
            uint32_t value = test_random(&random_state);
            if (test_case % 9 != 0 && value % 5 == 0) {
                input[i] = ' ';
            } else {
                input[i] = (char)('a' + value % 26);
            }
        }

        /* Reference: the complete stream in one chunk. */
        CHECK(init_layout(&ctx, &g_sink_a,
                          TB_FP_FROM_INT(max_width)) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&ctx, input, length) == TB_LAYOUT_OK);
        CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
        CHECK(sink_complete(&g_sink_a));

        /* Candidate: identical bytes in unpredictable chunk boundaries. */
        CHECK(init_layout(&ctx, &g_sink_b,
                          TB_FP_FROM_INT(max_width)) == TB_LAYOUT_OK);
        while (position < length) {
            size_t amount = 1 + test_random(&random_state) % 17;
            if (amount > length - position) {
                amount = length - position;
            }
            CHECK(tb_layout_feed(&ctx, input + position, amount) == TB_LAYOUT_OK);
            position += amount;
        }
        CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
        CHECK(sinks_equal(&g_sink_a, &g_sink_b));
        CHECK(words_preserved(input, length, &g_sink_b));

        for (i = 0; i < g_sink_b.line_count; ++i) {
            const TestLine *line = &g_sink_b.lines[i];
            const char *text = g_sink_b.storage + line->offset;
            CHECK(line->length != 0);
            CHECK(text[0] != ' ');
            CHECK(text[line->length - 1] != ' ');
            CHECK(line->width == TB_FP_FROM_INT(line->length));
        }
    }
    return 1;
}

static int test_fixed_capacity_failures_and_guards(void)
{
    struct GuardedContext {
        uint32_t before;
        TbLayoutCtx ctx;
        uint32_t after;
    } guarded;
    char input[1200];
    size_t i;

    guarded.before = GUARD_A;
    guarded.after = GUARD_B;
    set_uniform_width(0);
    memset(input, 'x', 300);
    CHECK(init_layout(&guarded.ctx, &g_sink_a,
                      TB_FP_FROM_INT(10)) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&guarded.ctx, input, 300) == TB_LAYOUT_EWORD);
    CHECK(tb_layout_feed(&guarded.ctx, input, 1) == TB_LAYOUT_EWORD);
    CHECK(tb_layout_finish(&guarded.ctx) == TB_LAYOUT_EWORD);
    CHECK(guarded.before == GUARD_A);
    CHECK(guarded.after == GUARD_B);
    CHECK(sink_complete(&g_sink_a));

    guarded.before = GUARD_A;
    guarded.after = GUARD_B;
    set_uniform_width(TB_FP_ONE);
    for (i = 0; i < sizeof(input); i += 2) {
        input[i] = 'a';
        input[i + 1] = ' ';
    }
    CHECK(init_layout(&guarded.ctx, &g_sink_a,
                      TB_FP_FROM_INT(2000)) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&guarded.ctx, input, sizeof(input)) == TB_LAYOUT_ELINE);
    CHECK(tb_layout_finish(&guarded.ctx) == TB_LAYOUT_ELINE);
    CHECK(guarded.before == GUARD_A);
    CHECK(guarded.after == GUARD_B);
    CHECK(sink_complete(&g_sink_a));

    CHECK(init_layout(&guarded.ctx, &g_sink_a,
                      TB_FP_FROM_INT(10)) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&guarded.ctx, NULL, 1) == TB_LAYOUT_EINVAL);
    CHECK(tb_layout_finish(&guarded.ctx) == TB_LAYOUT_EINVAL);
    CHECK(guarded.before == GUARD_A);
    CHECK(guarded.after == GUARD_B);
    return 1;
}

static int test_fixed_point_saturation(void)
{
    static const char input[] = "aaaa";
    TbLayoutCtx ctx;

    set_uniform_width(0);
    g_widths[(unsigned char)'a'] = INT32_MAX - 1;
    CHECK(init_layout(&ctx, &g_sink_a, TB_FP_ONE) == TB_LAYOUT_OK);
    CHECK(tb_layout_feed(&ctx, input, strlen(input)) == TB_LAYOUT_OK);
    CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
    CHECK(sink_complete(&g_sink_a));
    CHECK(g_sink_a.line_count == 1);
    CHECK(expect_line_bytes(&g_sink_a, 0, input, strlen(input),
                            INT32_MAX, TB_FP_FROM_INT(20)));
    return 1;
}

static int test_paragraph_breaks(void)
{
    static const char input[] = "ab  \n\nabcdef\nxy";
    size_t split;
    set_uniform_width(TB_FP_ONE);
    for (split = 0; split < sizeof(input); ++split) {
        TbLayoutCtx ctx;
        CHECK(init_layout(&ctx, &g_sink_a, TB_FP_FROM_INT(4)) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&ctx, input, split) == TB_LAYOUT_OK);
        CHECK(tb_layout_feed(&ctx, input + split, sizeof(input) - 1 - split) == TB_LAYOUT_OK);
        CHECK(tb_layout_finish(&ctx) == TB_LAYOUT_OK);
        CHECK(sink_complete(&g_sink_a));
        CHECK(g_sink_a.line_count == 4);
        CHECK(expect_line_bytes(&g_sink_a, 0, "ab", 2, TB_FP_FROM_INT(2), TB_FP_FROM_INT(20)));
        CHECK(expect_line_bytes(&g_sink_a, 1, "", 0, 0, TB_FP_FROM_INT(34)));
        CHECK(expect_line_bytes(&g_sink_a, 2, "abcdef", 6, TB_FP_FROM_INT(6), TB_FP_FROM_INT(48)));
        CHECK(expect_line_bytes(&g_sink_a, 3, "xy", 2, TB_FP_FROM_INT(2), TB_FP_FROM_INT(62)));
    }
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
        { "basic wrap and baselines", test_basic_wrap },
        { "exact fit and consecutive spaces", test_exact_fit_and_spaces },
        { "paragraph breaks and long words at LF", test_paragraph_breaks },
        { "4096-byte word across chunks", test_very_long_word_across_chunks },
        { "max_width smaller than one glyph", test_narrower_than_one_glyph },
        { "every two-chunk boundary and byte chunks", test_every_chunk_boundary },
        { "500 random streams/chunkings", test_random_streams_and_chunks },
        { "capacity errors and context guards", test_fixed_capacity_failures_and_guards },
        { "signed fixed-point saturation", test_fixed_point_saturation }
    };
    size_t i;

    for (i = 0; i < sizeof(tests) / sizeof(tests[0]); ++i) {
        if (!tests[i].function()) {
            fprintf(stderr, "FAIL: %s\n", tests[i].name);
            return 1;
        }
        printf("PASS: %s\n", tests[i].name);
    }
    printf("All layout tests passed.\n");
    return 0;
}
