/* Fixed sample and response tests; no script-provided arbitrary request. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "../win32/media_http.h"

#define CHECK(x) do { if (!(x)) { fprintf(log, "line %u failed: %s\n", (unsigned)__LINE__, #x); return 0; } } while (0)

static const char marker[] __attribute__((used)) = "TBDEBUG 1";
static TbMediaHttp io;
static TbMediaFile file;
static uint8_t pool[TB_MEDIA_SESSION_POOL_MIN], init[2048], fragment[128*1024];
static TbMediaQueueItem items[2][128];
static TbFmp4Sample samples[64];
static int cancel, timed;
static DWORD started;

static int cancelled(void *unused)
{
    (void)unused;
    return cancel || (timed && GetTickCount()-started >= 500u);
}

static void drain(TbMediaQueue *queue, uint32_t *hash, uint32_t *packets)
{
    TbMediaQueueView p;
    while (tb_media_queue_peek(queue, &p)) {
        for (uint32_t i = 0; i < p.first_size; ++i) *hash = (*hash^p.first[i])*16777619u;
        for (uint32_t i = 0; i < p.second_size; ++i) *hash = (*hash^p.second[i])*16777619u;
        ++*packets;
        if (!tb_media_queue_consume(queue)) break;
    }
}

static int case_run(FILE *log, const char *base, const char *route, TbMediaHttpResult want, int stage)
{
    TbMediaSource source;
    TbMediaSessionConfig config = {0};
    TbMediaFileBuffers buffers = { init, fragment, samples, sizeof(init), sizeof(fragment), 64 };
    TbMediaFileResult step;
    uint32_t hash[2] = {2166136261u, 2166136261u}, packets[2] = {0, 0};
    unsigned rounds, fragments = 0;
    int recovered = !strcmp(route, "recover");
    int sequential = !strncmp(route, "sequence_", 9) || !strcmp(route, "weak") ||
                     !strcmp(route, "partial_untagged") || !strcmp(route, "unranged");
    int reuse_closed = !strcmp(route, "sequence_reuse_closed");
    unsigned sequential_gets = reuse_closed ? 3u : strcmp(route, "unranged") ? 2u : 1u;
    unsigned sequential_connects = (reuse_closed || !strcmp(route, "sequence_probe_close") ||
                                    !strcmp(route, "sequence_probe_slow")) ? 2u : 1u;
    unsigned failed_gets = (!strcmp(route, "short") || !strcmp(route, "retry_changed")) ? 4u : 3u;
    char url[128];
    sprintf(url, "%s/%s", base, route);
    cancel = timed = 0;
    if (!tb_media_http_open(&io, url, cancelled, NULL, &source)) {
        fprintf(log, "%s: opening stopped with code %d; GETs %u\n", route, io.error, io.gets);
        CHECK(stage == 0 && io.error == want && io.gets == (sequential ? sequential_gets : 1u) && !source.read_at);
        tb_media_http_close(&io);
        return 1;
    }
    CHECK(stage != 0);
    if (sequential) {
        CHECK(!io.etag[0] && io.gets == sequential_gets && io.connects == sequential_connects);
        failed_gets = sequential_gets;
    }
    if (stage == 1) {
        cancel = 1;
        CHECK(tb_media_source_init(&file, &source, &buffers, &config) == TB_MEDIA_FILE_IO_ERROR);
        CHECK(io.gets == 1 && io.error == want && !io.cached);
    } else {
        config.pool = pool; config.pool_bytes = sizeof(pool);
        for (unsigned i = 0; i < 2; ++i) {
            config.track_bytes[i] = (i ? 256u : 768u)*1024u;
            config.track_max_bytes[i] = config.track_bytes[i];
            config.track_max_duration_us[i] = TB_MEDIA_SESSION_HIGH_US;
            config.items[i] = items[i]; config.item_capacity[i] = 128;
        }
        CHECK(tb_media_source_init(&file, &source, &buffers, &config) == TB_MEDIA_FILE_OK);
        for (rounds = 0; rounds < 12; ++rounds) {
            if (stage == 3 && fragments == 4) { started = GetTickCount(); timed = 1; }
            step = tb_media_file_pump(&file, 1);
            if (step != TB_MEDIA_FILE_OK) break;
            ++fragments;
            for (unsigned i = 0; i < 2; ++i) drain(&file.session.queues[i], &hash[i], &packets[i]);
        }
        if (io.error != want || rounds >= 12)
            fprintf(log, "%s: terminal step %d after %u fragments, result %d\n", route, step, fragments, io.error);
        CHECK(rounds < 12 && io.error == want);
        CHECK(io.cached <= sizeof(io.cache));
        if (want == TB_MEDIA_HTTP_OK) {
            CHECK(fragments == 5 && step == TB_MEDIA_FILE_EOF &&
                  io.gets == (sequential ? sequential_gets : recovered ? 5u : 4u));
            CHECK(io.connects == (sequential ? sequential_connects : !strcmp(route, "close") ? 4u : recovered ? 2u : 1u));
            CHECK(packets[0] == 30 && packets[1] == 109 && hash[0] == 0xdfed5da0u && hash[1] == 0xc7b9e1a7u);
        } else {
            CHECK(fragments == (!strcmp(route, "sequence_tail") ? 5u : 4u) &&
                  step == TB_MEDIA_FILE_IO_ERROR && io.gets == failed_gets && !io.cached);
            if (stage == 3) {
                DWORD waited = GetTickCount()-started;
                fprintf(log, "Cancelled during the body read after %lu ms\n", (unsigned long)waited);
                CHECK(waited >= 500u && waited < 2000u);
            }
            CHECK(!file.fragment.count && !file.session.queues[0].item_count && !file.session.queues[1].item_count);
            CHECK(tb_media_file_pump(&file, 1) == step && io.gets == failed_gets);
        }
    }
    fprintf(log, "%s: %u verified fragments, %u GETs / %u connections, result %d\n",
            route, fragments, io.gets, io.connects, io.error);
    tb_media_http_close(&io);
    return 1;
}

static int whole_object_run(FILE *log, const char *base, const char *route, uint32_t size)
{
    TbMediaSource source;
    TbMediaReader reader;
    TbMediaFragment next;
    TbMediaFileResult result;
    TbMediaFileBuffers buffers = { init, fragment, samples, sizeof(init), sizeof(fragment), 64 };
    char url[128];
    unsigned count = 0;
    cancel = timed = 0;
    sprintf(url, "%s/%s", base, route);
    if (!tb_media_http_open(&io, url, cancelled, NULL, &source)) {
        fprintf(log, "%s: failed to open, code %d\n", route, io.error);
        return 0;
    }
    CHECK(!io.etag[0] && !io.connection && io.cached == source.length &&
          source.length == size && io.gets == 1);
    CHECK(tb_media_reader_open(&reader, &source, &buffers) == TB_MEDIA_FILE_OK);
    while ((result = tb_media_reader_pull(&reader, &next)) == TB_MEDIA_FILE_OK)
        CHECK(next.count && ++count <= 5u);
    CHECK(result == TB_MEDIA_FILE_EOF && count == 5u && io.gets == 1 && io.cached == source.length);
    fprintf(log, "%s: %u verified fragments, one complete response without ETag\n", route, count);
    tb_media_http_close(&io);
    return 1;
}

static int test(FILE *log, const char *base)
{
    return whole_object_run(log, base, "whole", 2903u) &&
           whole_object_run(log, base, "whole_window", TB_MEDIA_HTTP_WINDOW) &&
           case_run(log, base, "media", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "close", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "recover", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "retry_changed", TB_MEDIA_HTTP_CHANGED, 2) &&
           case_run(log, base, "ignore", TB_MEDIA_HTTP_RESPONSE, 2) &&
           case_run(log, base, "shift", TB_MEDIA_HTTP_RESPONSE, 2) &&
           case_run(log, base, "changed", TB_MEDIA_HTTP_CHANGED, 2) &&
           case_run(log, base, "resized", TB_MEDIA_HTTP_CHANGED, 2) &&
           case_run(log, base, "precondition", TB_MEDIA_HTTP_CHANGED, 2) &&
           case_run(log, base, "short", TB_MEDIA_HTTP_NETWORK, 2) &&
           case_run(log, base, "interrupted", TB_MEDIA_HTTP_CANCELLED, 3) &&
           case_run(log, base, "partial_untagged", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "unranged", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "sequence_probe_close", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "sequence_probe_slow", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "sequence_reuse_closed", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "sequence_short", TB_MEDIA_HTTP_NETWORK, 2) &&
           case_run(log, base, "sequence_tail", TB_MEDIA_HTTP_NETWORK, 2) &&
           case_run(log, base, "sequence_cancel", TB_MEDIA_HTTP_CANCELLED, 3) &&
           case_run(log, base, "sequence_incomplete", TB_MEDIA_HTTP_RESPONSE, 0) &&
           case_run(log, base, "sequence_unframed", TB_MEDIA_HTTP_RESPONSE, 0) &&
           case_run(log, base, "truncated_whole", TB_MEDIA_HTTP_NETWORK, 0) &&
           case_run(log, base, "missing_validator", TB_MEDIA_HTTP_CHANGED, 2) &&
           case_run(log, base, "weak", TB_MEDIA_HTTP_OK, 2) &&
           case_run(log, base, "encoded", TB_MEDIA_HTTP_RESPONSE, 0) &&
           case_run(log, base, "ambiguous", TB_MEDIA_HTTP_RESPONSE, 0) &&
           case_run(log, base, "redirect", TB_MEDIA_HTTP_RESPONSE, 0) &&
           case_run(log, base, "cancel", TB_MEDIA_HTTP_CANCELLED, 1);
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous, LPSTR command, int show)
{
    FILE *log = stdout;
    char base[80], value[12];
    int guest = 0, ok;
    (void)instance; (void)previous; (void)command; (void)show;
    if (GetPrivateProfileStringA("Debug", "auto_develop", "", value, sizeof(value), ".\\timebridge.ini") &&
        !lstrcmpiA(value, "true")) {
        FILE *script = fopen("test.tbs", "r");
        char line[32];
        const char *volatile token = marker;
        if (!script) return 1;
        ok = fgets(line, sizeof(line), script) && strlen(line) == sizeof(marker) &&
            !memcmp(line, token, sizeof(marker)-1u) && line[sizeof(marker)-1u] == '\n' &&
            fgets(line, sizeof(line), script) && !strcmp(line, "EXIT\n") && fgetc(script) == EOF;
        fclose(script);
        if (!ok || !(log = fopen("OUT/DEBUG.LOG", "w"))) return 1;
        strcpy(base, "http://192.168.64.1:8086");
        guest = 1;
    } else {
        DWORD n = GetEnvironmentVariableA("TB_MEDIA_ORIGIN", base, sizeof(base));
        if (!n || n >= sizeof(base)) return 1;
        net_set_ca_file("cacert.pem"); /* only present for the controlled TLS fixture */
    }
    if (!guest && GetEnvironmentVariableA("TB_MEDIA_EXPECT_CERT_FAILURE", value, sizeof(value)) == 1 &&
        value[0] == '1') {
        TbMediaSource source;
        char url[128];
        sprintf(url, "%s/media", base);
        ok = !tb_media_http_open(&io, url, NULL, NULL, &source) && !source.read_at &&
             io.error == TB_MEDIA_HTTP_CERT && !io.gets;
        if (ok) fputs("TLS certificate mismatch rejected before GET\n", log);
    } else ok = test(log, base);
    tb_media_http_close(&io);
    net_global_cleanup();
    if (guest) {
        if (fclose(log)) ok = 0;
        log = fopen("OUT/RESULT.TXT", "w");
        if (!log) return 1;
        if (fputs(ok ? "status=ok\n" : "status=failed\n", log) == EOF) ok = 0;
        if (fclose(log)) ok = 0;
    }
    return ok ? 0 : 1;
}
