#include <stdio.h>
#include <string.h>

#include "../demo/font8x8.h"
#include "../src/band_cache.h"
#include "../src/prefetch.h"
#include "../src/render_layout.h"

#define TEST_WIDTH 64
#define TEST_BAND_HEIGHT 32
#define TEST_BAND_COUNT 16
#define TEST_HEIGHT (TEST_BAND_HEIGHT * TEST_BAND_COUNT)
#define TEST_BAND_PIXELS (TEST_WIDTH * TEST_BAND_HEIGHT)

static uint32_t g_band_pixels[TEST_BAND_PIXELS * TEST_BAND_COUNT];
static uint32_t g_small_pixels[TEST_BAND_PIXELS * 4];
static uint32_t g_reference[TEST_WIDTH * TEST_HEIGHT];
static uint32_t g_actual[TEST_WIDTH * TEST_HEIGHT];
static TbFixed g_widths[256];

static const char g_text[] =
    "aaaa bbbb cccc dddd eeee ffff gggg hhhh "
    "iiii jjjj kkkk llll mmmm nnnn oooo pppp";

typedef struct TestFeed {
    const char *text;
    size_t length;
    size_t position;
    size_t chunk;
    size_t cancel_after;
} TestFeed;

#define CHECK(c) do { if (!(c)) { \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); return 1; \
} } while (0)

static int test_feed(TbPrefetch *job, TbLayoutCtx *layout)
{
    TestFeed *feed = (TestFeed *)job->user;
    while (feed->position < feed->length) {
        size_t amount = feed->length - feed->position;
        int result;
        if (amount > feed->chunk) {
            amount = feed->chunk;
        }
        result = tb_layout_feed(layout, feed->text + feed->position, amount);
        if (result != 0) {
            return result;
        }
        feed->position += amount;
        job->units_done = (uint32_t)feed->position;
        if (feed->cancel_after != 0 &&
            feed->position >= feed->cancel_after) {
            tb_prefetch_request_cancel(job);
            return 0;
        }
    }
    return 0;
}

static void initialize_cache(TbBandCache *cache, uint32_t *pixels,
                             uint32_t band_count)
{
    int result = tb_band_cache_init(cache, pixels, TEST_WIDTH,
                                    TEST_BAND_HEIGHT, band_count);
    if (result != 1) {
        printf("cache init failed: %d\n", result);
    }
}

static int make_reference(size_t chunk)
{
    TbLayoutCtx layout;
    TbRenderTarget target;
    TestFeed feed;
    TbPrefetch dummy;
    size_t i;
    int result;

    for (i = 0; i < TEST_WIDTH * TEST_HEIGHT; ++i) {
        g_reference[i] = 0xFFF0F0F0U;
    }
    feed.text = g_text;
    feed.length = sizeof(g_text) - 1U;
    feed.position = 0;
    feed.chunk = chunk;
    feed.cancel_after = 0;
    memset(&dummy, 0, sizeof(dummy));
    dummy.user = &feed;
    target.layout = &layout;
    target.canvas = g_reference;
    target.stride = TEST_WIDTH;
    target.error = TB_RENDER_OK;
    result = tb_layout_init(&layout, TB_FP_FROM_INT(56), TB_FP_FROM_INT(32),
                            TB_FP_FROM_INT(32), g_widths,
                            tb_render_target_write, &target);
    CHECK(result == 0);
    result = test_feed(&dummy, &layout);
    CHECK(result == 0);
    CHECK(tb_layout_finish(&layout) == 0);
    CHECK(target.error == TB_RENDER_OK);
    return 0;
}

static int compare_cache(TbBandCache *cache)
{
    size_t i;
    CHECK(tb_band_cache_copy_rows(cache, g_actual, 0, TEST_HEIGHT) == 1);
    for (i = 0; i < TEST_WIDTH * TEST_HEIGHT; ++i) {
        if (g_actual[i] != g_reference[i]) {
            printf("pixel mismatch at %lu: got %08lX expected %08lX\n",
                   (unsigned long)i, (unsigned long)g_actual[i],
                   (unsigned long)g_reference[i]);
            return 1;
        }
    }
    return 0;
}

static int run_sync_case(TbBandCache *cache, size_t chunk)
{
    TbPrefetch job;
    TestFeed feed;
    int result;

    feed.text = g_text;
    feed.length = sizeof(g_text) - 1U;
    feed.position = 0;
    feed.chunk = chunk;
    feed.cancel_after = 0;
    result = tb_prefetch_init(&job, cache, g_widths, TB_FP_FROM_INT(56),
                              TB_FP_FROM_INT(32), TB_FP_FROM_INT(32),
                              test_feed, &feed, (uint32_t)feed.length);
    CHECK(result == TB_PREFETCH_OK);
    CHECK(tb_prefetch_run(&job) == TB_PREFETCH_OK);
    CHECK(job.status == TB_PREFETCH_DONE);
    CHECK(job.frontier_band == TEST_BAND_COUNT);
    CHECK(job.document_height == TEST_HEIGHT);
    CHECK(tb_prefetch_permille(&job) == 1000);
    CHECK(compare_cache(cache) == 0);
    return 0;
}

static int test_progress_ratio(void)
{
    static const struct {
        uint32_t done;
        uint32_t total;
        uint32_t expected;
    } cases[] = {
        { 1000U, 1500U, 666U },
        { 1998U, 1999U, 999U },
        { 1000U, 1001U, 999U },
        { 2U, 3U, 666U },
        { 2147483647U, 4294967295U, 499U },
        { 4294967294U, 4294967295U, 999U }
    };
    TbPrefetch job;
    size_t i;
    memset(&job, 0, sizeof(job));
    job.status = TB_PREFETCH_RUNNING;
    for (i = 0; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        uint32_t actual;
        job.units_done = cases[i].done;
        job.total_units = cases[i].total;
        actual = tb_prefetch_permille(&job);
        if (actual != cases[i].expected) {
            printf("ratio case %lu: got %lu expected %lu\n",
                   (unsigned long)i, (unsigned long)actual,
                   (unsigned long)cases[i].expected);
        }
        CHECK(actual == cases[i].expected);
    }
    job.units_done = job.total_units;
    CHECK(tb_prefetch_permille(&job) == 999);
    return 0;
}

static int test_cancel(TbBandCache *cache)
{
    TbPrefetch job;
    TestFeed feed;
    feed.text = g_text;
    feed.length = sizeof(g_text) - 1U;
    feed.position = 0;
    feed.chunk = 1;
    feed.cancel_after = 9;
    CHECK(tb_prefetch_init(&job, cache, g_widths, TB_FP_FROM_INT(56),
                           TB_FP_FROM_INT(32), TB_FP_FROM_INT(32),
                           test_feed, &feed, (uint32_t)feed.length) == 0);
    CHECK(tb_prefetch_run(&job) == TB_PREFETCH_ECANCELLED);
    CHECK(job.status == TB_PREFETCH_CANCELLED);
    CHECK(job.frontier_band < TEST_BAND_COUNT);
    CHECK(tb_prefetch_permille(&job) <= 999);
    return 0;
}

static int test_full_ring(void)
{
    TbBandCache cache;
    TbPrefetch job;
    TestFeed feed;
    initialize_cache(&cache, g_small_pixels, 4);
    feed.text = g_text;
    feed.length = sizeof(g_text) - 1U;
    feed.position = 0;
    feed.chunk = 3;
    feed.cancel_after = 0;
    CHECK(tb_prefetch_init(&job, &cache, g_widths, TB_FP_FROM_INT(56),
                           TB_FP_FROM_INT(32), TB_FP_FROM_INT(32),
                           test_feed, &feed, (uint32_t)feed.length) == 0);
    CHECK(tb_prefetch_run(&job) == TB_PREFETCH_ECACHE);
    CHECK(job.status == TB_PREFETCH_ERROR);
    CHECK(job.frontier_band <= 4);
    return 0;
}

#ifdef _WIN32
static int test_thread(TbBandCache *cache)
{
    TbPrefetch job;
    TestFeed feed;
    feed.text = g_text;
    feed.length = sizeof(g_text) - 1U;
    feed.position = 0;
    feed.chunk = 2;
    feed.cancel_after = 0;
    CHECK(tb_prefetch_init(&job, cache, g_widths, TB_FP_FROM_INT(56),
                           TB_FP_FROM_INT(32), TB_FP_FROM_INT(32),
                           test_feed, &feed, (uint32_t)feed.length) == 0);
    CHECK(tb_prefetch_start(&job) == TB_PREFETCH_OK);
    CHECK(tb_prefetch_wait(&job, 5000) == 1);
    CHECK(job.status == TB_PREFETCH_DONE);
    CHECK(compare_cache(cache) == 0);
    return 0;
}
#endif

int main(void)
{
    TbBandCache cache;
    int i;
    for (i = 0; i < 256; ++i) {
        g_widths[i] = TB_FP_FROM_INT(DEMO_FONT_ADVANCE);
    }
    CHECK(make_reference(7) == 0);

    initialize_cache(&cache, g_band_pixels, TEST_BAND_COUNT);
    CHECK(run_sync_case(&cache, 7) == 0);
    initialize_cache(&cache, g_band_pixels, TEST_BAND_COUNT);
    CHECK(run_sync_case(&cache, 1) == 0);
    CHECK(test_progress_ratio() == 0);
    initialize_cache(&cache, g_band_pixels, TEST_BAND_COUNT);
    CHECK(test_cancel(&cache) == 0);
    CHECK(test_full_ring() == 0);
#ifdef _WIN32
    initialize_cache(&cache, g_band_pixels, TEST_BAND_COUNT);
    CHECK(test_thread(&cache) == 0);
#endif
    printf("prefetch: synchronous bands, chunking, cancellation, full ring");
#ifdef _WIN32
    printf(", Win32 worker");
#endif
    printf(" all passed\n");
    return 0;
}
