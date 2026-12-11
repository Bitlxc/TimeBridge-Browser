#define WIN32_LEAN_AND_MEAN
#ifndef WINVER
#define WINVER 0x0400
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0400
#endif
#ifndef _WIN32_WINDOWS
#define _WIN32_WINDOWS 0x0400
#endif
#include <windows.h>
#ifndef TB_LEGACY_WIN98
#include <process.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#ifdef TB_LOCAL_VIDEO
#include "media_player.h"
#endif
#include "../demo/reading_font.h"
#ifdef TB_WIN32_PREVIEW
#include "../demo/bmp_writer.h"
#endif
#include "../src/document.h"
#ifdef TB_USE_MMX
#include "../src/pixel_x86.h"
#endif
#include "../src/progress_bar.h"
#include "geometric_ui.h"
#include "ui_font/aa_text.h"
#include "folio.h"
#include "web.h"
#include "package.h"
#define TB_PACKAGE_LINK_BASE 64
#include "web_view.h"
#ifdef TB_AUTO_DEBUG
#include "search_panel.h"
#endif
#include "web_scroll.h"
#ifdef TB_AUTO_DEBUG
#include "auto_debug.h"
static int g_debug_web_ready;
static int g_debug_result;
#endif

#ifdef TB_WIN98_DIAGNOSTIC
void tb_win98_trace(const char *stage);
void tb_win98_failure(const char *stage, DWORD error);
#define TB_TRACE(stage) tb_win98_trace(stage)
#define TB_FAILURE(stage) tb_win98_failure(stage, GetLastError())
#else
#define TB_TRACE(stage) ((void)0)
#define TB_FAILURE(stage) ((void)0)
#endif

#ifndef WM_MOUSEWHEEL
#define WM_MOUSEWHEEL 0x020A
#endif
#ifndef WHEEL_DELTA
#define WHEEL_DELTA 120
#endif

#define TB_WIDTH TB_UI_WIDTH
#define TB_HEIGHT TB_UI_HEIGHT
#define TB_BAND_HEIGHT 256
#define TB_BANDS 8
#define TB_VIEW_HEIGHT (TB_UI_STATUS_Y - TB_UI_BODY_Y)
#define TB_TIMER 1
#define TB_HOVER_TIMER 2
#define TB_RAM_TIMER 8
#define TB_READY (WM_APP + 1)

typedef struct TbDibSurface {
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ old_bitmap;
    uint32_t *pixels;
} TbDibSurface;

/* App state and cache access lease are guarded by lock. The cache has one
 * writer, and UI reads are allowed only when writing == 0 under the lock. */
typedef struct TbWorker {
    CRITICAL_SECTION lock;
    HANDLE wake;
    HANDLE thread;
    HWND window;
    volatile uint32_t cancel;
    int initialized;
    int requested;
    int target;
    int writing;
    int active_target;
    int indexed_height;
    int finished;
    int error;
    uint32_t units;
} TbWorker;

#include "reading_article.inc"
#ifdef TB_WIN32_SMOKE_TEST
#define TB_FIXTURE_REPEATS 40
int tb_test_isobmff(void);
int tb_test_fmp4_demux(void);
static char g_source[sizeof(reading_article) + TB_FIXTURE_REPEATS * sizeof(scroll_fixture)];
static size_t g_source_length;
#else
static const char *const g_source = reading_article;
static const size_t g_source_length = sizeof(reading_article) - 1u;
#endif
static TbDibSurface g_view;
static TbDibSurface g_menu;
static TbDibSurface g_address_strip;
static int g_address_composing;
static const RECT g_menu_rect = {TB_UI_MENU_X, TB_UI_MENU_Y,
    TB_UI_MENU_X + TB_UI_MENU_W, TB_UI_MENU_Y + TB_UI_MENU_H};
static int g_menu_open;
static TbMenuItem g_menu_hot = TB_MENU_NONE;
static TbMenuItem g_menu_pressed = TB_MENU_NONE;
/* Pixel cache is CPU-only; it requires no GDI objects. */
static uint32_t g_pixels[TB_WIDTH * TB_BAND_HEIGHT * TB_BANDS];
static TbBandCache g_bands;
static TbDocument g_document;
static TbLineRecord g_lines[1024];
static TbLayoutCheckpoint g_checkpoints[128];
static TbFixed g_widths[256];
static TbWorker g_worker;
static int g_status_percent;
static int g_status_ready;
static int g_status_failed;
static int g_timer_running;
static int g_ram_load=-1;
static int g_layout_percent=-1;
static uint32_t g_layout_eta=TB_ETA_UNKNOWN;
static int g_splash_visible = 1;
static DWORD g_splash_start;
static TbEtaState g_splash_eta;
static uint32_t g_splash_permille;
static uint32_t g_splash_remaining = TB_ETA_UNKNOWN;
#ifdef TB_WIN32_SMOKE_TEST
static int g_ui_font_registered;
#endif
static int g_showing;
static int g_scroll_y;
static int g_folio_y = -1;
static int g_desired_y;
static int g_wheel_remainder;
static TbBrowser g_browser;
static TbPage g_visible_page = TB_PAGE_READING;
static HWND g_edit;
static HBRUSH g_edit_brush;
static WNDPROC g_edit_proc;
static int g_editing;
static int g_hot;
static int g_pressed;
static const char *g_notice;
static const char *g_last_notice;


static void dib_destroy(TbDibSurface *surface)
{
    if (surface->dc != NULL && surface->old_bitmap != NULL) {
        SelectObject(surface->dc, surface->old_bitmap);
    }
    if (surface->bitmap != NULL) {
        DeleteObject(surface->bitmap);
    }
    if (surface->dc != NULL) {
        DeleteDC(surface->dc);
    }
}

static int dib_create(TbDibSurface *surface, HDC reference, int width, int height)
{
    BITMAPINFO bmi;
    void *bits = NULL;
    size_t i;
    const uint32_t background = tb_ui_background();

    memset(&bmi, 0, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = width;
    bmi.bmiHeader.biHeight = -height;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    surface->dc = CreateCompatibleDC(reference);
    if (surface->dc == NULL) {
        return 0;
    }
    surface->bitmap = CreateDIBSection(reference, &bmi, DIB_RGB_COLORS,
                                       &bits, NULL, 0);
    if (surface->bitmap == NULL || bits == NULL) {
        return 0;
    }
    surface->old_bitmap = SelectObject(surface->dc, surface->bitmap);
    if (surface->old_bitmap == NULL || surface->old_bitmap == HGDI_ERROR) {
        surface->old_bitmap = NULL;
        return 0;
    }
    surface->pixels = (uint32_t *)bits;
    for (i = 0; i < (size_t)width * height; ++i) {
        surface->pixels[i] = background;
    }
    return 1;
}

static int max_scroll(int height)
{
    height += TB_UI_ARTICLE_FOOT;
    return height > TB_VIEW_HEIGHT ? height - TB_VIEW_HEIGHT : 0;
}

#ifdef TB_LEGACY_WIN98
static DWORD WINAPI document_worker(void *arg)
#else
static unsigned __stdcall document_worker(void *arg)
#endif
{
    TbWorker *worker = (TbWorker *)arg;
    int reported_operation = 0;
    TB_TRACE("worker entered");
    while (worker->cancel == 0) {
        int request;
        int target;
        int result;
        int was_finished = g_document.finished;

        EnterCriticalSection(&worker->lock);
        request = worker->requested;
        target = worker->target;
        if (request) {
            worker->requested = 0;
            worker->writing = 1;
            worker->active_target = target;
        }
        LeaveCriticalSection(&worker->lock);

        if (request) {
            result = tb_document_ensure_range(&g_document, (uint32_t)target,
                                              TB_VIEW_HEIGHT, NULL, 0);
        } else if (!was_finished) {
            result = tb_document_step(&g_document, 256);
        } else {
            if (WaitForSingleObject(worker->wake, INFINITE) != WAIT_OBJECT_0) {
                result = TB_DOCUMENT_ECACHE;
            } else {
                continue;
            }
        }

        if (result != 0) {
            TB_TRACE("worker operation failed");
        } else if (!reported_operation) {
            TB_TRACE("worker operation OK");
            reported_operation = 1;
        }
        EnterCriticalSection(&worker->lock);
        worker->writing = 0;
        worker->units = (uint32_t)g_document.position;
        worker->indexed_height = (int)g_document.indexed_height;
        worker->finished = g_document.finished;
        worker->error = result;
        LeaveCriticalSection(&worker->lock);
        if (request || (!was_finished && g_document.finished) || result != 0) {
            PostMessageA(worker->window, TB_READY, 0, 0);
        }
        if (result != 0) {
            break;
        }
    }
    return 0;
}

static void stop_worker(void)
{
    if (g_worker.thread != NULL) {
        InterlockedExchange((volatile LONG *)&g_worker.cancel, 1);
        SetEvent(g_worker.wake);
        WaitForSingleObject(g_worker.thread, INFINITE);
        CloseHandle(g_worker.thread);
        g_worker.thread = NULL;
    }
    if (g_worker.wake != NULL) {
        CloseHandle(g_worker.wake);
        g_worker.wake = NULL;
    }
    if (g_worker.initialized) {
        DeleteCriticalSection(&g_worker.lock);
        g_worker.initialized = 0;
    }
}

static void paint_view(HDC target, const RECT *region)
{
    RECT overlay;
    BitBlt(target, region->left, region->top, region->right - region->left,
           region->bottom - region->top, g_view.dc, region->left, region->top, SRCCOPY);
    if (g_menu_open && IntersectRect(&overlay, region, &g_menu_rect)) {
        BitBlt(target, overlay.left, overlay.top, overlay.right - overlay.left,
               overlay.bottom - overlay.top, g_menu.dc,
               overlay.left - g_menu_rect.left, overlay.top - g_menu_rect.top, SRCCOPY);
    }
    GdiFlush();
}

static void repaint_chrome(HWND window)
{
    RECT chrome = {0, 0, TB_WIDTH, TB_UI_BODY_Y};
    tb_ui_draw_chrome(g_view.dc, g_view.pixels, &g_browser,
                      g_hot, g_pressed, g_editing, g_menu_open);
    InvalidateRect(window, &chrome, FALSE);
}

static void render_status(HWND window, int percent, int ready, int failed)
{
    RECT status = {0, TB_UI_STATUS_Y, TB_WIDTH, TB_HEIGHT};
    tb_ui_draw_status(g_view.dc, g_view.pixels, (unsigned int)percent, ready, failed,
                      g_visible_page, g_notice);
    tb_ui_draw_ram(g_view.dc,g_view.pixels,g_ram_load);
    if(g_layout_percent>=0)tb_ui_draw_layout_status(g_view.dc,g_view.pixels,g_layout_percent,g_layout_eta);
    g_status_percent = percent;
    g_status_ready = ready;
    g_status_failed = failed;
    g_last_notice = g_notice;
    InvalidateRect(window, &status, FALSE);
}

static void set_notice(HWND window, const char *notice)
{
    g_notice = notice;
    render_status(window, g_status_percent, g_status_ready, g_status_failed);
}

static void update_layout_status(HWND window)
{
    uint32_t eta=TB_ETA_UNKNOWN;
    unsigned percent;
    int visible=g_visible_page==TB_PAGE_WEB && tb_web_layout_status(&percent,&eta);
    int value=visible?(int)percent:-1;
    if(eta!=TB_ETA_UNKNOWN)eta=((eta+50u)/100u)*100u;
    if(value==g_layout_percent && eta==g_layout_eta)return;
    g_layout_percent=value;
    g_layout_eta=eta;
    RECT dirty={TB_UI_LAYOUT_X,TB_UI_STATUS_Y+1,TB_UI_LAYOUT_RIGHT,TB_HEIGHT};
    tb_ui_draw_layout_status(g_view.dc,g_view.pixels,value,eta);
    InvalidateRect(window,&dirty,FALSE);
}

static void sample_ram(HWND window)
{
    RECT dirty={TB_UI_RAM_X,TB_UI_STATUS_Y+1,TB_UI_RAM_RIGHT,TB_HEIGHT};
#ifdef TB_WIN32_SMOKE_TEST
    const int load=50; /* Whole-frame regressions require stable telemetry. */
#else
    MEMORYSTATUS memory={0};
    memory.dwLength=sizeof(memory);
    GlobalMemoryStatus(&memory);
    int load=memory.dwTotalPhys && memory.dwMemoryLoad<=100?(int)memory.dwMemoryLoad:-1;
#endif
    if(load==g_ram_load)return;
    g_ram_load=load;
    tb_ui_draw_ram(g_view.dc,g_view.pixels,load);
    InvalidateRect(window,&dirty,FALSE);
}

static void finish_splash(HWND window, int failed)
{
    g_splash_visible = 0;
    sample_ram(window);
    SetTimer(window,TB_RAM_TIMER,2000,NULL);
    if (failed) {
        tb_ui_draw_local(g_view.dc, g_view.pixels, TB_PAGE_BLANK);
    }
    repaint_chrome(window);
    TB_TRACE(failed ? "splash load failed" : "splash first view ready");
    InvalidateRect(window, NULL, FALSE);
}

static void update_splash(HWND window, uint32_t units)
{
    const uint32_t permille = units * 1000u / (uint32_t)g_source_length;
    const uint32_t remaining = permille > 0 && permille < 1000u
        ? tb_eta_update_limited(&g_splash_eta, GetTickCount() - g_splash_start,
                                permille, TB_ETA_RISE_LIMIT_DEFAULT)
        : TB_ETA_UNKNOWN;
    if (g_splash_permille != permille || g_splash_remaining != remaining) {
        RECT update = {TB_UI_SPLASH_X, TB_UI_SPLASH_UPDATE_TOP,
                       TB_UI_SPLASH_X + TB_UI_SPLASH_WIDTH, TB_UI_SPLASH_UPDATE_BOTTOM};
        tb_ui_update_splash(g_view.dc, g_view.pixels, permille, remaining);
        g_splash_permille = permille;
        g_splash_remaining = remaining;
        InvalidateRect(window, &update, FALSE);
    }
}

static void refresh_folio(HWND window, int change, int absolute)
{
    const int limit = tb_folio_limit();
    int next = absolute ? change : g_folio_y + change;
    RECT dirty = {0, TB_UI_BODY_Y, TB_WIDTH, TB_UI_STATUS_Y};
    if (next < 0) next = 0;
    if (next > limit) next = limit;
    if (g_folio_y != next) {
        if (g_folio_y >= 0) {
            int left, right;
            tb_folio_columns(&left, &right);
            dirty.left = left;
            dirty.right = right;
        }
        tb_folio_draw(g_view.pixels + TB_UI_BODY_Y*TB_WIDTH, g_folio_y, next);
        g_folio_y = next;
        InvalidateRect(window, &dirty, FALSE);
    }
    if (g_status_percent != (limit ? next*100/limit : 100) || !g_status_ready || g_status_failed ||
        g_notice != g_last_notice || absolute)
        render_status(window, limit ? next*100/limit : 100, 1, 0);
}

/* Runs on the UI thread only. Cached scrolls never wait for rasterization. */
static void refresh_view(HWND window, int change, int absolute)
{
    int changed = 0;
    int wake = 0;
    int pending;
    int finished;
    int error;
    uint32_t units;
    int percent;
    int ready;
    int failed;
    int need_timer;
    int max_y;

    if (g_visible_page == TB_PAGE_FOLIO || tb_web_packaged()) {
        refresh_folio(window, change, absolute);
        return;
    }
    if (!g_worker.initialized || g_visible_page != TB_PAGE_READING) {
        return;
    }
    EnterCriticalSection(&g_worker.lock);
    if (absolute) {
        g_desired_y = change;
    } else {
        g_desired_y += change;
    }
    max_y = max_scroll(g_worker.indexed_height);
    if (g_desired_y < 0) {
        g_desired_y = 0;
    } else if (g_desired_y > max_y) {
        g_desired_y = max_y;
    }
    pending = !g_showing || g_desired_y != g_scroll_y;
    if (pending && !g_worker.writing &&
        tb_band_cache_rows_ready(&g_bands, (uint32_t)g_desired_y, TB_VIEW_HEIGHT)) {
        /* The title is drawn over the clean bands on the UI thread. */
        if (!g_showing || g_desired_y < TB_UI_ARTICLE_BASELINE) {
            changed = tb_band_cache_copy_rows(&g_bands, g_view.pixels + TB_UI_BODY_Y * TB_WIDTH,
                                              (uint32_t)g_desired_y, TB_VIEW_HEIGHT);
        } else {
            changed = tb_band_cache_scroll(&g_bands,
                g_view.pixels + TB_UI_BODY_Y * TB_WIDTH, TB_VIEW_HEIGHT,
                                           g_scroll_y, g_desired_y);
        }
        if (changed) {
            g_showing = 1;
            g_scroll_y = g_desired_y;
            pending = 0;
        }
    }
    if (!pending || (g_worker.writing && g_worker.active_target == g_desired_y)) {
        g_worker.requested = 0;
    } else if (g_worker.error == 0) {
        g_worker.target = g_desired_y;
        g_worker.requested = 1;
        wake = 1;
    }
    finished = g_worker.finished;
    error = g_worker.error;
    units = g_worker.units;
    LeaveCriticalSection(&g_worker.lock);

    if (wake) {
        SetEvent(g_worker.wake);
    }
    failed = error != 0;
    if (g_splash_visible) {
        if (!g_showing && !failed) {
            update_splash(window, units);
            return;
        }
        finish_splash(window, failed);
    }
    ready = finished && g_showing && !pending && !failed;
    percent = ready && max_y > 0 ? g_scroll_y * 100 / max_y :
              (int)(units * 100u / (uint32_t)g_source_length);
    if (percent != g_status_percent || ready != g_status_ready ||
        failed != g_status_failed || g_notice != g_last_notice) {
        render_status(window, percent, ready, failed);
    }
    /* SetTimer with an existing ID resets its period. Only change it on transitions. */
    need_timer = (!finished || pending) && error == 0;
    if (need_timer && !g_timer_running) {
        g_timer_running = SetTimer(window, TB_TIMER, 30, NULL) != 0;
    } else if (!need_timer && g_timer_running) {
        KillTimer(window, TB_TIMER);
        g_timer_running = 0;
    }
    if (changed) {
        RECT body = {0, TB_UI_BODY_Y, TB_WIDTH, TB_UI_STATUS_Y};
        if (g_scroll_y < TB_UI_ARTICLE_BASELINE) {
            tb_ui_draw_reading_intro(g_view.dc, g_view.pixels, g_scroll_y);
        }
        InvalidateRect(window, &body, FALSE);
    }
}

static void finish_edit(HWND window)
{
    if (!g_editing) return;
    g_editing = 0;
    ShowWindow(g_edit, SW_HIDE);
    repaint_chrome(window);
}

static void focus_address(HWND window)
{
    if (!g_edit) {
        set_notice(window, tb_ui_localized("The address editor could not be created.", "\xce\xde\xb7\xa8\xb4\xf2\xbf\xaa\xb5\xd8\xd6\xb7\xc0\xb8"));
        return;
    }
    if (!g_editing) {
        g_editing = 1;
        SetWindowTextA(g_edit, tb_visit_address(tb_browser_visit(&g_browser)));
        repaint_chrome(window);
        ShowWindow(g_edit, SW_SHOW);
    }
    SetFocus(g_edit);
    SendMessageA(g_edit, EM_SETSEL, 0, -1);
}

static void save_visit(void)
{
    /* The loading view has no document position of its own. */
    if (g_visible_page == TB_PAGE_WEB && !tb_web_loading())
        tb_browser_visit(&g_browser)->scroll = tb_web_packaged() ? g_folio_y : tb_web_scroll();
    if (g_visible_page == TB_PAGE_READING) {
        tb_browser_visit(&g_browser)->scroll = g_desired_y;
    } else if (g_visible_page == TB_PAGE_FOLIO) {
        tb_browser_visit(&g_browser)->scroll = g_folio_y;
    }
}

static void show_visit(HWND window,int reuse_source)
{
    TbVisit *visit = tb_browser_visit(&g_browser);
    RECT body = {0, TB_UI_BODY_Y, TB_WIDTH, TB_UI_STATUS_Y};
    if (tb_web_packaged()) {
        tb_ui_draw_local(g_view.dc,g_view.pixels,TB_PAGE_BLANK);
        InvalidateRect(window,&body,FALSE);
    }
    tb_web_leave();
#ifdef TB_AUTO_DEBUG
    g_debug_web_ready=0;
#endif
    g_layout_percent=-1;
    g_layout_eta=TB_ETA_UNKNOWN;
    finish_edit(window);
    g_notice = NULL;
    g_hot = TB_HIT_NONE;
    KillTimer(window, TB_HOVER_TIMER);
    if (g_visible_page != visit->page) {
        g_showing = 0;
        g_wheel_remainder = 0;
        g_visible_page = visit->page;
        g_folio_y = -1;
        if (visit->page != TB_PAGE_FOLIO)
            tb_ui_draw_local(g_view.dc, g_view.pixels, visit->page);
        if (visit->page == TB_PAGE_READING) {
            tb_ui_draw_reading_intro(g_view.dc, g_view.pixels, visit->scroll);
        }
        InvalidateRect(window, &body, FALSE);
    }
    repaint_chrome(window);
    if (visit->page == TB_PAGE_READING) {
        render_status(window, 0, 0, !g_worker.initialized);
        refresh_view(window, visit->scroll, 1);
    } else {
        KillTimer(window, TB_TIMER);
        g_timer_running = 0;
        if (visit->page == TB_PAGE_FOLIO) refresh_folio(window, visit->scroll, 1);
        else if (visit->page == TB_PAGE_WEB) {
            tb_ui_draw_local(g_view.dc,g_view.pixels,TB_PAGE_BLANK);
            InvalidateRect(window,&body,FALSE);
            static unsigned serial;
            if(!visit->document_id)visit->document_id=++serial;
            tb_web_show(window,visit->url,visit->scroll,visit->document_id,reuse_source,
                        visit->range_at,visit->range_stamp,visit->same_origin_search);
            set_notice(window,tb_ui_localized("Opening page...", "\xd5\xfd\xd4\xda\xd4\xd8\xc8\xeb\xd2\xb3\xc3\xe6"));
        } else render_status(window, 0, 1, 0);
    }
}

static void display_visit(HWND window)
{
    show_visit(window,0);
}

static int continue_web_reader(HWND window)
{
    unsigned at,stamp;
    if(g_visible_page!=TB_PAGE_WEB || tb_web_packaged() ||
       !tb_scroll_at_end() || !tb_web_next_range(&at,&stamp))return 0;
    save_visit();
    /* The reader control is replaced by show_visit. Keep keyboard focus in
       the shell so another Page Down can advance the new segment. */
    if(GetFocus() && IsChild(window,GetFocus()) && !g_editing)SetFocus(window);
    tb_browser_next_range(&g_browser,at,stamp);
    show_visit(window,1);
    return 1;
}

static void step_web_reader(HWND window,int lines)
{
    if(lines<=0 || !continue_web_reader(window))tb_scroll_step(lines);
}

static void select_tab(HWND window, int index)
{
    if (index == g_browser.active) return;
    save_visit();
    g_browser.active = index;
    display_visit(window);
}

static void add_tab(HWND window)
{
    save_visit();
    if (!tb_browser_new(&g_browser)) {
        set_notice(window, tb_ui_localized("Maximum 5 tabs. Close a tab to open another.", "\xd7\xee\xb6\xe0\xb4\xf2\xbf\xaa\xce\xe5\xb8\xf6\xb1\xea\xc7\xa9\xa3\xac\xc7\xeb\xcf\xc8\xb9\xd8\xb1\xd5\xd2\xbb\xb8\xf6\xb1\xea\xc7\xa9\xa1\xa3"));
        return;
    }
    display_visit(window);
    focus_address(window);
}

static void close_tab(HWND window, int index)
{
    save_visit();
    tb_browser_close(&g_browser, index);
    display_visit(window);
}

static void open_page(HWND window, TbPage page)
{
    save_visit();
    tb_browser_open(&g_browser, page);
    display_visit(window);
}

static void move_history(HWND window, int delta)
{
    save_visit();
    TbVisit previous=*tb_browser_visit(&g_browser);
    if (!tb_browser_history(&g_browser,delta)) return;
    TbVisit *next=tb_browser_visit(&g_browser);
    if (previous.page==TB_PAGE_WEB && next->page==TB_PAGE_WEB && !tb_web_loading() &&
        !tb_web_packaged() && previous.document_id==next->document_id && !strcmp(previous.url,next->url)) {
        tb_scroll_step(next->scroll-tb_web_scroll()); repaint_chrome(window);
    }else{
        int same_range_source=previous.page==TB_PAGE_WEB && next->page==TB_PAGE_WEB &&
            previous.range_stamp && previous.range_stamp==next->range_stamp && !strcmp(previous.url,next->url);
        show_visit(window,same_range_source);
    }
}

static void refresh_page(HWND window)
{
    save_visit();
    tb_browser_visit(&g_browser)->document_id=0;
    /* The built-in source is immutable. Repaint its current view. */
    g_showing = 0;
    if (g_visible_page == TB_PAGE_FOLIO) g_folio_y = -1;
    else if (g_visible_page != TB_PAGE_READING) {
        RECT body = {0, TB_UI_BODY_Y, TB_WIDTH, TB_UI_STATUS_Y};
        tb_ui_draw_local(g_view.dc, g_view.pixels, g_visible_page);
        InvalidateRect(window, &body, FALSE);
    }
    display_visit(window);
}

#ifdef TB_NETWORK_VIDEO
static void open_network_video(HWND window,const char *url)
{
    if (!tb_web_url(url)) set_notice(window, "Use video:http:// or video:https:// with an fMP4 URL");
    else if (!tb_web_claim_network()) set_notice(window, "Stop the current network page or switch to About before opening video");
    else {
        SetFocus(window);
        if (!tb_player_open_url(window, url, tb_web_return_network)) {
            tb_web_return_network();
            set_notice(window, "Could not open the network player");
        }
    }
}
#endif

static void submit_address(HWND window)
{
    char address[TB_ADDRESS_LIMIT + 1];
    TbPage page;
    if (GetWindowTextLengthA(g_edit)>TB_ADDRESS_LIMIT) {
        set_notice(window,tb_ui_localized("Address exceeds 8192 bytes", "\xb5\xd8\xd6\xb7\xb3\xac\xb9\xfd 8192 \xd7\xd6\xbd\xda"));
        return;
    }
    GetWindowTextA(g_edit, address, (int)sizeof(address));
#ifdef TB_NETWORK_VIDEO
    if (!strncmp(address, "video:", 6)) {
        open_network_video(window,address+6);
        return;
    }
#endif
    if (tb_web_url(address)) {
        SetFocus(window);
        save_visit();
        tb_browser_open_url(&g_browser,address);
        tb_browser_visit(&g_browser)->document_id=0;
        display_visit(window);
        return;
    }
    if (!tb_page_parse(address, &page)) {
        set_notice(window, tb_ui_localized("Enter an http://, https:// or about: address", "\xc7\xeb\xca\xe4\xc8\xeb\x20\x68\x74\x74\x70\x3a\x2f\x2f\xa1\xa2\x68\x74\x74\x70\x73\x3a\x2f\x2f\x20\xbb\xf2\x20\x61\x62\x6f\x75\x74\x3a\x20\xb5\xd8\xd6\xb7"));
        SendMessageA(g_edit, EM_SETSEL, 0, -1);
        return;
    }
    SetFocus(window);
    open_page(window, page);
}

static void repaint_menu(HWND window)
{
    GdiFlush();
    tb_ui_draw_menu(g_menu.dc, g_menu.pixels, g_browser.count, g_menu_hot, g_menu_pressed,
                    g_view.dc, g_view.pixels);
    InvalidateRect(window, &g_menu_rect, FALSE);
}

static void close_menu(HWND window)
{
    if (!g_menu_open) return;
    g_menu_open = 0;
    tb_web_menu(0);
    g_menu_hot = TB_MENU_NONE;
    g_menu_pressed = TB_MENU_NONE;
    if (GetCapture() == window) ReleaseCapture();
    repaint_chrome(window);
    InvalidateRect(window, &g_menu_rect, FALSE);
}

static void open_menu(HWND window)
{
    if (!g_menu.pixels) return;
    g_menu_open = 1;
    tb_web_menu(1);
    g_hot = TB_HIT_NONE;
    KillTimer(window, TB_HOVER_TIMER);
    SetCapture(window);
    repaint_chrome(window);
    repaint_menu(window);
}

static void run_menu_item(HWND window, TbMenuItem item)
{
    if (!tb_ui_menu_enabled(item, g_browser.count)) return;
    close_menu(window);
    switch (item) {
    case TB_MENU_NEW: add_tab(window); break;
    case TB_MENU_CLOSE: close_tab(window, g_browser.active); break;
    case TB_MENU_READING: open_page(window, TB_PAGE_READING); break;
    case TB_MENU_HELP: open_page(window, TB_PAGE_HELP); break;
    case TB_MENU_EXIT: DestroyWindow(window); break;
    default: break;
    }
}

static int menu_mouse(HWND window, UINT message, LPARAM position)
{
    POINT cursor = {(short)LOWORD(position), (short)HIWORD(position)};
    TbMenuItem hit = tb_ui_menu_hit(cursor.x, cursor.y);
    if (!tb_ui_menu_enabled(hit, g_browser.count)) hit = TB_MENU_NONE;
    switch (message) {
    case WM_MOUSEMOVE:
        if (hit != g_menu_hot) {
            g_menu_hot = hit;
            repaint_menu(window);
        }
        return 1;
    case WM_LBUTTONDOWN:
        if (!PtInRect(&g_menu_rect, cursor)) {
            close_menu(window);
        } else {
            g_menu_hot = hit;
            g_menu_pressed = hit;
            repaint_menu(window);
        }
        return 1;
    case WM_LBUTTONUP:
        if (hit != TB_MENU_NONE && hit == g_menu_pressed) {
            run_menu_item(window, hit);
        } else if (g_menu_pressed != TB_MENU_NONE) {
            g_menu_pressed = TB_MENU_NONE;
            g_menu_hot = hit;
            repaint_menu(window);
        }
        return 1;
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
        if (!PtInRect(&g_menu_rect, cursor)) close_menu(window);
        return 1;
    case WM_RBUTTONUP:
    case WM_MBUTTONUP:
    case WM_MOUSEWHEEL:
        return 1;
    default:
        return 0;
    }
}

static void step_menu(HWND window, int direction)
{
    int next = g_menu_hot;
    if (next == TB_MENU_NONE) next = direction > 0 ? TB_MENU_COUNT - 1 : 0;
    do {
        next = (next + TB_MENU_COUNT + direction) % TB_MENU_COUNT;
    } while (!tb_ui_menu_enabled((TbMenuItem)next, g_browser.count));
    g_menu_hot = (TbMenuItem)next;
    g_menu_pressed = TB_MENU_NONE;
    repaint_menu(window);
}

static void run_control(HWND window, int hit)
{
    if (hit>=TB_PACKAGE_LINK_BASE && tb_web_packaged()) {
        save_visit();
        tb_browser_follow_link(&g_browser,tb_package_target(hit-TB_PACKAGE_LINK_BASE));
        display_visit(window);
        return;
    }
    switch (hit) {
    case TB_HIT_BACK: move_history(window, -1); break;
    case TB_HIT_FORWARD: move_history(window, 1); break;
    case TB_HIT_REFRESH: refresh_page(window); break;
    case TB_HIT_ADDRESS: focus_address(window); break;
    case TB_HIT_FOLIO_READING: open_page(window, TB_PAGE_READING); break;
    case TB_HIT_FOLIO_HELP: open_page(window, TB_PAGE_HELP); break;
    case TB_HIT_NEW: add_tab(window); break;
    case TB_HIT_MENU: open_menu(window); break;
    default:
        if (hit >= TB_HIT_CLOSE) close_tab(window, hit - TB_HIT_CLOSE);
        else if (hit >= TB_HIT_TAB) select_tab(window, hit - TB_HIT_TAB);
        break;
    }
}

static int shortcut(HWND window, WPARAM key)
{
    if (GetKeyState(VK_CONTROL) < 0) {
        switch (key) {
#ifdef TB_LOCAL_VIDEO
        case 'O':
            PostMessageA(window, WM_COMMAND, TB_PLAYER_OPEN_FILE, 0); return 1;
#endif
        case 'L': close_menu(window); focus_address(window); return 1;
        case 'T': close_menu(window); add_tab(window); return 1;
        case 'W': close_menu(window); close_tab(window, g_browser.active); return 1;
        case VK_TAB: {
            const int direction = GetKeyState(VK_SHIFT) < 0 ? -1 : 1;
            close_menu(window);
            select_tab(window, (g_browser.active + g_browser.count + direction) % g_browser.count);
            return 1;
        }
        default: break;
        }
    }
    if (key == VK_F5) {
        close_menu(window);
        refresh_page(window);
        return 1;
    }
    return 0;
}

/* Compose the whole visible run once. The background changes at EDIT's
 * selection boundaries, including when a glyph overhangs a boundary. */
static void paint_address_text(HWND edit, HDC supplied)
{
    char value[TB_ADDRESS_LIMIT+1];
    DWORD start=0, end=0;
    int length, origin, x, y, drawn;
    LRESULT pos;
    HDC strip=g_address_strip.dc, target;
    RECT bounds, selection;
    TEXTMETRICA metrics;
    if (!g_address_strip.pixels || !aa_ready() || g_address_composing ||
        GetFocus()!=edit || !IsWindowVisible(edit)) return;
    length=GetWindowTextA(edit,value,sizeof(value));
    origin=(int)SendMessageA(edit,EM_GETFIRSTVISIBLELINE,0,0);
    if (origin<0 || origin>=length) return;
    pos=SendMessageA(edit,EM_POSFROMCHAR,origin,0);
    if (pos==-1) return;
    x=(short)LOWORD(pos);
    y=(short)HIWORD(pos);
    SetRect(&bounds,0,0,TB_UI_EDIT_W,TB_UI_EDIT_H);
    tb_ui_edit_colors(strip);
    ExtTextOutA(strip,0,0,ETO_OPAQUE,&bounds,NULL,0,NULL);
    SendMessageA(edit,EM_GETSEL,(WPARAM)&start,(LPARAM)&end);
    if (start<(DWORD)origin) start=(DWORD)origin;
    if (end>start && end<=(DWORD)length && GetTextMetricsA(strip,&metrics)) {
        LRESULT first=SendMessageA(edit,EM_POSFROMCHAR,start,0);
        LRESULT last=end<(DWORD)length ? SendMessageA(edit,EM_POSFROMCHAR,end,0) : -1;
        SIZE size;
        if (first!=-1 && GetTextExtentPoint32A(strip,value+start,(int)(end-start),&size)) {
            int left=(short)LOWORD(first);
            SetRect(&selection,left,y,last==-1 ? left+size.cx : (short)LOWORD(last),y+metrics.tmHeight);
            tb_ui_selection_colors(strip);
            ExtTextOutA(strip,0,0,ETO_OPAQUE,&selection,NULL,0,NULL);
        }
    }
    aa_attach(strip,g_address_strip.pixels,TB_UI_EDIT_W,TB_UI_EDIT_H,100);
    drawn=aa_text_at(strip,value+origin,length-origin,x,y,tb_ui_font(),GetTextColor(strip));
    aa_attach(g_view.dc,g_view.pixels,TB_WIDTH,TB_HEIGHT,100);
    if (!drawn) return;
    target=supplied ? supplied : GetDC(edit);
    if (target) {
        BOOL hidden=!supplied && HideCaret(edit);
        BitBlt(target,0,0,TB_UI_EDIT_W,TB_UI_EDIT_H,strip,0,0,SRCCOPY);
        if (hidden) ShowCaret(edit);
        if (!supplied) ReleaseDC(edit,target);
    }
}

static LRESULT CALLBACK address_proc(HWND edit, UINT message, WPARAM wparam, LPARAM lparam)
{
    HWND window = GetParent(edit);
    switch (message) {
    case WM_IME_STARTCOMPOSITION: g_address_composing=1; break;
    case WM_IME_ENDCOMPOSITION: g_address_composing=0; break;
    case WM_KEYDOWN:
        if (shortcut(window, wparam)) return 0;
        if (wparam == 'A' && GetKeyState(VK_CONTROL) < 0) {
            SendMessageA(edit, EM_SETSEL, 0, -1);
            return 0;
        }
        break;
    case WM_CHAR:
        if (wparam == '\r') { submit_address(window); return 0; }
        if (wparam == 27) { SetFocus(window); return 0; }
#ifdef TB_LOCAL_VIDEO
        if (wparam == 15) return 0;
#endif
        if (wparam == 1 || wparam == 9 || wparam == 12 || wparam == 20 || wparam == 23) return 0;
        break;
    case WM_SYSKEYDOWN:
        if ((lparam & (1L << 29)) && (wparam == VK_LEFT || wparam == VK_RIGHT)) {
            move_history(window, wparam == VK_LEFT ? -1 : 1);
            return 0;
        }
        break;
    case WM_KILLFOCUS:
        g_address_composing=0;
        finish_edit(window);
        break;
    default: break;
    }
    {
        LRESULT result=CallWindowProcA(g_edit_proc,edit,message,wparam,lparam);
        switch (message) {
        case WM_PRINT: case WM_PRINTCLIENT:
            paint_address_text(edit,(HDC)wparam);
            break;
        case WM_MOUSEMOVE:
            if (!(wparam & MK_LBUTTON)) break;
            /* fall through */
        case WM_CUT: case WM_PASTE: case WM_CLEAR: case WM_UNDO: case WM_SETTEXT:
        case WM_IME_ENDCOMPOSITION:
        case WM_PAINT: case EM_SETSEL: case WM_KEYDOWN: case WM_CHAR:
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: case WM_LBUTTONUP:
        case WM_TIMER: case WM_HSCROLL: case EM_SCROLLCARET: case WM_SETFOCUS:
            paint_address_text(edit,NULL);
            break;
        default: break;
        }
        return result;
    }
}

static void create_address_edit(HWND window, HINSTANCE instance)
{
    g_edit = CreateWindowExA(0, "EDIT", "", WS_CHILD | ES_AUTOHSCROLL,
                             TB_UI_EDIT_X, TB_UI_EDIT_Y, TB_UI_EDIT_W, TB_UI_EDIT_H,
                             window, NULL, instance, NULL);
    if (g_edit) {
        g_edit_proc = (WNDPROC)(LONG_PTR)SetWindowLongA(g_edit, GWL_WNDPROC,
                                                       (LONG)(LONG_PTR)address_proc);
        if (!g_edit_proc) {
            DestroyWindow(g_edit);
            g_edit = NULL;
            return;
        }
        if (dib_create(&g_address_strip,g_view.dc,TB_UI_EDIT_W,TB_UI_EDIT_H))
            SelectObject(g_address_strip.dc,tb_ui_font());
        g_edit_brush = CreateSolidBrush(tb_ui_edit_colors(g_view.dc));
        SendMessageA(g_edit, WM_SETFONT, (WPARAM)tb_ui_font(), FALSE);
        SendMessageA(g_edit, EM_SETLIMITTEXT, TB_ADDRESS_LIMIT+1, 0);
        SendMessageA(g_edit, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, 0);
    }
}

static int hit_control(int x, int y)
{
    TbPage target;
    if (tb_web_packaged() && y>=TB_UI_BODY_Y && y<TB_UI_STATUS_Y) {
        int link=tb_package_hit(x,g_folio_y+y-TB_UI_BODY_Y);
        if (link>=0) return TB_PACKAGE_LINK_BASE+link;
    }
    if (g_visible_page == TB_PAGE_FOLIO && y >= TB_UI_BODY_Y && y < TB_UI_STATUS_Y &&
        tb_folio_link(x, g_folio_y + y - TB_UI_BODY_Y, &target))
        return target == TB_PAGE_HELP ? TB_HIT_FOLIO_HELP : TB_HIT_FOLIO_READING;
    return tb_ui_hit(&g_browser, x, y);
}

static void hover_control(HWND window, int hit)
{
    if (hit == g_hot) return;
    if (!g_hot && hit) SetTimer(window, TB_HOVER_TIMER, 75, NULL);
    if (!hit) KillTimer(window, TB_HOVER_TIMER);
    g_hot = hit;
    repaint_chrome(window);
}

#ifdef TB_AUTO_DEBUG
/* Compose from the same paint paths as the live window, in bottom-to-top
 * child order. Other applications and the desktop never enter the capture. */
static int debug_children(HWND parent,HWND root,HDC target)
{
    HWND child=GetWindow(parent,GW_CHILD);
    if(child)child=GetWindow(child,GW_HWNDLAST);
    for(;child;child=GetWindow(child,GW_HWNDPREV)){
        if(!IsWindowVisible(child))continue;
        RECT r,c;
        if(!GetWindowRect(child,&r) || !GetClientRect(child,&c))return 0;
        MapWindowPoints(NULL,root,(POINT *)&r,2);
        MapWindowPoints(child,root,(POINT *)&c,2);
        int saved=SaveDC(target);
        if(!saved)return 0;
        IntersectClipRect(target,r.left,r.top,r.right,r.bottom);
        SetViewportOrgEx(target,r.left,r.top,NULL);
        SendMessageA(child,WM_PRINT,(WPARAM)target,PRF_NONCLIENT);
        SetViewportOrgEx(target,c.left,c.top,NULL);
        char name[32]="";
        GetClassNameA(child,name,sizeof(name));
        if(!_stricmp(name,"COMBOBOX"))SendMessageA(child,WM_PRINT,(WPARAM)target,PRF_CLIENT|PRF_ERASEBKGND|PRF_CHILDREN);
        else SendMessageA(child,WM_PRINTCLIENT,(WPARAM)target,PRF_CLIENT|PRF_ERASEBKGND);
        int ok=!_stricmp(name,"COMBOBOX") || debug_children(child,root,target);
        RestoreDC(target,saved);
        if(!ok)return 0;
    }
    return 1;
}
static int debug_draw(HWND window,HDC target,const RECT *client)
{
    paint_view(target,client);
    return debug_children(window,window,target);
}
static int debug_drive(HWND window,TbDebugAction action,const char *arg,int amount)
{
    if(g_splash_visible)return 0;
    if(action==TB_DEBUG_QUERY_ACCEPT || action==TB_DEBUG_QUERY_CANCEL)
        return tb_reader_query_debug(arg,action==TB_DEBUG_QUERY_ACCEPT);
#ifdef TB_NETWORK_VIDEO
    if(action==TB_DEBUG_WAIT_VIDEO){
        int ready=tb_player_debug_wait(window,arg);
        if(ready>0)tb_debug_log("video-state","%s",arg);
        return ready;
    }
    if(action==TB_DEBUG_VIDEO){
        int applied=tb_player_debug_control(window,arg);
        if(applied>0)tb_debug_log("video-control","%s",arg);
        return applied;
    }
#endif
#ifdef TB_LOCAL_VIDEO
    if(!IsWindowEnabled(window))return 0;
#endif
    if(action==TB_DEBUG_OPEN){
        if(!g_edit || !SetWindowTextA(g_edit,arg))return -1;
        submit_address(window);
        return 1;
    }
    if(action==TB_DEBUG_BACK){
        if(!tb_browser_tab(&g_browser)->current)return -1;
        move_history(window,-1);
        return 1;
    }
    if(action==TB_DEBUG_READER_INPUT){
        HWND target=GetFocus();
        if(g_visible_page!=TB_PAGE_WEB || !target || target==g_edit ||
           (target!=window && GetParent(target)!=window))return -1;
        tb_debug_log("reader-input","%s target=%s loading=%d",arg,
                     target==window?"shell":"child",tb_web_loading());
        if(!strcmp(arg,"WHEEL_DOWN"))
            SendMessageA(target,WM_MOUSEWHEEL,(WPARAM)MAKELONG(0,(WORD)-WHEEL_DELTA),0);
        else {
            LPARAM flags=!strcmp(arg,"PAGE_DOWN_REPEAT")?(1L<<30):0;
            SendMessageA(target,WM_KEYDOWN,VK_NEXT,flags|1);
        }
        tb_debug_log("reader-scroll","top=%d",tb_web_scroll());
        return 1;
    }
    if(action==TB_DEBUG_READER_HEIGHT){
        if(g_visible_page!=TB_PAGE_WEB || tb_web_packaged())return -1;
        return tb_web_debug_complete()?tb_web_debug_height(amount):0;
    }
    if(action==TB_DEBUG_WAIT_ERROR){
        if(g_visible_page!=TB_PAGE_WEB || g_debug_web_ready)return -1;
        if(tb_web_loading())return 0;
        return tb_web_debug_text(arg,TB_DEBUG_WAIT_TEXT);
    }
    if(g_visible_page==TB_PAGE_WEB){
        if(tb_web_loading())return 0;
        if(!g_debug_web_ready)return -1;
        if((action==TB_DEBUG_COMPLETE || action==TB_DEBUG_JUMP || action==TB_DEBUG_ASSERT) &&
           !tb_web_debug_complete())return 0;
    }
    if(action==TB_DEBUG_SEARCH_CHOICE)return tb_home_debug_choice((unsigned)amount);
    if(action==TB_DEBUG_SCROLL){
        if(g_visible_page==TB_PAGE_WEB && !tb_web_packaged())step_web_reader(window,amount);
        else {
            /* Refresh helpers take pixels; the script scrolls in reader lines. */
            refresh_view(window,amount*24,0);
        }
    }else if(action==TB_DEBUG_LAYOUT_PERCENT){
        if(g_visible_page!=TB_PAGE_WEB || tb_web_debug_complete())return -1;
        /* Observe the footer actually dispatched to the back buffer;
         * do not advance or resample its ETA from the test timer. */
        if(g_layout_percent<amount || g_layout_eta==TB_ETA_UNKNOWN)return 0;
        tb_debug_log("layout-progress","percent=%d eta_ms=%lu",g_layout_percent,(unsigned long)g_layout_eta);
    }else if(action==TB_DEBUG_JUMP || action>=TB_DEBUG_ASSERT){
        if(g_visible_page!=TB_PAGE_WEB || tb_web_packaged())return -1;
        return tb_web_debug_text(arg,action);
    }else {
        if(g_visible_page==TB_PAGE_READING && !g_showing)return g_status_failed?-1:0;
        /* PAINT is issued after the action. Validate a frame including native children. */
        if(!RedrawWindow(window,NULL,NULL,RDW_INVALIDATE|RDW_UPDATENOW|RDW_ALLCHILDREN))return -1;
    }
    return 1;
}
#endif

static LRESULT CALLBACK window_proc(HWND window, UINT message,
                                    WPARAM wparam, LPARAM lparam)
{
    if (g_splash_visible) {
        switch (message) {
        case WM_MOUSEMOVE: case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_MOUSEWHEEL:
            return 0;
        case WM_KEYDOWN:
            if (wparam == VK_ESCAPE) DestroyWindow(window);
            return 0;
        default: break;
        }
    }
    if (g_menu_open && menu_mouse(window, message, lparam)) return 0;
    switch (message) {
    case WM_SETCURSOR:
        if (!g_menu_open && (g_visible_page == TB_PAGE_FOLIO || tb_web_packaged()) && LOWORD(lparam) == HTCLIENT) {
            POINT point;
            if (GetCursorPos(&point) && ScreenToClient(window, &point)) {
                int hit = hit_control(point.x, point.y);
                if (hit >= TB_PACKAGE_LINK_BASE || hit == TB_HIT_FOLIO_HELP || hit == TB_HIT_FOLIO_READING) {
                    HCURSOR hand = LoadCursorA(NULL, MAKEINTRESOURCEA(32649));
                    if (hand) { SetCursor(hand); return TRUE; }
                }
            }
        }
        break;
    case WM_COMMAND:
#ifdef TB_LOCAL_VIDEO
        if (wparam == TB_PLAYER_NO_AUDIO && !lparam) {
            set_notice(window, tb_ui_localized("No audio device. Video not started.",
                "\xce\xb4\xbc\xec\xb2\xe2\xb5\xbd\xd2\xf4\xc6\xb5\xc9\xe8\xb1\xb8\xa3\xac\xce\xde\xb7\xa8\xb2\xa5\xb7\xc5\xca\xd3\xc6\xb5"));
#ifdef TB_AUTO_DEBUG
            TB_DEBUG_LOG("video-rejected", "no audio device; audio track present");
#endif
            return 1;
        }
        if (LOWORD(wparam) == TB_PLAYER_OPEN_FILE && !lparam && IsWindowEnabled(window)) {
            close_menu(window);
            tb_player_choose(window);
            return 0;
        }
#endif
        if (HIWORD(wparam)==CBN_SELENDOK) {
            /* Let the combo finish dispatch before replacing its page. */
            PostMessageA(window,WM_APP+7,0,lparam);
        }
        break;
    case TB_WS_NOTIFY: tb_web_ws_notify(window,wparam,lparam); return 0;
    case TB_WEB_CONTINUE:
        if(GetFocus()==(HWND)lparam)continue_web_reader(window);
        return 0;
    case WM_APP+7: {
        char url[TB_ADDRESS_LIMIT+1];
        int before=tb_web_scroll(), selected=tb_web_selected((HWND)lparam,(unsigned)wparam,url);
        if (selected==TB_WEB_SECTION) {
            tb_browser_section(&g_browser,before,tb_web_scroll()); repaint_chrome(window);
        } else if (selected==TB_WEB_FOLLOW || selected==TB_WEB_LATE_SECTION || selected==TB_WEB_SEARCH) {
            save_visit(); tb_browser_follow_link(&g_browser,url);
            if(selected==TB_WEB_SEARCH){
                TbVisit *visit=tb_browser_visit(&g_browser);
                if(!visit->same_origin_search){
                    visit->same_origin_search=1;
                    visit->document_id=visit->range_at=visit->range_stamp=0;
                    visit->scroll=TB_SCROLL_FRESH;
                }
            }
            show_visit(window,selected==TB_WEB_LATE_SECTION);
        }
#ifdef TB_NETWORK_VIDEO
        else if (selected==TB_WEB_PLAY_VIDEO) open_network_video(window,url);
#endif
        return 0;
    }
    case WM_CTLCOLORSTATIC:
        if (g_visible_page==TB_PAGE_WEB && g_edit_brush) {
            tb_ui_edit_colors((HDC)wparam);
            return (LRESULT)g_edit_brush;
        }
        break;
    case WM_CTLCOLOREDIT:
        if (g_edit_brush && (HWND)lparam == g_edit) {
            tb_ui_edit_colors((HDC)wparam);
            return (LRESULT)g_edit_brush;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC target = BeginPaint(window, &paint);
        if (target != NULL) {
            paint_view(target, &paint.rcPaint);
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_MOUSEMOVE: {
        const int hit = hit_control((short)LOWORD(lparam), (short)HIWORD(lparam));
        hover_control(window, hit);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        const int hit = hit_control((short)LOWORD(lparam), (short)HIWORD(lparam));
        SetFocus(window);
        hover_control(window, hit);
        g_pressed = hit;
        if (hit) {
            SetCapture(window);
            repaint_chrome(window);
        }
        return 0;
    }
    case WM_LBUTTONUP: {
        const int hit = hit_control((short)LOWORD(lparam), (short)HIWORD(lparam));
        const int pressed = g_pressed;
        g_pressed = 0;
        if (GetCapture() == window) ReleaseCapture();
        if (pressed) repaint_chrome(window);
        if (hit && hit == pressed) run_control(window, hit);
        return 0;
    }
    case WM_KILLFOCUS:
        close_menu(window);
        break;
    case WM_CAPTURECHANGED:
        close_menu(window);
        if (g_pressed) {
            g_pressed = 0;
            repaint_chrome(window);
        }
        return 0;
    case WM_CANCELMODE:
        close_menu(window);
        if (GetCapture() == window) ReleaseCapture();
        break;
    case WM_MOUSEWHEEL: {
        int steps;
        g_wheel_remainder += (int)(short)HIWORD(wparam);
        steps = g_wheel_remainder / WHEEL_DELTA;
        g_wheel_remainder -= steps * WHEEL_DELTA;
        if (steps != 0) {
            if (g_visible_page==TB_PAGE_WEB && !tb_web_packaged()) step_web_reader(window,-steps * 3);
            else refresh_view(window, -steps * 48, 0);
        }
        return 0;
    }
    case WM_TIMER:
#ifdef TB_AUTO_DEBUG
        if(wparam==TB_DEBUG_TIMER){tb_debug_tick(window,debug_drive);return 0;}
#endif
        if(wparam==TB_RAM_TIMER){if(!IsIconic(window) && IsWindowVisible(window))sample_ram(window);return 0;}
        if (wparam == TB_WEB_TIMER) {
            int was_loading=tb_web_loading();
            const char *url=tb_web_tick(window);
            static char last_download[96];
            const char *download=tb_web_download_status();
            TbLoadProgress progress;
            if (g_visible_page==TB_PAGE_WEB && tb_web_progress(&progress)) {
                RECT card={TB_UI_SPLASH_X,276,TB_UI_SPLASH_X+TB_UI_SPLASH_WIDTH,465};
                if(progress.bar_only){card.top=374;card.bottom=378;}
                tb_ui_draw_loading(g_view.dc,g_view.pixels,&progress);
                InvalidateRect(window,&card,FALSE);
            }
            if (download && (g_notice!=last_download || strcmp(last_download,download))) {
                strcpy(last_download,download);
                set_notice(window,last_download);
            }
            if (was_loading && !tb_web_loading() && g_visible_page==TB_PAGE_WEB) {
                RECT body={0,TB_UI_BODY_Y,TB_WIDTH,TB_UI_STATUS_Y};
                tb_ui_draw_local(g_view.dc,g_view.pixels,TB_PAGE_BLANK);
                InvalidateRect(window,&body,FALSE);
                if (!tb_web_packaged()) set_notice(window,url ? "Online reading" : "Could not open the page");
            }
            update_layout_status(window);
            if (tb_web_take_patch() && tb_web_packaged()) {
                const int limit=tb_folio_limit();
                if (g_folio_y>limit) {
                    g_folio_y=-1;
                    refresh_folio(window,limit,1);
                } else {
                    tb_package_repaint(g_view.pixels+TB_UI_BODY_Y*TB_WIDTH,g_folio_y,window);
                }
            }
            if (url && g_visible_page==TB_PAGE_WEB) {
#ifdef TB_AUTO_DEBUG
                g_debug_web_ready=1;
#endif
                if (tb_web_packaged()) {
                    g_folio_y=-1; g_notice="Online page package";
                    refresh_folio(window,tb_browser_visit(&g_browser)->scroll,1);
                }
                TbVisit *visit=tb_browser_visit(&g_browser);
                if(tb_web_take_range_reset()){
                    visit->range_at=0;
                    visit->range_stamp=0;
                    visit->scroll=0;
                }
                strcpy(visit->url,url);
                repaint_chrome(window);
            }
            if (tb_web_packaged()) {
                int state=tb_web_live_state();
                const char *notice=state<0 ? "Live update delayed" : state>0 ? "Live page" : "Online page package";
                if (!g_notice || strcmp(notice,g_notice)) set_notice(window,notice);
            }
            return 0;
        }
        if (wparam == TB_HOVER_TIMER) {
            POINT point;
            if (g_menu_open) return 0;
            if (!GetCursorPos(&point) || WindowFromPoint(point) != window) {
                hover_control(window, TB_HIT_NONE);
            } else {
                ScreenToClient(window, &point);
                hover_control(window, hit_control(point.x, point.y));
            }
            return 0;
        }
        if (wparam != TB_TIMER) {
            break;
        }
        refresh_view(window, 0, 0);
        return 0;
    case TB_READY:
        refresh_view(window, 0, 0);
        return 0;
    case WM_SYSKEYDOWN:
        if ((lparam & (1L << 29)) && (wparam == VK_LEFT || wparam == VK_RIGHT)) {
            close_menu(window);
            move_history(window, wparam == VK_LEFT ? -1 : 1);
            return 0;
        }
        break;
    case WM_KEYDOWN:
        if (shortcut(window, wparam)) return 0;
        if (g_menu_open) {
            switch (wparam) {
            case VK_UP: step_menu(window, -1); break;
            case VK_DOWN: step_menu(window, 1); break;
            case VK_RETURN: run_menu_item(window, g_menu_hot); break;
            case VK_ESCAPE: close_menu(window); break;
            case VK_APPS:
                if (!(lparam & (1L << 30))) close_menu(window);
                break;
            default: break;
            }
            return 0;
        }
        if (g_visible_page==TB_PAGE_WEB) {
            if(wparam==VK_NEXT && !(lparam & (1L << 30)) &&
               GetKeyState(VK_SHIFT)>=0 && GetKeyState(VK_CONTROL)>=0 && continue_web_reader(window))return 0;
            if(tb_scroll_key(wparam))return 0;
        }
        switch (wparam) {
        case VK_APPS:
            if (!(lparam & (1L << 30))) open_menu(window);
            return 0;
        case VK_HOME: refresh_view(window, 0, 1); return 0;
        case VK_END: refresh_view(window, 32767, 1); return 0;
        case VK_PRIOR: refresh_view(window, -TB_VIEW_HEIGHT, 0); return 0;
        case VK_NEXT: refresh_view(window, TB_VIEW_HEIGHT, 0); return 0;
        case VK_ESCAPE:
            /* Auto-repeat after dismissing the menu must not exit the app. */
            if (!(lparam & (1L << 30))) DestroyWindow(window);
            return 0;
        default: break;
        }
        break;
    case WM_CLOSE:
#ifdef TB_LOCAL_VIDEO
        if (tb_player_defer_browser_close(window)) return 0;
#endif
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
#ifdef TB_AUTO_DEBUG
        g_debug_result=tb_debug_stop(window);
#endif
        KillTimer(window,TB_RAM_TIMER);
        tb_web_leave();
        KillTimer(window, TB_HOVER_TIMER);
        KillTimer(window, TB_TIMER);
        stop_worker();
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcA(window, message, wparam, lparam);
}

static int start_document(HWND window)
{
    int c;
    HANDLE thread;
#ifdef TB_LEGACY_WIN98
    DWORD thread_id;
#endif
#ifdef TB_WIN32_SMOKE_TEST
    g_source_length = sizeof(reading_article) - 1u;
    memcpy(g_source, reading_article, g_source_length);
    for (c = 0; c < TB_FIXTURE_REPEATS; ++c) {
        memcpy(g_source + g_source_length, scroll_fixture, sizeof(scroll_fixture) - 1u);
        g_source_length += sizeof(scroll_fixture) - 1u;
    }
#endif
    for (c = 0; c < 256; ++c) {
        g_widths[c] = c >= 0x20 && c <= 0x7e ?
            TB_FP_FROM_INT(tb_reading_advance((unsigned char)c)) : 0;
    }
    if (!tb_band_cache_init(&g_bands, g_pixels, TB_WIDTH, TB_BAND_HEIGHT, TB_BANDS) ||
        tb_document_init(&g_document, g_source, g_source_length, g_widths,
                         TB_FP_FROM_INT(TB_UI_READING_W), TB_FP_FROM_INT(32),
                         TB_FP_FROM_INT(TB_UI_ARTICLE_BASELINE), &g_bands, g_lines,
                         sizeof(g_lines) / sizeof(*g_lines), g_checkpoints,
                         sizeof(g_checkpoints) / sizeof(*g_checkpoints), 8) != 0) {
        TB_FAILURE("document init");
        return 0;
    }
    TB_TRACE("document init OK");
    g_document.content_x = TB_UI_READING_X;
    g_document.background = tb_ui_background();
    tb_document_set_cancel(&g_document, &g_worker.cancel);
    g_worker.wake = CreateEventA(NULL, FALSE, FALSE, NULL);
    if (g_worker.wake == NULL) {
        TB_FAILURE("CreateEventA");
        return 0;
    }
    TB_TRACE("event OK");
    InitializeCriticalSection(&g_worker.lock);
    g_worker.initialized = 1;
    g_worker.window = window;
    g_worker.requested = 1;
    if (SetTimer(window, TB_TIMER, 30, NULL) == 0) {
        TB_FAILURE("SetTimer");
        return 0;
    }
    g_timer_running = 1;
    TB_TRACE("timer OK");
#ifdef TB_LEGACY_WIN98
    /* The worker uses only Win32 calls and pure arithmetic; no CRT thread
     * state is needed, so avoid an import of modern _beginthreadex. */
    /* Win95/98 requires a real lpThreadId pointer; NULL returns error 87.
     * Unlike modern Windows, its old CreateThread contract disallows NULL. */
    thread = CreateThread(NULL, 0, document_worker, &g_worker, 0, &thread_id);
#else
    thread = (HANDLE)_beginthreadex(NULL, 0, document_worker, &g_worker, 0, NULL);
#endif
    if (thread == NULL) {
        TB_FAILURE("worker thread");
        return 0;
    }
    TB_TRACE("worker thread OK");
    g_worker.thread = thread;
    return 1;
}

#ifdef TB_WIN32_SMOKE_TEST
static int wait_view(HWND window, int offset, int require_done)
{
    DWORD start = GetTickCount();
    do {
        int done;
        int error;
        int busy;
        SendMessageA(window, TB_READY, 0, 0);
        EnterCriticalSection(&g_worker.lock);
        done = g_worker.finished;
        error = g_worker.error;
        /* `finished` only means layout is indexed; the worker may still be
         * rasterizing bands, in which case the cache legitimately keeps the
         * previous view resident. Wait for it to go quiet. */
        busy = g_worker.writing || g_worker.requested;
        LeaveCriticalSection(&g_worker.lock);
        if (error != 0) {
            return 0;
        }
        if (!busy && !g_splash_visible && g_showing && (offset < 0 || g_scroll_y == offset) &&
            (!require_done || (done && g_status_ready))) {
            return 1;
        }
        Sleep(1);
    } while (GetTickCount() - start < 5000);
    return 0;
}

static void smoke_click(HWND window, int x, int y)
{
    LPARAM pos = MAKELPARAM(x, y);
    SendMessageA(window, WM_LBUTTONDOWN, MK_LBUTTON, pos);
    SendMessageA(window, WM_LBUTTONUP, 0, pos);
}

static void smoke_type_address(const char *address)
{
    while (*address) SendMessageA(g_edit, WM_CHAR, (unsigned char)*address++, 0);
    SendMessageA(g_edit, WM_CHAR, '\r', 0);
}

static int smoke_menu(HWND window)
{
    static uint32_t reading_rows[(TB_UI_MENU_Y + TB_UI_MENU_H - TB_UI_BODY_Y) * TB_WIDTH];
    const int x = TB_UI_MENU_X + 24;
    const LPARAM reading_row = MAKELPARAM(x, TB_UI_MENU_Y + 80);
    memcpy(reading_rows, g_view.pixels + TB_UI_BODY_Y * TB_WIDTH, sizeof(reading_rows));
    smoke_click(window, TB_UI_MENU_BUTTON_X + 16, TB_UI_MENU_BUTTON_Y + 16);
    if (!g_menu_open) return 40;
    SendMessageA(window, WM_MOUSEMOVE, 0, reading_row);
    if (g_menu_hot != TB_MENU_READING) return 41;
#ifdef TB_WIN32_PREVIEW
    {
        TbDibSurface preview = {0};
        const RECT full = {0, 0, TB_WIDTH, TB_HEIGHT};
        int result = 0;
        if (!dib_create(&preview, g_view.dc, TB_WIDTH, TB_HEIGHT)) {
            dib_destroy(&preview);
            return 42;
        }
        paint_view(preview.dc, &full);
        if (preview.pixels[TB_UI_MENU_Y * TB_WIDTH + TB_UI_MENU_X] != g_menu.pixels[0] ||
            memcmp(preview.pixels, g_view.pixels, (size_t)TB_UI_MENU_Y * TB_WIDTH * sizeof(*preview.pixels)) != 0 ||
            save_bmp_24(preview.pixels, TB_WIDTH, TB_HEIGHT, "menu_preview.bmp") != 0) {
            result = 43;
        }
        SendMessageA(window, WM_KEYDOWN, VK_ESCAPE, 0);
        paint_view(preview.dc, &g_menu_rect);
        {
            int y;
            for (y = g_menu_rect.top; y < g_menu_rect.bottom; ++y) {
                const size_t offset = (size_t)y * TB_WIDTH + TB_UI_MENU_X;
                if (memcmp(preview.pixels + offset, g_view.pixels + offset,
                           TB_UI_MENU_W * sizeof(*preview.pixels)) != 0) result = 44;
            }
        }
        dib_destroy(&preview);
        if (result) return result;
    }
#else
    SendMessageA(window, WM_KEYDOWN, VK_ESCAPE, 0);
#endif
    SendMessageA(window, WM_KEYDOWN, VK_ESCAPE, 1L << 30);
    if (g_menu_open || !IsWindow(window) ||
        memcmp(reading_rows, g_view.pixels + TB_UI_BODY_Y * TB_WIDTH, sizeof(reading_rows)) != 0)
        return 45;
    SendMessageA(window, WM_KEYDOWN, VK_APPS, 0);
    if (!g_menu_open) return 46;
    smoke_click(window, 43 + g_browser.count * 180, 68);
    if (g_menu_open || g_browser.count != 1) return 47;
    SendMessageA(window, WM_KEYDOWN, VK_APPS, 0);
    SendMessageA(window, WM_KILLFOCUS, 0, 0);
    if (g_menu_open) return 48;
    SendMessageA(window, WM_KEYDOWN, VK_APPS, 0);
    smoke_click(window, TB_UI_MENU_BUTTON_X + 16, TB_UI_MENU_BUTTON_Y + 16);
    if (g_menu_open) return 49;
    return 0;
}

static int smoke_menu_commands(HWND window)
{
    const int x = TB_UI_MENU_X + 24;
    const int last_tab = g_browser.active;
    SendMessageA(window, WM_KEYDOWN, VK_APPS, 0);
    smoke_click(window, x, TB_UI_MENU_Y + 18); /* Disabled New tab over tab strip. */
    if (!g_menu_open || g_menu_hot != TB_MENU_NONE || g_browser.active != last_tab ||
        g_browser.count != TB_MAX_TABS) return 50;
    smoke_click(window, x, TB_UI_MENU_Y + 69); /* Separator. */
    if (!g_menu_open) return 51;
    SendMessageA(window, WM_KEYDOWN, VK_DOWN, 0);
    if (g_menu_hot != TB_MENU_CLOSE) return 52;
    SendMessageA(window, WM_KEYDOWN, VK_RETURN, 0);
    if (g_menu_open || g_browser.count != TB_MAX_TABS - 1) return 53;
    SendMessageA(window, WM_KEYDOWN, VK_APPS, 0);
    smoke_click(window, x, TB_UI_MENU_Y + 18);
    if (g_menu_open || g_browser.count != TB_MAX_TABS || !g_editing) return 54;
    smoke_click(window, TB_UI_MENU_BUTTON_X + 16, TB_UI_MENU_BUTTON_Y + 16);
    smoke_click(window, x, TB_UI_MENU_Y + 112);
    if (g_menu_open || g_editing || g_visible_page != TB_PAGE_HELP) return 55;
    SendMessageA(window, WM_KEYDOWN, VK_APPS, 0);
    smoke_click(window, x, TB_UI_MENU_Y + 80);
    if (g_menu_open || g_visible_page != TB_PAGE_READING || !wait_view(window, 0, 1)) return 56;
    SendMessageA(window, WM_KEYDOWN, VK_APPS, 0);
    SendMessageA(window, WM_KEYDOWN, VK_UP, 0);
    if (g_menu_hot != TB_MENU_EXIT) return 57;
    SendMessageA(window, WM_KEYDOWN, VK_RETURN, 0);
    return IsWindow(window) ? 58 : 0;
}

static int smoke_interaction(HWND window)
{
    int i;
    if (!g_edit) return 20;
    SendMessageA(window, WM_MOUSEWHEEL, (WPARAM)MAKELONG(0, (WORD)-120), 0);
    if (!wait_view(window, 48, 1)) return 21;
    smoke_click(window, 223, 68);
    if (g_browser.count != 2 || g_browser.active != 1 ||
        g_visible_page != TB_PAGE_BLANK || !g_editing || GetFocus() != g_edit) return 22;
    smoke_type_address("https://");
    if (!g_notice || !g_editing || g_visible_page != TB_PAGE_BLANK ||
        tb_browser_tab(&g_browser)->count != 1) return 23;
    smoke_type_address("  ABOUT:HELP  ");
    if (g_notice || g_editing || g_visible_page != TB_PAGE_HELP ||
        tb_browser_tab(&g_browser)->count != 2) return 24;
    smoke_click(window, 193, 23);
    if (g_visible_page != TB_PAGE_BLANK) return 25;
    smoke_click(window, 234, 23);
    if (g_visible_page != TB_PAGE_HELP) return 26;
    smoke_click(window, 510, 23);
    smoke_type_address("about:reading");
    if (g_visible_page != TB_PAGE_READING || !wait_view(window, 0, 1)) return 27;
    smoke_click(window, 80, 68);
    if (g_browser.active != 0 || !wait_view(window, 48, 1)) return 28;
    smoke_click(window, 260, 68);
    if (g_browser.active != 1 || !wait_view(window, 0, 1)) return 29;
    smoke_click(window, 275, 23);
    if (!wait_view(window, 0, 1)) return 30;
    smoke_click(window, 510, 23);
    SendMessageA(g_edit, WM_CHAR, 'X', 0);
    SendMessageA(g_edit, WM_CHAR, 27, 0);
    if (g_editing || g_visible_page != TB_PAGE_READING) return 31;
    smoke_click(window, 363, 68);
    if (g_browser.count != 1 || !wait_view(window, 48, 1)) return 32;
    for (i = 1; i < TB_MAX_TABS; ++i) smoke_click(window, 43 + i * 180, 68);
    if (g_browser.count != TB_MAX_TABS || g_browser.active != TB_MAX_TABS - 1) return 33;
    smoke_click(window, 43 + TB_MAX_TABS * 180, 68);
    if (g_browser.count != TB_MAX_TABS) return 34;
    return smoke_menu_commands(window);
}

static int smoke_folio(HWND window)
{
    static uint32_t reference[TB_WIDTH * TB_VIEW_HEIGHT];
    uint32_t *view = g_view.pixels + TB_UI_BODY_Y * TB_WIDTH;
    const size_t size = sizeof(reference);
    const int limit = tb_folio_limit();
    int i, x, y;
    /* Start a separate tab, enter the address through the native EDIT control. */
    smoke_click(window, 223, 68);
    smoke_type_address("about:folio");
    if (g_visible_page != TB_PAGE_FOLIO || g_folio_y != 0 || g_editing) return 60;
    memcpy(reference, view, size);
#ifdef TB_WIN32_PREVIEW
    if (save_bmp_24(g_view.pixels, TB_WIDTH, TB_HEIGHT, "folio_top.bmp")) return 61;
#endif
    for (i = 0; i < 4; ++i)
        SendMessageA(window, WM_MOUSEWHEEL, (WPARAM)MAKELONG(0, (WORD)-120), 0);
    if (g_folio_y != 192) return 62;
    SendMessageA(window, WM_KEYDOWN, VK_END, 0);
    if (g_folio_y != limit || g_status_percent != 100) return 63;
#ifdef TB_WIN32_PREVIEW
    if (save_bmp_24(g_view.pixels, TB_WIDTH, TB_HEIGHT, "folio_end.bmp")) return 64;
#endif
    SendMessageA(window, WM_KEYDOWN, VK_HOME, 0);
    if (g_folio_y || memcmp(reference, view, size)) return 65;
    /* Compare strip updates in both directions against independent full draws. */
    for (i = 0; i < 32; ++i) {
        int at = (i * 151 + 37) % (limit+1);
        refresh_view(window, at, 1);
        tb_folio_draw(reference, -1, at);
        if (memcmp(reference, view, size)) return 66;
    }
    SendMessageA(window, WM_KEYDOWN, VK_END, 0);
    /* Use real client coordinates and exercise the half-open link boundary. */
    for (y = TB_UI_BODY_Y; y < TB_UI_STATUS_Y; ++y) {
        for (x = 0; x < TB_WIDTH; ++x)
            if (hit_control(x,y) == TB_HIT_FOLIO_READING) break;
        if (x < TB_WIDTH) break;
    }
    if (y == TB_UI_STATUS_Y || x == 0 || hit_control(x,y-1) == TB_HIT_FOLIO_READING) return 67;
#ifdef TB_WIN32_PREVIEW
    {
        int right = x, bottom = y;
        FILE *hits;
        while (right < TB_WIDTH && hit_control(right,y) == TB_HIT_FOLIO_READING) ++right;
        while (bottom < TB_UI_STATUS_Y && hit_control(x,bottom) == TB_HIT_FOLIO_READING) ++bottom;
        hits = fopen("folio_links.csv", "w");
        if (!hits) return 73;
        fprintf(hits, "%d,%d,%d,%d\n", x, y + limit - TB_UI_BODY_Y,
                right, bottom + limit - TB_UI_BODY_Y);
        if (fclose(hits)) return 73;
    }
#endif
    smoke_click(window, x-1, y);
    if (g_visible_page != TB_PAGE_FOLIO) return 68;
    smoke_click(window, x, y);
    if (g_visible_page != TB_PAGE_READING || !wait_view(window, 0, 1)) return 69;
    smoke_click(window, 193, 23);
    if (g_visible_page != TB_PAGE_FOLIO || g_folio_y != limit) return 70;
    smoke_click(window, 80, 68);
    smoke_click(window, 260, 68);
    if (g_visible_page != TB_PAGE_FOLIO || g_folio_y != limit) return 71;
    smoke_click(window, 363, 68);
    return g_browser.count == 1 && wait_view(window, 0, 1) ? 0 : 72;
}

static int smoke_test(HWND window)
{
    static uint32_t first_view[TB_WIDTH * TB_HEIGHT];
    int end;
    int evicted;
    int page;
    int menu_result;
    if (tb_test_isobmff() != 0) return 80;
    if (tb_test_fmp4_demux() != 0) return 81;
    if (!wait_view(window, 0, 1)) {
        return 2;
    }
    if (!g_ui_font_registered || !tb_ui_test_font(g_view.dc, g_view.pixels)) {
        return 13;
    }
    tb_ui_draw_ram(g_view.dc,g_view.pixels,80);
    if(g_view.pixels[751*TB_WIDTH+706]==0xffe74c3cu)return 74;
    tb_ui_draw_ram(g_view.dc,g_view.pixels,81);
    if(g_view.pixels[751*TB_WIDTH+744]!=0xffe74c3cu || g_view.pixels[751*TB_WIDTH+745]==0xffe74c3cu)return 75;
    tb_ui_draw_ram(g_view.dc,g_view.pixels,g_ram_load);
    memcpy(first_view, g_view.pixels, sizeof(first_view));
    if (first_view[0] != tb_ui_background() ||
        first_view[(size_t)TB_UI_BODY_Y * TB_WIDTH] != tb_ui_background() ||
        first_view[(size_t)TB_UI_STATUS_Y * TB_WIDTH] == tb_ui_background()) {
        return 11;
    }
#ifdef TB_WIN32_PREVIEW
    if (save_bmp_24(first_view, TB_WIDTH, TB_HEIGHT, "geometric_ui_preview.bmp") != 0) {
        return 12;
    }
#endif
    EnterCriticalSection(&g_worker.lock);
    end = max_scroll(g_worker.indexed_height);
    LeaveCriticalSection(&g_worker.lock);
    if (end < 4 * TB_BAND_HEIGHT) {
        return 3;
    }
    /* A single jump only needs three bands, which still fit beside the first
     * view, so walk the document to force the early bands out of the cache. */
    for (page = 0; page < 6 && page * TB_VIEW_HEIGHT < end; ++page) {
        SendMessageA(window, WM_KEYDOWN, VK_NEXT, 0);
        if (!wait_view(window, -1, 1)) {
            return 4;
        }
    }
    EnterCriticalSection(&g_worker.lock);
    evicted = !g_worker.writing && tb_band_cache_lookup(&g_bands, 0) == NULL;
    LeaveCriticalSection(&g_worker.lock);
    if (!evicted) {
        return 5;
    }
    SendMessageA(window, WM_KEYDOWN, VK_HOME, 0);
    if (!wait_view(window, 0, 1) ||
        memcmp(first_view, g_view.pixels, sizeof(first_view)) != 0) {
        return 6;
    }
    SendMessageA(window, WM_KEYDOWN, VK_END, 0);
    if (!wait_view(window, end, 1) || g_status_percent != 100) {
        return 7;
    }
    SendMessageA(window, WM_KEYDOWN, VK_HOME, 0);
    if (!wait_view(window, 0, 1) ||
        memcmp(first_view, g_view.pixels, sizeof(first_view)) != 0) {
        return 8;
    }
    SendMessageA(window, WM_MOUSEWHEEL, (WPARAM)MAKELONG(0, (WORD)-120), 0);
    if (!wait_view(window, 48, 1)) {
        return 9;
    }
    /* The heading must move with the article and stay out of the tabs. */
    if (memcmp(first_view, g_view.pixels,
               (size_t)TB_UI_BODY_Y * TB_WIDTH * sizeof(first_view[0])) != 0 ||
        memcmp(first_view + (size_t)(TB_UI_BODY_Y + 48) * TB_WIDTH,
               g_view.pixels + (size_t)TB_UI_BODY_Y * TB_WIDTH,
               (size_t)(TB_UI_STATUS_Y - TB_UI_BODY_Y - 48) * TB_WIDTH *
                   sizeof(first_view[0])) != 0) {
        return 14;
    }
    SendMessageA(window, WM_MOUSEWHEEL, (WPARAM)MAKELONG(0, 120), 0);
    if (!wait_view(window, 0, 1) ||
        memcmp(first_view, g_view.pixels, sizeof(first_view)) != 0) return 10;
    menu_result = smoke_folio(window);
    if (menu_result) return menu_result;
    menu_result = smoke_menu(window);
    if (menu_result) return menu_result;
    return smoke_interaction(window);
}
#endif

int WINAPI WinMain(HINSTANCE instance, HINSTANCE previous,
                   LPSTR command_line, int show_command)
{
    static const char class_name[] = "TimeBridgeMinimal98";
    WNDCLASSA window_class;
    HWND window;
    HDC reference;
    MSG message;
    BOOL result;
    int exit_code = 0;
    (void)previous;
    (void)command_line;
    (void)show_command;

    TB_TRACE("WinMain");
#ifdef TB_USE_MMX
    tb_mmx_init();
    TB_TRACE(tb_mmx_available ? "MMX enabled" : "MMX unavailable; using SWAR");
#endif
    reference = GetDC(NULL);
    if (reference == NULL) {
        TB_FAILURE("GetDC");
        return 1;
    }
    TB_TRACE("GetDC OK");
    result = dib_create(&g_view, reference, TB_WIDTH, TB_HEIGHT);
    if (!result) {
        TB_FAILURE("CreateDIBSection or compatible DC");
    }
    ReleaseDC(NULL, reference);
    if (!result) {
        dib_destroy(&g_view);
        return 1;
    }
    TB_TRACE("DIB OK");
    /* Draw the entire chrome before the first paint. */
    if (tb_ui_init(g_view.dc, g_view.pixels)) {
        TB_TRACE("embedded UI font OK");
#ifdef TB_WIN32_SMOKE_TEST
        g_ui_font_registered = 1;
#endif
    } else {
        TB_TRACE("using system UI font");
    }
    tb_browser_init(&g_browser);
    tb_ui_draw_splash(g_view.dc, g_view.pixels);
    TB_TRACE("splash drawn");
    memset(&window_class, 0, sizeof(window_class));
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.hCursor = LoadCursor(NULL, IDC_ARROW);
    window_class.lpszClassName = class_name;
    if (RegisterClassA(&window_class) == 0) {
        TB_FAILURE("RegisterClassA");
        tb_ui_shutdown();
        dib_destroy(&g_view);
        return 1;
    }
    TB_TRACE("class OK");
    window = CreateWindowExA(0, class_name, "TimeBridge", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN,
                             0, 0, TB_WIDTH, TB_HEIGHT, NULL, NULL, instance, NULL);
    if (window == NULL) {
        TB_FAILURE("CreateWindowExA");
        tb_ui_shutdown();
        dib_destroy(&g_view);
        return 1;
    }
    TB_TRACE("window OK");
    UpdateWindow(window);
    TB_TRACE("splash painted");
#ifdef TB_WIN32_PREVIEW
    if (save_bmp_24(g_view.pixels, TB_WIDTH, TB_HEIGHT, "splash_initial_preview.bmp") != 0) {
        DestroyWindow(window);
        tb_ui_shutdown();
        dib_destroy(&g_view);
        return 15;
    }
    tb_ui_update_splash(g_view.dc, g_view.pixels, 620, 1200);
    if (save_bmp_24(g_view.pixels, TB_WIDTH, TB_HEIGHT, "splash_progress_preview.bmp") != 0) {
        DestroyWindow(window);
        tb_ui_shutdown();
        dib_destroy(&g_view);
        return 16;
    }
    tb_ui_update_splash(g_view.dc, g_view.pixels, 0, TB_ETA_UNKNOWN);
#endif
    if (!dib_create(&g_menu, g_view.dc, TB_UI_MENU_W, TB_UI_MENU_H)) {
        TB_TRACE("menu DIB creation failed");
    }
    g_splash_start = GetTickCount();
    tb_eta_reset(&g_splash_eta);
    create_address_edit(window, instance);
    if (!g_edit) TB_TRACE("address EDIT creation failed");
    if (!start_document(window)) {
        TB_TRACE("start_document failed");
        exit_code = 1;
        KillTimer(window, TB_TIMER);
        g_timer_running = 0;
        stop_worker();
        finish_splash(window, 1);
        render_status(window, 0, 0, 1);
        InvalidateRect(window, NULL, FALSE);
#ifdef TB_WIN32_SMOKE_TEST
        DestroyWindow(window);
#endif
    } else {
        TB_TRACE("start_document OK");
#ifdef TB_WIN32_SMOKE_TEST
        exit_code = smoke_test(window);
        if (IsWindow(window)) DestroyWindow(window);
        /* Nothing else will post WM_QUIT on this path, so the process would
         * otherwise sit in GetMessage forever and never report its result.
         * The result also goes to a file: a GUI child would hold the parent's
         * stdio pipe open and make an automated run look like a hang. */
        PostQuitMessage(0);
        {
            FILE *report = fopen("smoke_result.txt", "w");
            if (report != NULL) {
                fprintf(report, "%d\n", exit_code);
                fclose(report);
            }
        }
#endif
    }
#ifdef TB_AUTO_DEBUG
    if(!exit_code && IsWindow(window))tb_debug_start(window,debug_draw);
#endif
    while ((result = GetMessageA(&message, NULL, 0, 0)) > 0) {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    if (result < 0) {
        DestroyWindow(window);
        exit_code = 1;
    }
    dib_destroy(&g_address_strip);
    if (g_edit_brush) DeleteObject(g_edit_brush);
    tb_ui_shutdown();
    dib_destroy(&g_menu);
    dib_destroy(&g_view);
#ifdef TB_AUTO_DEBUG
    if(g_debug_result)exit_code=1;
#endif
    return exit_code;
}
