#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0400
#define _WIN32_WINNT 0x0400
#include "media_player.h"
#include "wave_audio.h"
#include "../src/media_local.h"
#ifdef TB_NETWORK_VIDEO
#include "media_prefetch.h"
#include "media_http.h"
#endif
#include <commdlg.h>
#ifndef TB_LEGACY_WIN98
#include <process.h>
#endif
#include <stdlib.h>
#if defined(TB_NETWORK_VIDEO) && defined(TB_AUTO_DEBUG)
#include "auto_debug.h"
#include <stdio.h>
#endif
#include <string.h>

#define PLAYER_W 640u
#define PLAYER_H 360u
#define CHROME_H 38u
#define AVC_BYTES (24u*1024u*1024u)
#define FRAME_BYTES (PLAYER_W*PLAYER_H*3u/2u)
#define DIB_BYTES (PLAYER_W*PLAYER_H*4u)
#define AAC_BYTES (64u*1024u)
#define FRAME_MSG (WM_APP+1)
#define STATE_MSG (WM_APP+2)
#define POLL_CLOSE 1u
#define BUTTON_PAUSE 1
#define BUTTON_CLOSE 2
#define PLAYER_CLASS "TimeBridgeLocalVideo"

typedef enum {
    PLAYER_LOADING, PLAYER_PLAYING, PLAYER_PAUSED, PLAYER_FINISHED, PLAYER_NO_SOUND,
    PLAYER_BAD_FILE, PLAYER_LIMIT, PLAYER_OUTPUT, PLAYER_CLOSING, PLAYER_RESETTING,
    PLAYER_NET_OPEN, PLAYER_NET_PLAY, PLAYER_NET_BUFFER, PLAYER_NET_ERROR
} PlayerStatus;

typedef struct {
    HDC dc;
    HBITMAP dib;
    HGDIOBJ old;
    uint32_t *bits;
} VideoSurface;

typedef union {
    uint64_t align;
    struct { void *raw; size_t size; } block;
} VideoBlock;

typedef struct {
    uint8_t pool[TB_MEDIA_SESSION_POOL_MIN], init[TB_MEDIA_FILE_INIT_MAX];
    uint8_t fragment[TB_MEDIA_FILE_FRAGMENT_MAX], packet[TB_AVC_PACKET_MAX];
    uint8_t yuv[FRAME_BYTES], wrap[TB_AAC_PACKET_MAX], faad[AAC_BYTES+15u];
    TbFmp4Sample samples[TB_FMP4_SAMPLE_LIMIT];
    TbMediaQueueItem items[2][512];
    TbLocalMedia media;
    TbWaveAudio wave;
    TbVideoPlan plan;
    size_t avc_live, faad_used;
} Playback;

typedef struct {
    HWND window, browser;
    HANDLE worker, wake;
    CRITICAL_SECTION frames;
    VideoSurface surface[2];
    /* Worker draws only to 1-front. UI reads front under frames, flushes GDI
     * before releasing the lock. No codec, disk, or waveOut work under it. */
    unsigned front, frame_w, frame_h;
    LONG frame_pending, status, stop, want_pause;
    int browser_close, closing, disabled_owner, pressed;
#ifdef TB_NETWORK_VIDEO
    char path[TB_ADDRESS_LIMIT+1];
    void (*give_network_back)(void);
#ifdef TB_AUTO_DEBUG
    DWORD debug_started;
    int debug_painted;
#endif
#else
    char path[MAX_PATH];
#endif
    Playback *work;
} Player;

/* One session even through failed waveOut teardown; only its worker can use
 * the FAAD callbacks. The stock reader never links these symbols. */
static Player *player;
static Playback *aac_owner;

void *tb_faad_probe_alloc(size_t size)
{
    Playback *w = aac_owner;
    size_t at;
    uintptr_t base;
    if (!w || !size) return NULL;
    at = (w->faad_used + 15u) & ~(size_t)15u;
    if (at > AAC_BYTES || size > AAC_BYTES-at) return NULL;
    base = ((uintptr_t)w->faad + 15u) & ~(uintptr_t)15u;
    w->faad_used = at + size;
    return (void *)(base+at);
}
void tb_faad_probe_free(void *p) { (void)p; /* session arena, released in one piece */ }

static void *allocate_avc(void *ctx, int32_t alignment, int32_t size)
{
    Playback *w = ctx;
    size_t align, bytes;
    void *raw;
    VideoBlock *header;
    uintptr_t next;
    if (alignment <= 0 || alignment > 4096 || (alignment & (alignment-1)) ||
        size <= 0 || (uint32_t)size > AVC_BYTES) return NULL;
    align = (size_t)alignment;
    if (align < sizeof(VideoBlock)) align = sizeof(VideoBlock);
    bytes = (size_t)size + sizeof(VideoBlock) + align - 1u;
    if (bytes > AVC_BYTES-w->avc_live || !(raw = malloc(bytes))) return NULL;
    next = ((uintptr_t)raw + sizeof(VideoBlock) + align - 1u) & ~(uintptr_t)(align-1u);
    header = (VideoBlock *)next-1;
    header->block.raw = raw;
    header->block.size = bytes;
    w->avc_live += bytes;
    return (void *)next;
}
static void release_avc(void *ctx, void *p)
{
    Playback *w = ctx;
    if (p) {
        VideoBlock *h = (VideoBlock *)p-1;
        w->avc_live -= h->block.size;
        free(h->block.raw);
    }
}

int tb_avc_version_snprintf(char *buf, size_t cap, const char *format, ...)
{
    static const char msg[] = "Ittiam H264VDEC 05.00";
    (void)format;
    if (cap) {
        size_t len = sizeof(msg)-1 < cap-1 ? sizeof(msg)-1 : cap-1;
        memcpy(buf, msg, len);
        buf[len] = 0;
    }
    return sizeof(msg)-1;
}

static LONG load(volatile LONG *value) { return InterlockedExchangeAdd(value, 0); }
static void state(Player *p, PlayerStatus status)
{
    if (load(&p->status) != (LONG)status &&
        InterlockedExchange(&p->status, status) != (LONG)status)
        PostMessageA(p->window, STATE_MSG, 0, 0);
}

static int sound_available(void *ctx)
{
    (void)ctx;
    return waveOutGetNumDevs() != 0;
}

static int sound_open(void *ctx, uint32_t rate, unsigned channels)
{
    Player *p = ctx;
    return tb_wave_open(&p->work->wave, rate, channels) == MMSYSERR_NOERROR;
}
static int sound_close(void *ctx) { return tb_wave_close(&((Player *)ctx)->work->wave) == MMSYSERR_NOERROR; }
static int sound_pause(void *ctx, int paused)
{
    return tb_wave_set_paused(&((Player *)ctx)->work->wave, paused) == MMSYSERR_NOERROR;
}
static int16_t *sound_acquire(void *ctx) { return tb_wave_acquire(&((Player *)ctx)->work->wave); }
static int sound_commit(void *ctx, unsigned frames)
{
    return tb_wave_commit(&((Player *)ctx)->work->wave, frames) == MMSYSERR_NOERROR;
}
static unsigned sound_pending(void *ctx) { return tb_wave_pending(&((Player *)ctx)->work->wave); }
static int sound_position(void *ctx, uint64_t *frames, unsigned *pending)
{
    *pending = sound_pending(ctx);
    return tb_wave_position(&((Player *)ctx)->work->wave, frames) == MMSYSERR_NOERROR;
}
static int present(void *ctx, const TbAvcFrame *frame, const TbVideoInterval *pts, uint64_t clock)
{
    Player *p = ctx;
    Playback *w = p->work;
    unsigned back = p->front ^ 1u; /* only the worker changes front */
    (void)pts; (void)clock;
    if (load(&p->stop)) return 1;
    if (!w->plan.width) {
        if (frame->width > PLAYER_W || frame->height > PLAYER_H ||
            !tb_video_plan(&w->plan, frame->width, frame->height, 0, 0, frame->width,
             frame->height, frame->width, frame->height, TB_VIDEO_601_LIMITED)) return 0;
    }
    if (frame->width != w->plan.width || frame->height != w->plan.height ||
        !tb_video_bgra(&w->plan, frame->planes, p->surface[back].bits, PLAYER_W*4u, DIB_BYTES)) return 0;
    EnterCriticalSection(&p->frames);
    p->front = back;
    p->frame_w = frame->width;
    p->frame_h = frame->height;
    LeaveCriticalSection(&p->frames);
    if (!InterlockedExchange(&p->frame_pending, 1) && !PostMessageA(p->window, FRAME_MSG, 0, 0))
        InterlockedExchange(&p->frame_pending, 0);
    return 1;
}

static void setup_memory(Playback *w, TbLocalMemory *m)
{
    unsigned i;
    memset(m, 0, sizeof(*m));
    m->file.init = w->init; m->file.init_capacity = sizeof(w->init);
    m->file.fragment = w->fragment; m->file.fragment_capacity = sizeof(w->fragment);
    m->file.samples = w->samples; m->file.sample_capacity = TB_FMP4_SAMPLE_LIMIT;
    m->queues.pool = w->pool; m->queues.pool_bytes = sizeof(w->pool);
    for (i = 0; i < 2; ++i) {
        m->queues.items[i] = w->items[i]; m->queues.item_capacity[i] = 512;
        m->queues.track_bytes[i] = (i ? 256u : 768u)*1024u;
        m->queues.track_max_bytes[i] = m->queues.track_bytes[i];
        m->queues.track_max_duration_us[i] = TB_MEDIA_SESSION_HIGH_US;
    }
    m->avc.packet = w->packet; m->avc.packet_capacity = sizeof(w->packet);
    m->avc.picture = w->yuv; m->avc.picture_capacity = sizeof(w->yuv);
    m->avc.context = w; m->avc.allocate = allocate_avc; m->avc.release = release_avc;
    m->aac_wrap = w->wrap; m->aac_wrap_capacity = sizeof(w->wrap);
}

#ifdef TB_NETWORK_VIDEO
typedef struct {
    TbMediaPrefetch reader;
    TbMediaHttp http;
    const char *url;
} NetworkInput;

static int open_network(void *ctx, int (*cancel)(void *), void *user, TbMediaSource *out)
{
    NetworkInput *n = ctx;
    return tb_media_http_open(&n->http, n->url, cancel, user, out);
}

static void close_network(void *ctx)
{
    NetworkInput *network = ctx;
#ifdef TB_AUTO_DEBUG
    if(tb_debug_enabled()){
        char text[112];
        snprintf(text,sizeof(text),"VIDEO HTTP result=%d gets=%u connects=%u total=%lu cached=%lu",
                 network->http.error, network->http.gets, network->http.connects,
                 (unsigned long)network->http.length, (unsigned long)network->http.cached);
        tb_debug_event(text);
    }
#endif
    tb_media_http_close(&network->http);
}

static TbLocalResult start_network(Player *p, NetworkInput *n, const TbLocalMemory *memory,
                                   const TbLocalOutput *sink)
{
    const TbMediaBackend backend = {n, open_network, close_network};
    const TbFmp4Track *tracks;
    TbMediaFileResult result;
    uint32_t track_count, init_size;
    HANDLE wait[2];
    n->url = p->path;
    if (!tb_media_prefetch_start(&n->reader, &backend, &memory->file)) return TB_LOCAL_INPUT;
    wait[0] = p->wake; wait[1] = tb_media_prefetch_ready(&n->reader);
    while (!load(&p->stop)) {
        result = tb_media_prefetch_info(&n->reader, &tracks, &track_count, &init_size);
        if (result == TB_MEDIA_FILE_OK) {
#ifdef TB_AUTO_DEBUG
            if (tb_debug_enabled()) {
                char text[100];
                snprintf(text, sizeof(text), "VIDEO init elapsed=%lu ms tracks=%lu bytes=%lu",
                         (unsigned long)(GetTickCount()-p->debug_started),
                         (unsigned long)track_count, (unsigned long)init_size);
                tb_debug_event(text);
            }
#endif
            return tb_local_open_async(&p->work->media, memory, sink, tracks, track_count, init_size,
                                        tb_media_prefetch_pump, &n->reader);
        }
        if (result != TB_MEDIA_FILE_IN_FLIGHT) {
#ifdef TB_AUTO_DEBUG
            if(tb_debug_enabled()){
                char text[72];
                snprintf(text,sizeof(text),"VIDEO demux open result=%d",result);
                tb_debug_event(text);
            }
#endif
            break;
        }
        if (WaitForMultipleObjects(2, wait, FALSE, INFINITE) == WAIT_FAILED) break;
    }
    return TB_LOCAL_INPUT;
}
#endif

static PlayerStatus play(Player *p, FILE *f
#ifdef TB_NETWORK_VIDEO
                         , NetworkInput *network
#endif
                         )
{
    Playback *w = p->work;
    TbLocalMemory memory;
    TbLocalOutput sink = {p, sound_open, sound_close, sound_pause, sound_acquire, sound_commit,
                         sound_pending, sound_position, present, sound_available};
    TbLocalResult rc;
    uint64_t now = 0;
    DWORD tick = GetTickCount();
    int paused = 0;
    setup_memory(w, &memory);
#ifdef TB_NETWORK_VIDEO
    HANDLE wait[2] = {p->wake, NULL};
    if (network) {
        rc = start_network(p, network, &memory, &sink);
        wait[1] = tb_media_prefetch_ready(&network->reader);
    } else
#endif
        rc = tb_local_open(&w->media, f, &memory, &sink);
    if (rc == TB_LOCAL_WAIT && (w->media.avc.width > PLAYER_W || w->media.avc.height > PLAYER_H))
        return PLAYER_LIMIT;
    while (rc >= TB_LOCAL_WAIT && rc < TB_LOCAL_DONE && !load(&p->stop)) {
        DWORD t = GetTickCount();
        int want = load(&p->want_pause) != 0;
        now += (uint64_t)(DWORD)(t-tick)*1000u;
        tick = t;
        if (want != paused) {
            rc = tb_local_pause(&w->media, want, now);
            if (rc < 0) break;
            paused = want;
        }
        if (paused) {
            state(p, PLAYER_PAUSED);
            WaitForSingleObject(p->wake, INFINITE);
        } else {
            rc = tb_local_step(&w->media, now);
            if (rc < 0 || rc == TB_LOCAL_DONE) break;
#ifdef TB_NETWORK_VIDEO
            if (network)
                state(p, w->media.buffering ? PLAYER_NET_BUFFER :
                         w->media.started ? PLAYER_NET_PLAY : PLAYER_NET_OPEN);
            else
#endif
                state(p, w->media.started ? PLAYER_PLAYING : PLAYER_LOADING);
            /* Progress steps can catch up immediately. Once a future frame
             * is held or the tail only needs time, wait without busy polling. */
            if (rc == TB_LOCAL_WAIT || w->media.video_done) {
#ifdef TB_NETWORK_VIDEO
                if (network) WaitForMultipleObjects(2, wait, FALSE, 10);
                else
#endif
                    WaitForSingleObject(p->wake, 10);
            }
        }
    }
#if defined(TB_NETWORK_VIDEO) && defined(TB_AUTO_DEBUG)
    if (network && tb_debug_enabled()) {
        char text[108];
        snprintf(text,sizeof(text),"VIDEO playback result=%d submitted=%lu shown=%lu dropped=%lu",
                 rc, (unsigned long)w->media.stats.video_submitted,
                 (unsigned long)w->media.stats.shown, (unsigned long)w->media.stats.dropped);
        tb_debug_event(text);
    }
#endif
    if (rc == TB_LOCAL_DONE) return PLAYER_FINISHED;
    if (rc == TB_LOCAL_NO_SOUND) return PLAYER_NO_SOUND;
    if (rc == TB_LOCAL_DEVICE) return PLAYER_OUTPUT;
#ifdef TB_NETWORK_VIDEO
    if (network) return PLAYER_NET_ERROR;
#endif
    return PLAYER_BAD_FILE;
}

#ifdef TB_LEGACY_WIN98
static DWORD WINAPI run_player(void *ctx)
#else
static unsigned __stdcall run_player(void *ctx)
#endif
{
    Player *p = ctx;
#ifdef TB_NETWORK_VIDEO
    int remote = p->give_network_back != NULL;
#else
    int remote = 0;
#endif
    FILE *f = remote ? NULL : fopen(p->path, "rb");
    PlayerStatus result = PLAYER_BAD_FILE;
    if (f || remote) {
        if (!load(&p->stop)) {
            p->work = calloc(1, sizeof(*p->work));
            if (!p->work) result = PLAYER_LIMIT;
            else {
                aac_owner = p->work;
#ifdef TB_NETWORK_VIDEO
                NetworkInput *n = remote ? calloc(1, sizeof(*n)) : NULL;
                result = remote && !n ? PLAYER_LIMIT : play(p, f, n);
                /* Signal network cancellation before waiting on the device.
                 * Preserve borrowed work memory until both owners return it. */
                if (n) (void)tb_media_prefetch_close(&n->reader, 0);
#else
                result = play(p, f);
#endif
                /* A driver can hold PCM after reset fails. Keep its backing
                 * allocation until unprepare + close really succeed. */
                while (!tb_local_close(&p->work->media)) {
                    state(p, PLAYER_RESETTING);
                    Sleep(100);
                }
#ifdef TB_NETWORK_VIDEO
                if (n) {
                    while (!tb_media_prefetch_close(&n->reader, 100)) {}
                    free(n);
                }
#endif
                aac_owner = NULL;
                free(p->work);
                p->work = NULL;
            }
        }
        if (f) fclose(f);
    }
    state(p, load(&p->stop) ? PLAYER_CLOSING : result);
    return 0;
}

static void free_surface(VideoSurface *s)
{
    if (s->old && s->old != HGDI_ERROR) SelectObject(s->dc, s->old);
    if (s->dib) DeleteObject(s->dib);
    if (s->dc) DeleteDC(s->dc);
}
static int make_surface(VideoSurface *s)
{
    BITMAPINFO bmi;
    void *bits = NULL;
    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = PLAYER_W; bmi.bmiHeader.biHeight = -(LONG)PLAYER_H;
    bmi.bmiHeader.biPlanes = 1; bmi.bmiHeader.biBitCount = 32;
    s->dc = CreateCompatibleDC(NULL);
    if (!s->dc) return 0;
    s->dib = CreateDIBSection(s->dc, &bmi, DIB_RGB_COLORS, &bits, NULL, 0);
    if (!s->dib || !bits) return 0;
    s->bits = bits;
    s->old = SelectObject(s->dc, s->dib);
    return s->old && s->old != HGDI_ERROR;
}

static RECT button_bounds(int button)
{
    RECT r = { (LONG)PLAYER_W-164, (LONG)PLAYER_H+5,
               (LONG)PLAYER_W-84, (LONG)(PLAYER_H+CHROME_H)-5 };
    if (button == BUTTON_CLOSE) { r.left += 82; r.right += 76; }
    return r;
}
static int button_hit(LPARAM lparam)
{
    POINT p = {(short)LOWORD(lparam), (short)HIWORD(lparam)};
    RECT r = button_bounds(BUTTON_PAUSE);
    if (PtInRect(&r, p)) return BUTTON_PAUSE;
    r = button_bounds(BUTTON_CLOSE);
    return PtInRect(&r, p) ? BUTTON_CLOSE : 0;
}
static void dirty_chrome(Player *p)
{
    RECT r = {0, PLAYER_H, PLAYER_W, PLAYER_H+CHROME_H};
    InvalidateRect(p->window, &r, FALSE);
}
static RECT frame_bounds(Player *p)
{
    RECT r = {(LONG)(PLAYER_W-p->frame_w)/2, (LONG)(PLAYER_H-p->frame_h)/2, 0, 0};
    r.right = r.left + p->frame_w; r.bottom = r.top + p->frame_h;
    return r;
}
static const char *const labels[] = {
        "Opening local video...", "Playing local video", "Paused", "Playback finished",
        "No waveOut audio device. Video was not started.", "Unsupported or unreadable media file.",
        "Video exceeds this build's size or memory limit.", "Audio or video output failed.",
        "Closing...", "Waiting for the audio device to return its buffers...",
        "Opening network video...", "Playing network video", "Buffering network video...",
        "Network video unavailable or unsupported."
};

static int can_pause(PlayerStatus status)
{
    return status == PLAYER_LOADING || status == PLAYER_PLAYING || status == PLAYER_PAUSED ||
           status == PLAYER_NET_OPEN || status == PLAYER_NET_PLAY || status == PLAYER_NET_BUFFER;
}

static void draw_player_client(Player *p, HDC dc, const RECT *dirty, int painting)
{
    PlayerStatus status = (PlayerStatus)load(&p->status);
    if (p->closing && status != PLAYER_RESETTING) status = PLAYER_CLOSING;
    if (dirty->top < (LONG)PLAYER_H) {
        RECT area = {0, 0, PLAYER_W, PLAYER_H};
        RECT r;
        if (painting) InterlockedExchange(&p->frame_pending, 0);
        EnterCriticalSection(&p->frames);
        r = frame_bounds(p);
        if (p->frame_w) {
            int saved = SaveDC(dc);
            if (saved) {
                ExcludeClipRect(dc, r.left, r.top, r.right, r.bottom);
                FillRect(dc, &area, (HBRUSH)GetStockObject(BLACK_BRUSH));
                RestoreDC(dc, saved);
            } else FillRect(dc, &area, (HBRUSH)GetStockObject(BLACK_BRUSH));
            BOOL copied = BitBlt(dc, r.left, r.top, r.right-r.left, r.bottom-r.top,
                                 p->surface[p->front].dc, 0, 0, SRCCOPY);
#if defined(TB_NETWORK_VIDEO) && defined(TB_AUTO_DEBUG)
            if (copied && painting && !p->debug_painted && p->give_network_back && tb_debug_enabled()) {
                char text[72];
                p->debug_painted = 1;
                snprintf(text, sizeof(text), "VIDEO first-paint elapsed=%lu ms",
                         (unsigned long)(GetTickCount()-p->debug_started));
                tb_debug_event(text);
            }
#else
            (void)copied;
#endif
            GdiFlush();
        } else FillRect(dc, &area, (HBRUSH)GetStockObject(BLACK_BRUSH));
        LeaveCriticalSection(&p->frames);
    }
    if (dirty->bottom > (LONG)PLAYER_H) {
        int i;
        RECT r = {0, PLAYER_H, PLAYER_W, PLAYER_H+CHROME_H};
        FillRect(dc, &r, GetSysColorBrush(COLOR_BTNFACE));
        SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, GetSysColor(COLOR_BTNTEXT));
        r.left = 8; r.right = (LONG)PLAYER_W-169;
        DrawTextA(dc, labels[status], -1, &r, DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX|DT_END_ELLIPSIS);
        for (i = BUTTON_PAUSE; i <= BUTTON_CLOSE; ++i) {
            int disabled = p->closing || (i == BUTTON_PAUSE && !can_pause(status));
            r = button_bounds(i);
            DrawFrameControl(dc, &r, DFC_BUTTON, DFCS_BUTTONPUSH |
                             (disabled ? DFCS_INACTIVE : 0) | (i == p->pressed ? DFCS_PUSHED : 0));
            SetTextColor(dc, GetSysColor(disabled ? COLOR_GRAYTEXT : COLOR_BTNTEXT));
            DrawTextA(dc, i == BUTTON_CLOSE ? "Close" : status == PLAYER_PAUSED ? "Resume" : "Pause",
                      -1, &r, DT_CENTER|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        }
    }
}

static void draw_player(Player *p)
{
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(p->window, &ps);
    draw_player_client(p, dc, &ps.rcPaint, 1);
    EndPaint(p->window, &ps);
}

static void toggle_pause(Player *p)
{
    if (!p->closing && can_pause((PlayerStatus)load(&p->status))) {
        InterlockedExchange(&p->want_pause, !load(&p->want_pause));
        SetEvent(p->wake);
    }
}

static void finish_close(Player *p)
{
    if (!p->worker || WaitForSingleObject(p->worker, 0) == WAIT_OBJECT_0) {
        HWND owner = p->browser;
        int close_browser = p->browser_close;
        /* Re-enable before destroying the popup so activation returns to its owner. */
        if (p->disabled_owner) EnableWindow(owner, TRUE);
        DestroyWindow(p->window);
        if (close_browser) PostMessageA(owner, WM_CLOSE, 0, 0);
    }
}
static void request_close(Player *p)
{
    if (!p->closing) {
        p->closing = 1;
        InterlockedExchange(&p->stop, 1);
        SetEvent(p->wake);
        dirty_chrome(p);
    }
    finish_close(p);
}

#if defined(TB_AUTO_DEBUG) && defined(TB_NETWORK_VIDEO)
HWND tb_player_debug_window(HWND browser)
{
    return player && player->browser == browser ? player->window : NULL;
}

int tb_player_debug_draw(HWND popup, HDC target, const RECT *client)
{
    if (!player || player->window != popup) return 0;
    draw_player_client(player, target, client, 0);
    return 1;
}

int tb_player_debug_wait(HWND browser, const char *name)
{
    int open = tb_player_debug_window(browser) != NULL;
    PlayerStatus status;
    if (!strcmp(name, "VIDEO_CLOSED")) return !open && IsWindowEnabled(browser);
    if (!open || player->closing) return -1;
    status = (PlayerStatus)load(&player->status);
    if (status == PLAYER_NET_ERROR || status == PLAYER_NO_SOUND || status == PLAYER_LIMIT ||
        status == PLAYER_OUTPUT || status == PLAYER_BAD_FILE) return -1;
    if (!strcmp(name, "VIDEO_FINISHED")) return status == PLAYER_FINISHED;
    if (status == PLAYER_FINISHED) return -1;
    if (!strcmp(name, "VIDEO_PLAYING")) return status == PLAYER_NET_PLAY;
    if (!strcmp(name, "VIDEO_BUFFERING")) return status == PLAYER_NET_BUFFER;
    if (!strcmp(name, "VIDEO_PAUSED")) return status == PLAYER_PAUSED;
    return -1;
}

int tb_player_debug_control(HWND browser, const char *name)
{
    if (!tb_player_debug_window(browser) || player->closing) return -1;
    if (!strcmp(name, "CLOSE")) {
        request_close(player);
        return 1;
    }
    PlayerStatus status = (PlayerStatus)load(&player->status);
    if (!can_pause(status)) return -1;
    InterlockedExchange(&player->want_pause, !strcmp(name, "PAUSE"));
    SetEvent(player->wake);
    return 1;
}
#endif

static LRESULT CALLBACK player_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    Player *p = (Player *)(LONG_PTR)GetWindowLongA(hwnd, GWL_USERDATA);
    if (msg == WM_NCCREATE) {
        p = ((CREATESTRUCTA *)lp)->lpCreateParams;
        p->window = hwnd;
        SetWindowLongA(hwnd, GWL_USERDATA, (LONG)(LONG_PTR)p);
    }
    if (!p) return DefWindowProcA(hwnd, msg, wp, lp);
    switch (msg) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: draw_player(p); return 0;
#ifdef TB_PLAYER_TEST_CAPTURE
    case WM_PRINTCLIENT: {
        RECT client;
        if (!wp || !GetClientRect(hwnd, &client)) return 0;
        draw_player_client(p, (HDC)wp, &client, 0);
        return 1;
    }
#endif
    case FRAME_MSG: {
        RECT r;
        EnterCriticalSection(&p->frames);
        r = frame_bounds(p);
        LeaveCriticalSection(&p->frames);
        if (!InvalidateRect(hwnd, &r, FALSE)) InterlockedExchange(&p->frame_pending, 0);
        return 0;
    }
    case STATE_MSG: {
        char title[112] = "TimeBridge - ";
        PlayerStatus n = (PlayerStatus)load(&p->status);
        if (!p->closing && n == PLAYER_NO_SOUND &&
            SendMessageA(p->browser, WM_COMMAND, TB_PLAYER_NO_AUDIO, 0)) {
            request_close(p);
            return 0;
        }
        if (p->closing && n != PLAYER_RESETTING) n = PLAYER_CLOSING;
        strcat(title, labels[n]);
        SetWindowTextA(hwnd, title);
        dirty_chrome(p);
        return 0;
    }
    case WM_LBUTTONDOWN:
        if (!p->closing && (p->pressed = button_hit(lp)) != 0) {
            SetCapture(hwnd);
            dirty_chrome(p);
        }
        return 0;
    case WM_LBUTTONUP:
        if (p->pressed) {
            int hit = p->pressed == button_hit(lp) ? p->pressed : 0;
            p->pressed = 0;
            ReleaseCapture();
            dirty_chrome(p);
            if (hit == BUTTON_CLOSE) request_close(p);
            else if (hit == BUTTON_PAUSE) toggle_pause(p);
        }
        return 0;
    case WM_CAPTURECHANGED: p->pressed = 0; dirty_chrome(p); return 0;
    case WM_KEYDOWN:
        if (wp == VK_ESCAPE || (wp == 'W' && GetKeyState(VK_CONTROL) < 0)) request_close(p);
        else if (wp == VK_SPACE && !(lp & (1L<<30))) toggle_pause(p);
        else break;
        return 0;
    case WM_SYSKEYDOWN:
        if (wp == VK_LEFT && (lp & (1L<<29))) { request_close(p); return 0; }
        break;
    case WM_CLOSE: request_close(p); return 0;
    case WM_TIMER:
        if (wp == POLL_CLOSE && p->closing) finish_close(p);
        return 0;
    case WM_NCDESTROY:
        p->window = NULL;
        SetWindowLongA(hwnd, GWL_USERDATA, 0);
        if (p == player) {
            player = NULL;
#ifdef TB_NETWORK_VIDEO
            if (p->give_network_back) p->give_network_back();
#endif
            if (p->worker) CloseHandle(p->worker);
            CloseHandle(p->wake);
            free_surface(&p->surface[1]); free_surface(&p->surface[0]);
            DeleteCriticalSection(&p->frames);
            free(p);
        }
        break;
    default: break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

static int open_player(HWND owner, const char *path
#ifdef TB_NETWORK_VIDEO
                       , void (*give_network_back)(void)
#endif
                       )
{
    static ATOM registered;
    WNDCLASSA wc;
    Player *p;
    HWND hwnd;
    RECT box = {0, 0, PLAYER_W, PLAYER_H+CHROME_H};
    DWORD style = WS_CAPTION|WS_SYSMENU;
    if (player || !path || !path[0] || !IsWindowEnabled(owner) ||
#ifdef TB_NETWORK_VIDEO
        strlen(path) >= (give_network_back ? sizeof(p->path) : MAX_PATH)) return 0;
#else
        strlen(path) >= MAX_PATH) return 0;
#endif
    if (!registered) {
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc = player_proc;
        wc.hInstance = GetModuleHandleA(NULL);
        wc.hCursor = LoadCursorA(NULL, IDC_ARROW);
        wc.lpszClassName = PLAYER_CLASS;
        registered = RegisterClassA(&wc);
        if (!registered) return 0;
    }
    p = calloc(1, sizeof(*p));
    if (!p) return 0;
    InitializeCriticalSection(&p->frames);
    p->browser = owner;
#ifdef TB_NETWORK_VIDEO
    p->give_network_back = give_network_back;
#ifdef TB_AUTO_DEBUG
    p->debug_started = GetTickCount();
#endif
    if (give_network_back) p->status = PLAYER_NET_OPEN;
#endif
    memcpy(p->path, path, strlen(path)+1u);
    p->wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (!p->wake || !make_surface(&p->surface[0]) || !make_surface(&p->surface[1])) goto failed;
    if (!AdjustWindowRect(&box, style, FALSE)) goto failed;
    hwnd = CreateWindowExA(0, PLAYER_CLASS,
#ifdef TB_NETWORK_VIDEO
        give_network_back ? "TimeBridge - Network video" :
#endif
        "TimeBridge - Local video", style,
        20, 20, box.right-box.left, box.bottom-box.top, owner, NULL, GetModuleHandleA(NULL), p);
    if (!hwnd) goto failed;
    if (!SetTimer(hwnd, POLL_CLOSE, 100, NULL)) { DestroyWindow(hwnd); goto failed; }
    player = p;
    p->disabled_owner = 1;
    EnableWindow(owner, FALSE);
    ShowWindow(hwnd, SW_SHOW);
#ifdef TB_LEGACY_WIN98
    {
        DWORD id;
        p->worker = CreateThread(NULL, 0, run_player, p, 0, &id);
    }
#else
    p->worker = (HANDLE)_beginthreadex(NULL, 0, run_player, p, 0, NULL);
#endif
    if (!p->worker) state(p, PLAYER_LIMIT);
    return 1;
failed:
    free_surface(&p->surface[1]); free_surface(&p->surface[0]);
    if (p->wake) CloseHandle(p->wake);
    DeleteCriticalSection(&p->frames);
    free(p);
    return 0;
}

int tb_player_open(HWND owner, const char *path)
{
#ifdef TB_NETWORK_VIDEO
    return open_player(owner, path, NULL);
#else
    return open_player(owner, path);
#endif
}

#ifdef TB_NETWORK_VIDEO
int tb_player_open_url(HWND owner, const char *url, void (*give_network_back)(void))
{
    return give_network_back && tb_web_url(url) && open_player(owner, url, give_network_back);
}
#endif

/* Use the classic dialog (hook without OFN_EXPLORER). The shell-style
 * chooser cost an extra retained GDI object per open/cancel on our host. */
static UINT_PTR CALLBACK classic_picker(HWND dlg, UINT msg, WPARAM wp, LPARAM lp)
{
    (void)dlg; (void)msg; (void)wp; (void)lp;
    return 0;
}

void tb_player_choose(HWND owner)
{
    OPENFILENAMEA picker;
    char path[MAX_PATH] = {0};
    memset(&picker, 0, sizeof(picker));
    picker.lStructSize = OPENFILENAME_SIZE_VERSION_400A;
    picker.hwndOwner = owner;
    picker.lpstrFilter = "Local fragmented MP4 (*.mp4;*.m4v)\0*.mp4;*.m4v\0All files\0*.*\0";
    picker.lpstrFile = path; picker.nMaxFile = sizeof(path);
    picker.lpstrTitle = "Open local video";
    picker.lpfnHook = classic_picker;
    picker.Flags = OFN_FILEMUSTEXIST|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_HIDEREADONLY|OFN_ENABLEHOOK;
    if (GetOpenFileNameA(&picker)) {
        if (!tb_player_open(owner, path))
            MessageBoxA(owner, "Could not open the local player.", "TimeBridge", MB_OK|MB_ICONERROR);
    }
}

int tb_player_defer_browser_close(HWND browser)
{
    Player *p = player;
    if (!p || p->browser != browser) return 0;
    p->browser_close = 1;
    request_close(p);
    return 1;
}
