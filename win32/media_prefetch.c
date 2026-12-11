#include "media_prefetch.h"
#include <string.h>

/* Ownership transfer is published with Interlocked operations. Ready/startup
 * fields are read only after observing INIT or later. A fragment is borrowed
 * only in FRAGMENT; the producer touches scratch again only after request. */
enum { OPENING, INIT, READING, FRAGMENT, TERMINAL, FINISHED };

static LONG state_of(volatile LONG *p) { return InterlockedExchangeAdd(p, 0); }
static int stopped(void *p) { return state_of(&((TbMediaPrefetch *)p)->stop) != 0; }

static void publish(TbMediaPrefetch *p, LONG state)
{
    InterlockedExchange(&p->state, state);
    SetEvent(p->ready);
}

static DWORD WINAPI produce(void *ctx)
{
    TbMediaPrefetch *p = ctx;
    TbMediaSource source = {0};
    if (stopped(p) || !p->backend.open(p->backend.ctx, stopped, p, &source))
        p->result = TB_MEDIA_FILE_IO_ERROR;
    else
        p->result = tb_media_reader_open(&p->reader, &source, &p->buffers);
    if (p->result == TB_MEDIA_FILE_OK) {
        publish(p, INIT);
        while (WaitForSingleObject(p->request, INFINITE) == WAIT_OBJECT_0 && !stopped(p)) {
            p->result = tb_media_reader_pull(&p->reader, &p->fragment);
            if (p->result != TB_MEDIA_FILE_OK || stopped(p)) break;
            if (p->fragment.last) {
                publish(p, FRAGMENT);
                p->backend.close(p->backend.ctx);
                return 0;
            }
            publish(p, FRAGMENT);
        }
        if (p->result == TB_MEDIA_FILE_OK) p->result = TB_MEDIA_FILE_IO_ERROR;
    }
    /* The close callback may legitimately need to finish while the consumer
     * continues draining; no state is released until the worker has joined. */
    publish(p, TERMINAL);
    p->backend.close(p->backend.ctx);
    return 0;
}

int tb_media_prefetch_start(TbMediaPrefetch *p, const TbMediaBackend *backend, const TbMediaFileBuffers *buffers)
{
    DWORD thread_id, err;
    if (!p || p->worker || !backend || !backend->open || !backend->close || !buffers) return 0;
    memset(p, 0, sizeof(*p));
    p->backend = *backend;
    p->buffers = *buffers;
    p->request = CreateEventA(NULL, FALSE, FALSE, NULL);
    p->ready = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (p->request && p->ready)
        p->worker = CreateThread(NULL, 0, produce, p, 0, &thread_id);
    if (p->worker) return 1;
    err = GetLastError();
    (void)tb_media_prefetch_close(p, 0);
    SetLastError(err);
    return 0;
}

TbMediaFileResult tb_media_prefetch_info(TbMediaPrefetch *p, const TbFmp4Track **tracks, uint32_t *track_count, uint32_t *size)
{
    LONG state;
    if (!p || !p->worker || !tracks || !track_count || !size) return TB_MEDIA_FILE_INVALID;
    state = state_of(&p->state);
    if (state == OPENING) return TB_MEDIA_FILE_IN_FLIGHT;
    if (state == TERMINAL) return p->result;
    if (state != INIT) return TB_MEDIA_FILE_INVALID; /* once, before first pump */
    *tracks = p->reader.tracks;
    *track_count = p->reader.track_count;
    *size = p->reader.init_size;
    return TB_MEDIA_FILE_OK;
}

TbMediaFileResult tb_media_prefetch_pump(void *ctx, TbMediaSession *session, int playing)
{
    TbMediaPrefetch *p = ctx;
    TbMediaSessionInput input;
    if (!p || !p->worker || !session) return TB_MEDIA_FILE_INVALID;
    switch (state_of(&p->state)) {
    case TERMINAL:
        if (p->result == TB_MEDIA_FILE_EOF) tb_media_session_mark_eof(session);
        return p->result;
    case FRAGMENT: {
        TbMediaFileResult r = tb_media_fragment_commit(session, &p->fragment, playing);
        if (r == TB_MEDIA_FILE_OK) {
            if (p->fragment.last) {
                tb_media_session_mark_eof(session);
                InterlockedExchange(&p->state, FINISHED);
                /* Producer closes after publishing the last physical fragment. */
                return r;
            }
            InterlockedExchange(&p->state, INIT);
        }
        return r;
    }
    case FINISHED: return TB_MEDIA_FILE_EOF;
    case READING: return TB_MEDIA_FILE_IN_FLIGHT;
    case INIT: break;
    default: return TB_MEDIA_FILE_INVALID;
    }
    input = tb_media_session_input(session, playing);
    if (input == TB_MEDIA_INPUT_START_BLOCKED) return TB_MEDIA_FILE_START_BLOCKED;
    if (input != TB_MEDIA_INPUT_READ) return TB_MEDIA_FILE_WAIT;
    InterlockedExchange(&p->state, READING);
    return SetEvent(p->request) ? TB_MEDIA_FILE_IN_FLIGHT : TB_MEDIA_FILE_IO_ERROR;
}

HANDLE tb_media_prefetch_ready(const TbMediaPrefetch *p) { return p ? p->ready : NULL; }

int tb_media_prefetch_close(TbMediaPrefetch *p, DWORD timeout)
{
    if (!p) return 0;
    if (p->worker) {
        InterlockedExchange(&p->stop, 1);
        SetEvent(p->request);
        if (WaitForSingleObject(p->worker, timeout) != WAIT_OBJECT_0) return 0;
        CloseHandle(p->worker);
    }
    if (p->request) CloseHandle(p->request);
    if (p->ready) CloseHandle(p->ready);
    memset(p, 0, sizeof(*p));
    return 1;
}
