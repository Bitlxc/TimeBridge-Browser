/* Bounded fMP4 HTTP source, independent of page/CSS caches. */
#include "media_http.h"
#include "http_wire.h"
#ifdef TB_AUTO_DEBUG
#include "auto_debug.h"
#endif
#if defined(TB_MEDIA_TEST_CA) && (defined(TB_TEST_NETWORK_AV) || defined(TB_AUTO_DEBUG))
#include TB_MEDIA_TEST_CA
#else
#include "../tls-code/src/cacert_data.h"
#endif
#include <stdio.h>

#define MEDIA_REQUEST_MS 8000u
#define MEDIA_IDLE_MS 3000u
#define MEDIA_PROBE_DRAIN_MS 1200u
#define MEDIA_FULL_REQUIRED UINT32_MAX

#ifdef TB_AUTO_DEBUG
static void media_trace(const TbMediaHttp *m, DWORD started, int full,
                        const char *phase, unsigned value)
{
    if (!m->length && tb_debug_enabled()) {
        char text[110];
        snprintf(text, sizeof(text), "VIDEO open %s phase=%s elapsed=%lu ms value=%u",
                 full ? "full" : "probe", phase, (unsigned long)(GetTickCount()-started), value);
        tb_debug_event(text);
    }
}
#else
#define media_trace(m, started, full, phase, value) ((void)0)
#endif

static int media_decimal(const char **ptr, uint32_t *out)
{
    const char *s = *ptr;
    uint32_t n = 0;
    if (*s < '0' || *s > '9') return 0;
    do {
        unsigned digit = (unsigned)(*s++ - '0');
        if (n > (INT32_MAX - digit) / 10u) return 0;
        n = n * 10u + digit;
    } while (*s >= '0' && *s <= '9');
    *ptr = s;
    *out = n;
    return 1;
}

static int media_etag(const char *tag)
{
    size_t n = strlen(tag);
    if (n < 2 || n >= sizeof(((TbMediaHttp *)0)->etag) || tag[0] != '"' || tag[n-1] != '"') return 0;
    for (size_t i = 1; i+1 < n; ++i) {
        unsigned char c = (unsigned char)tag[i];
        if (c < 0x21 || c > 0x7e || c == '"') return 0;
    }
    return 1;
}

static int media_drop(TbMediaHttp *m, TbMediaHttpResult why)
{
    if (m->connection) net_close(m->connection);
    m->connection = NULL;
    m->cached = 0;
    m->error = why;
    return 0;
}

static TbMediaHttpResult media_net_error(net_err e)
{
    if (e == NET_E_CANCELLED) return TB_MEDIA_HTTP_CANCELLED;
    if (e == NET_E_CERT) return TB_MEDIA_HTTP_CERT;
    return TB_MEDIA_HTTP_NETWORK;
}

static uint32_t transport_drop(TbMediaHttp *m, net_err error, net_err *failure)
{
    *failure = error;
    return media_drop(m, media_net_error(error));
}

static net_err media_receive(net_conn *conn, uint8_t *dst, size_t capacity,
                             size_t *got, DWORD started, DWORD budget)
{
    DWORD elapsed = GetTickCount()-started, wait;
    if (elapsed >= budget) return NET_E_TIMEOUT;
    wait = budget-elapsed;
    if (wait > MEDIA_IDLE_MS) wait = MEDIA_IDLE_MS;
    net_err error = net_read(conn, dst, capacity, got, wait);
    return error == NET_OK && !*got ? NET_E_CLOSED : error;
}

static net_err media_receive_exact(net_conn *conn, uint8_t *dst, size_t size,
                                   DWORD started, DWORD budget)
{
    while (size) {
        size_t got;
        net_err error = media_receive(conn, dst, size, &got, started, budget);
        if (error != NET_OK) return error;
        dst += got;
        size -= got;
    }
    return NET_OK;
}

/* Range responses are consumed in full. For a framed complete object larger
 * than the window, keep only the prefix already read with the headers. */
static uint32_t media_response(TbMediaHttp *m, uint32_t start, uint32_t bytes,
                               uint8_t *dst, DWORD started, net_err *failure, int full)
{
    Reader r;
    net_err e;
    char line[2048], tag[sizeof(m->etag)] = "";
    char request[TB_ADDRESS_LIMIT + 640], end_text[16] = "";
    uint32_t first = 0, last = 0, total = 0, length = 0, want = start+bytes-1u;
    unsigned count = 0, seen = 0;
    DWORD elapsed;
    int v11, whole, sequential, close = 0;
    enum { RANGE = 1, LENGTH = 2, ETAG = 4, CONNECTION = 8, CODING = 16 };

    if (m->cancel && m->cancel(m->context)) return media_drop(m, TB_MEDIA_HTTP_CANCELLED);
    net_set_cancel_check(m->cancel, m->context);
    if (m->connection && !net_is_alive(m->connection)) {
        net_close(m->connection);
        m->connection = NULL;
    }
    memset(&r, 0, sizeof(r));
    r.start = started; r.deadline_ms = MEDIA_REQUEST_MS; r.read_idle = MEDIA_IDLE_MS;
    elapsed = GetTickCount()-started;
    if (elapsed >= MEDIA_REQUEST_MS) return media_drop(m, TB_MEDIA_HTTP_NETWORK);
    if (!m->connection) {
        DWORD wait = MEDIA_REQUEST_MS-elapsed;
        m->connection = m->url.tls ? net_connect_tls(m->url.host, m->url.port, wait, &e) :
                                     net_connect_tcp(m->url.host, m->url.port, wait, &e);
        media_trace(m, started, full, "connect", e);
        if (!m->connection) return media_drop(m, media_net_error(e));
        ++m->connects;
    }
    r.conn = m->connection;
    if (!full) sprintf(end_text, "%lu", (unsigned long)want);
    sprintf(request, "GET %s HTTP/1.1\r\nHost: %s\r\nUser-Agent: TimeBridge/1\r\n"
            "Accept: video/mp4, application/octet-stream\r\nAccept-Encoding: identity\r\n"
            "Connection: keep-alive\r\nRange: bytes=%lu-%s\r\n%s%s%s\r\n",
            m->url.path, m->url.authority, (unsigned long)start, end_text,
            m->length ? "If-Match: " : "", m->etag, m->length ? "\r\n" : "");
    elapsed = GetTickCount()-r.start;
    if (elapsed >= r.deadline_ms) return media_drop(m, TB_MEDIA_HTTP_NETWORK);
    e = net_write_deadline(r.conn, request, strlen(request), r.deadline_ms-elapsed);
    ++m->gets;
    media_trace(m, started, full, "request", e);
    if (e != NET_OK) return transport_drop(m, e, failure);
    if (!read_line(&r, line, sizeof(line))) goto header_error;
    v11 = !strncmp(line, "HTTP/1.1 ", 9);
    if (!v11 && strncmp(line, "HTTP/1.0 ", 9)) goto invalid;
    if (!strncmp(line+9, "412", 3) && (!line[12] || line[12] == ' '))
        return media_drop(m, TB_MEDIA_HTTP_CHANGED);
    whole = !strncmp(line+9, "200", 3);
    if ((!whole && strncmp(line+9, "206", 3)) || (line[12] && line[12] != ' ')) goto invalid;
    if (whole && (start || m->length)) goto invalid;
    for (;;) {
        char *value, *end;
        const char *s;
        if (!read_line(&r, line, sizeof(line))) goto header_error;
        if (!line[0]) break;
        if (++count > 64u || line[0] == ' ' || line[0] == '\t' || !(value = strchr(line, ':'))) goto invalid;
        *value++ = 0;
        if (!line[0]) goto invalid;
        for (const char *p = line; *p; ++p) {
            unsigned char c = (unsigned char)*p;
            if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                  (c >= '0' && c <= '9') || strchr("!#$%&'*+-.^_`|~", c))) goto invalid;
        }
        value += strspn(value, " \t");
        end = value + strlen(value);
        while (end > value && (end[-1] == ' ' || end[-1] == '\t')) *--end = 0;
        s = value;
        if (!_stricmp(line, "Content-Range")) {
            if ((seen & RANGE) || _strnicmp(s, "bytes ", 6)) goto invalid;
            s += 6;
            if (!media_decimal(&s, &first) || *s++ != '-' || !media_decimal(&s, &last) ||
                *s++ != '/' || !media_decimal(&s, &total) || *s) goto invalid;
            seen |= RANGE;
        } else if (!_stricmp(line, "Content-Length")) {
            if ((seen & LENGTH) || !media_decimal(&s, &length) || *s) goto invalid;
            seen |= LENGTH;
        } else if (!_stricmp(line, "ETag")) {
            if (seen & ETAG) goto invalid;
            if (s[0] == 'W' && s[1] == '/') {
                if (!media_etag(s+2)) goto invalid;
            } else {
                if (!media_etag(s)) goto invalid;
                strcpy(tag, s);
            }
            seen |= ETAG;
        } else if (!_stricmp(line, "Transfer-Encoding")) goto invalid;
        else if (!_stricmp(line, "Content-Encoding")) {
            if ((seen & CODING) || _stricmp(s, "identity")) goto invalid;
            seen |= CODING;
        } else if (!_stricmp(line, "Connection")) {
            if ((seen & CONNECTION) || _stricmp(s, "keep-alive")) close = 1;
            seen |= CONNECTION;
        }
    }
    if (!(seen & LENGTH) || !length || r.end-r.pos > length) goto invalid;
    if (whole) {
        if (seen & RANGE) goto invalid;
        total = length;
    } else if (!(seen & RANGE) || first != start || !total || first >= total ||
               last != (full || want >= total ? total-1u : want) || length != last-first+1u) goto invalid;
    media_trace(m, started, full, "headers", length);
    if (m->length && (!tag[0] || total != m->length || strcmp(m->etag, tag)))
        return media_drop(m, TB_MEDIA_HTTP_CHANGED);
    if (!full && !whole && !tag[0] && length != total) {
        /* Retire the probe without publishing its bytes. A fully drained
         * persistent HTTP/1.1 response saves a second handshake. Limit work
         * spent on the discarded body so slow sources can still reconnect. */
        if (v11 && !close) {
            size_t pending = length-(r.end-r.pos);
            DWORD drain_start = GetTickCount();
            DWORD age = drain_start-started;
            DWORD budget = age < MEDIA_REQUEST_MS ? (MEDIA_REQUEST_MS-age)/2u : 0;
            if (budget > MEDIA_PROBE_DRAIN_MS) budget = MEDIA_PROBE_DRAIN_MS;
            e = media_receive_exact(r.conn, dst, pending, drain_start, budget);
            media_trace(m, started, full, "discard-body", e);
            if (e == NET_OK) return MEDIA_FULL_REQUIRED;
            if (e == NET_E_CANCELLED) return media_drop(m, TB_MEDIA_HTTP_CANCELLED);
        }
        media_drop(m, TB_MEDIA_HTTP_OK);
        return MEDIA_FULL_REQUIRED;
    }
    sequential = whole || full;
    if (!sequential && length > bytes) goto invalid;
    {
        size_t n = r.end-r.pos;
        if (n > bytes) goto invalid;
        if (n) memcpy(dst, r.buf+r.pos, n);
        if (sequential && length > bytes) {
            media_trace(m, started, full, "stream-prefix", (unsigned)n);
            m->length = total;
            return (uint32_t)n;
        }
        e = media_receive_exact(r.conn, dst+n, length-n, started, MEDIA_REQUEST_MS);
        media_trace(m, started, full, "body", e);
        if (e != NET_OK) return transport_drop(m, e, failure);
    }
    if (close || !v11 || !tag[0] || sequential) { net_close(m->connection); m->connection = NULL; }
    m->length = total;
    if (!sequential) strcpy(m->etag, tag);
    return length;
header_error:
    media_trace(m, started, full, "header-read-error", r.error);
    if (r.error != NET_OK) {
        if (full && r.received) return media_drop(m, media_net_error(r.error));
        return transport_drop(m, r.error, failure);
    }
invalid:
    media_trace(m, started, full, "invalid-response", 0);
    return media_drop(m, TB_MEDIA_HTTP_RESPONSE);
}

static uint32_t media_range(TbMediaHttp *m, uint32_t start, uint32_t bytes, uint8_t *dst)
{
    DWORD started = GetTickCount();
    net_err failure = NET_OK;
    uint32_t count = media_response(m, start, bytes, dst, started, &failure, 0);
    /* Retry a dropped connection once for an established object. The new
     * request repeats the exact range and If-Match under the original
     * deadline. Partial bytes in dst remain private until the retry succeeds. */
    if (!count && m->length && (failure == NET_E_CLOSED || failure == NET_E_IO) &&
        GetTickCount()-started < MEDIA_REQUEST_MS) {
        m->error = TB_MEDIA_HTTP_OK;
        count = media_response(m, start, bytes, dst, started, &failure, 0);
    }
    return count;
}

static int media_http_read(void *context, uint32_t at, uint8_t *dst, uint32_t bytes)
{
    TbMediaHttp *m = context;
    if (m->error != TB_MEDIA_HTTP_OK || !dst || !bytes || bytes > TB_MEDIA_FILE_FRAGMENT_MAX ||
        at > m->length || bytes > m->length-at) return 0;
    if (m->cancel && m->cancel(m->context)) return media_drop(m, TB_MEDIA_HTTP_CANCELLED);
    while (bytes) {
        uint32_t n;
        if (at >= m->first && at-m->first < m->cached) {
            uint32_t i = at-m->first;
            n = m->cached-i;
            if (n > bytes) n = bytes;
            memcpy(dst, m->cache+i, n);
            dst += n; at += n; bytes -= n;
        } else if (!m->etag[0]) {
            return media_drop(m, TB_MEDIA_HTTP_RESPONSE);
        } else if (bytes >= sizeof(m->cache)) {
            return media_range(m, at, bytes, dst) == bytes;
        } else {
            /* Start exactly where needed, never read skipped padding just
             * to reach a box. The window serves all following small reads. */
            m->first = at;
            m->cached = media_range(m, at, sizeof(m->cache), m->cache);
            if (!m->cached) return 0;
        }
    }
    return 1;
}

/* Forward-only source with bounded read-ahead. Large media boxes go
 * directly to the existing demux buffers. Skips use only the same window. */
static int media_sequential_read(void *context, uint32_t at, uint8_t *dst, uint32_t bytes)
{
    TbMediaHttp *m = context;
    DWORD started = GetTickCount();
    if (m->error != TB_MEDIA_HTTP_OK || !m->connection || !dst || !bytes ||
        bytes > TB_MEDIA_FILE_FRAGMENT_MAX || at > m->length || bytes > m->length-at) return 0;
    if (m->cancel && m->cancel(m->context)) return media_drop(m, TB_MEDIA_HTTP_CANCELLED);
    if (at < m->first || at > m->first+m->cached+TB_MEDIA_FILE_FRAGMENT_MAX)
        return media_drop(m, TB_MEDIA_HTTP_RESPONSE);
    while (bytes) {
        uint32_t offset = at-m->first;
        if (offset < m->cached) {
            uint32_t n = m->cached-offset;
            if (n > bytes) n = bytes;
            memcpy(dst, m->cache+offset, n);
            dst += n; at += n; bytes -= n;
        } else {
            size_t got, capacity;
            net_err error;
            m->first += m->cached;
            m->cached = 0;
            if (at == m->first && bytes >= sizeof(m->cache)) {
                error = media_receive_exact(m->connection, dst, bytes, started, MEDIA_REQUEST_MS);
                if (error != NET_OK) return media_drop(m, media_net_error(error));
                m->first += bytes;
                return 1;
            }
            capacity = m->length-m->first;
            if (capacity > sizeof(m->cache)) capacity = sizeof(m->cache);
            error = media_receive(m->connection, m->cache, capacity, &got, started, MEDIA_REQUEST_MS);
            if (error != NET_OK) return media_drop(m, media_net_error(error));
            m->cached = (uint32_t)got;
        }
    }
    return 1;
}

static int media_sequential_finish(void *context)
{
    TbMediaHttp *m = context;
    uint8_t byte;
    return m->first+m->cached == m->length || media_sequential_read(m, m->length-1u, &byte, 1);
}

int tb_media_http_open(TbMediaHttp *m, const char *url, int (*cancel)(void *), void *ctx, TbMediaSource *out)
{
    if (!m || m->connection || m->length || !out) return 0;
    memset(out, 0, sizeof(*out));
    memset(m, 0, sizeof(*m));
    if (!url || !parse_url(url, &m->url)) return media_drop(m, TB_MEDIA_HTTP_URL);
    m->cancel = cancel;
    m->context = ctx;
    net_set_ca_pem(CA_PEM, CA_PEM_LEN);
    DWORD started = GetTickCount();
    net_err failure = NET_OK;
    uint32_t n = media_response(m, 0, sizeof(m->cache), m->cache, started, &failure, 0);
    if (n == MEDIA_FULL_REQUIRED) {
        unsigned connects = m->connects;
        int reusable = m->connection != NULL;
        n = media_response(m, 0, sizeof(m->cache), m->cache, started, &failure, 1);
        if (!m->length && reusable && m->connects == connects &&
            (failure == NET_E_CLOSED || failure == NET_E_IO) && GetTickCount()-started < MEDIA_REQUEST_MS) {
            /* A persistent peer can close between the probe and the next
             * request. Retry only before consuming any bytes of the new response. */
            media_trace(m, started, 1, "reconnect", failure);
            m->error = TB_MEDIA_HTTP_OK;
            n = media_response(m, 0, sizeof(m->cache), m->cache, started, &failure, 1);
        }
    }
    if (!m->length) return 0;
    m->cached = n;
    out->ctx = m;
    out->length = m->length;
    if (!m->etag[0] && m->connection) {
        out->read_at = media_sequential_read;
        out->finish = media_sequential_finish;
    } else out->read_at = media_http_read;
    return 1;
}

void tb_media_http_close(TbMediaHttp *m)
{
    if (m) {
        media_drop(m, m->error);
        m->length = 0;
        net_set_cancel_check(NULL, NULL);
    }
}
