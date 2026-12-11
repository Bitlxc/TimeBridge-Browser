#include "geometric_ui.h"
#include "author_css.h"
#include "folio.h"
#include "ui_font/aa_text.h"
#include "ui_font/ui_font.h"
#include "../src/progress_bar.h"
#include "../demo/ui_assets.inc"

/* Numeric pixels are 0xAARRGGBB. Their x86 byte order is BGRA. */
typedef struct {
    uint32_t background, surface, hover, line, active_line;
    uint32_t ink, dim, point, active, system, amber, rose;
} TbUiTheme;

#if TB_UI_THEME == TB_THEME_ELEGANT_GRAY
static const TbUiTheme theme = {
    0xFFFAFBFCu, 0xFFF4F6F8u, 0xFFEEF1F4u, 0xFFDDE1E6u, 0xFF4A5568u,
    0xFF3A4149u, 0xFF646E7Bu, 0xFF7A8B99u, 0xFF5D7A8Cu, 0xFF90A8A4u,
    0xFFB8A992u, 0xFFB39B9Bu
};
#elif TB_UI_THEME == TB_THEME_PINK_GREEN
static const TbUiTheme theme = {
    0xFFFDFCFBu, 0xFFF7F5F3u, 0xFFF1EDE9u, 0xFFE8E5E3u, 0xFF8B7E77u,
    0xFF3D3935u, 0xFF71655Eu, 0xFFD4A5A5u, 0xFFB88989u, 0xFF7A9B77u,
    0xFFC9B299u, 0xFFB88989u
};
#else
#error Unsupported TB_UI_THEME
#endif

static HFONT regular;
static HFONT reader_font;
static HFONT reader_sizes[TB_READER_FONT_MAX-TB_READER_FONT_MIN+1];
static HFONT brand;
static HFONT headline;
static int chinese;

uint32_t tb_ui_background(void) { return theme.background; }
HFONT tb_ui_reader_font(void) { return reader_font ? reader_font : regular; }
HFONT tb_ui_reader_font_size(unsigned size)
{
    HFONT base=tb_ui_reader_font();
    if(size==TB_READER_FONT_SIZE || size<TB_READER_FONT_MIN || size>TB_READER_FONT_MAX)return base;
    HFONT *cached=reader_sizes+(size-TB_READER_FONT_MIN);
    if(!*cached && base){
        LOGFONTA font;
        if(GetObjectA(base,sizeof(font),&font)){
            font.lfHeight=-(LONG)size;
            *cached=CreateFontIndirectA(&font);
        }
    }
    return *cached?*cached:base;
}
uint32_t tb_ui_grid_line(void){return theme.line;}
uint32_t tb_ui_code_bg(void) { return theme.hover; }
uint32_t tb_ui_ink(void) { return theme.ink; }
HFONT tb_ui_font(void) { return regular; }

const char *tb_ui_localized(const char *english, const char *simplified)
{
    return chinese ? simplified : english;
}


static COLORREF colorref(uint32_t color)
{
    return RGB((color >> 16) & 255u, (color >> 8) & 255u, color & 255u);
}

void tb_ui_draw_scroll(HDC dc, int width, int height, int top, int size, int pressed)
{
    RECT background = {0, 0, width, height};
    RECT line = {width/2, 0, width/2+1, height};
    RECT thumb = {width/2-1, top, width/2+2, top+size};
    COLORREF old = SetBkColor(dc, colorref(theme.background));
    ExtTextOutA(dc, 0, 0, ETO_OPAQUE, &background, "", 0, NULL);
    SetBkColor(dc, colorref(theme.line));
    ExtTextOutA(dc, 0, 0, ETO_OPAQUE, &line, "", 0, NULL);
    SetBkColor(dc, colorref(pressed ? theme.active : theme.point));
    ExtTextOutA(dc, 0, 0, ETO_OPAQUE, &thumb, "", 0, NULL);
    SetBkColor(dc, old);
}

void tb_ui_selection_colors(HDC dc)
{
    SetTextColor(dc,colorref(theme.ink));
    SetBkColor(dc,TB_UI_THEME==TB_THEME_PINK_GREEN ? RGB(234,207,207) : RGB(201,215,227));
}

COLORREF tb_ui_edit_colors(HDC dc)
{
    const COLORREF background = colorref(theme.background);
    SetTextColor(dc, colorref(theme.ink));
    SetBkColor(dc, background);
    return background;
}

static HFONT create_ui_font(const char *face, int height, int weight)
{
    return CreateFontA(-height, 0, 0, 0, weight, FALSE, FALSE, FALSE,
                       chinese ? GB2312_CHARSET : ANSI_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                       NONANTIALIASED_QUALITY, DEFAULT_PITCH, face);
}

int tb_ui_init(HDC dc, uint32_t *pixels)
{
    const char *face;
    const int embedded = ui_font_embed_init();
    face = ui_font_face();
    chinese = GetACP() == 936;
    regular = create_ui_font(face ? face : (chinese ? "SimSun" : "Tahoma"), 12, FW_NORMAL);
    reader_font = create_ui_font(face ? face : (chinese ? "SimSun" : "Tahoma"), 20, FW_NORMAL);
    brand = create_ui_font(face ? face : "Tahoma", 14, FW_BOLD);
    headline = create_ui_font(face ? face : "Tahoma", 26, FW_BOLD);
    if (aa_prepare(dc)) {
        aa_attach(dc, pixels, TB_UI_WIDTH, TB_UI_HEIGHT, 100);
    }
    tb_folio_init(theme.background, theme.ink, theme.dim, theme.active_line);
    return embedded;
}

void tb_ui_shutdown(void)
{
    aa_shutdown();
    for(unsigned i=0;i<sizeof(reader_sizes)/sizeof(*reader_sizes);++i){
        if(reader_sizes[i])DeleteObject(reader_sizes[i]);
        reader_sizes[i]=NULL;
    }
    if (reader_font) DeleteObject(reader_font);
    reader_font = NULL;
    if (regular) DeleteObject(regular);
    if (brand) DeleteObject(brand);
    if (headline) DeleteObject(headline);
    headline = NULL;
    regular = NULL;
    brand = NULL;
    ui_font_embed_shutdown();
}

static void text(HDC dc, int x, int y, int w, int h, const char *label,
                 uint32_t color, HFONT font, UINT align)
{
    RECT box = {x, y, x + w, y + h};
    COLORREF ink = colorref(color);
    UINT fmt = DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS | align;
    if (!aa_text_rect(dc, label, -1, &box, font, ink, fmt)) {
        HGDIOBJ old = font ? SelectObject(dc, font) : NULL;
        int bk = SetBkMode(dc, TRANSPARENT);
        COLORREF old_ink = SetTextColor(dc, ink);
        DrawTextA(dc, label, -1, &box, fmt);
        GdiFlush();
        SetTextColor(dc, old_ink);
        SetBkMode(dc, bk);
        if (old && old != HGDI_ERROR) SelectObject(dc, old);
    }
}

static void dot(TbCanvas *c, int x, int y, int size, uint32_t color)
{
    RECT clip = {0, 0, TB_UI_WIDTH, TB_UI_HEIGHT};
    const uint8_t *alpha;
    switch (size) {
    case 6: alpha = tb_dot_6; break;
    case 8: alpha = tb_dot_8; break;
    case 10: alpha = tb_dot_10; break;
    case 12: alpha = tb_dot_12; break;
    case 16: alpha = tb_dot_16; break;
    default: return;
    }
    aa_blend_mask(c->pixels, TB_UI_WIDTH, TB_UI_HEIGHT, TB_UI_WIDTH,
                  x - size / 2, y - size / 2, alpha, size, size, color, &clip);
}

static void outline(TbCanvas *c, int x, int y, int w, int h,
                    uint32_t border, uint32_t fill)
{
    tb_fill_rect(c, x, y, w, h, border);
    tb_fill_rect(c, x + 1, y + 1, w - 2, h - 2, fill);
}

#define TB_SPLASH_CARD_Y 466
#define TB_SPLASH_FIRST_ROW_Y 475
#define TB_SPLASH_TRACK_HEIGHT 4

#if TB_UI_THEME == TB_THEME_PINK_GREEN
#define TB_SPLASH_SECOND UINT32_C(0xFF9BB899)
#define TB_SPLASH_CARD_COLOR UINT32_C(0xFFFAF9F8)
#else
#define TB_SPLASH_SECOND (theme.point)
#define TB_SPLASH_CARD_COLOR (theme.surface)
#endif

static const char *splash_system(void)
{
    OSVERSIONINFOA version = {0};
    version.dwOSVersionInfoSize = sizeof(version);
    if (GetVersionExA(&version) && version.dwPlatformId == VER_PLATFORM_WIN32_WINDOWS &&
        version.dwMajorVersion == 4) {
        if (version.dwMinorVersion == 10) {
            return LOWORD(version.dwBuildNumber) >= 2222 ? "Windows 98 SE" : "Windows 98";
        }
        if (version.dwMinorVersion == 90) return "Windows Me";
        if (version.dwMinorVersion == 0) return "Windows 95";
    }
    return "Windows";
}

static void splash_row(HDC dc, TbCanvas *canvas, int y, uint32_t point,
                       const char *label, const char *value)
{
    const int x = TB_UI_SPLASH_X;
    dot(canvas, x + 16, y + 10, 6, point);
    text(dc, x + 29, y, 100, 20, label, theme.dim, regular, DT_LEFT);
    text(dc, x + 130, y, TB_UI_SPLASH_WIDTH - 145, 20,
         value, theme.ink, regular, DT_RIGHT);
}

static uint32_t splash_gradient(uint32_t first, uint32_t last, unsigned int step)
{
    uint32_t result = UINT32_C(0xFF000000);
    unsigned int shift;
    for (shift = 0; shift <= 16; shift += 8) {
        const uint32_t a = (first >> shift) & 255u;
        const uint32_t b = (last >> shift) & 255u;
        result |= ((a * (256u - step) + b * step + 128u) >> 8) << shift;
    }
    return result;
}

static void draw_loading_bar(TbCanvas *canvas,int x,int y,uint32_t permille)
{
    const uint32_t end = TB_UI_THEME == TB_THEME_PINK_GREEN ? TB_SPLASH_SECOND : theme.active;
    int width,column;
    if (permille > 1000u) permille = 1000u;
    width = (int)(permille * TB_UI_SPLASH_WIDTH / 1000u);
    tb_fill_rect(canvas, x, y, TB_UI_SPLASH_WIDTH, TB_SPLASH_TRACK_HEIGHT, theme.line);
    for (column = 0; column < width; ++column) {
        const unsigned int step = width > 1 ? (unsigned int)(column * 256 / (width - 1)) : 0;
        tb_fill_rect(canvas, x + column, y, 1, TB_SPLASH_TRACK_HEIGHT,
                     splash_gradient(theme.point, end, step));
    }
    tb_fill_rect(canvas, x, y, 1, 1, theme.background);
    tb_fill_rect(canvas, x, y + TB_SPLASH_TRACK_HEIGHT - 1, 1, 1, theme.background);
    tb_fill_rect(canvas, x + TB_UI_SPLASH_WIDTH - 1, y, 1, 1, theme.background);
    tb_fill_rect(canvas, x + TB_UI_SPLASH_WIDTH - 1, y + TB_SPLASH_TRACK_HEIGHT - 1,
                 1, 1, theme.background);
}

void tb_ui_update_splash(HDC dc, uint32_t *pixels, uint32_t permille, uint32_t eta_ms)
{
    const int x = TB_UI_SPLASH_X;
    const int y = TB_UI_SPLASH_UPDATE_TOP;
    TbCanvas canvas;
    char percent[8];
    char eta[24];

    tb_canvas_init(&canvas,pixels,TB_UI_WIDTH,TB_UI_HEIGHT,TB_UI_WIDTH);
    tb_fill_rect(&canvas,x,y,TB_UI_SPLASH_WIDTH,52,theme.background);
    draw_loading_bar(&canvas,x,y,permille);
    tb_format_percent(percent, sizeof(percent), permille);
    tb_format_eta(eta, sizeof(eta), eta_ms);
    text(dc, x, 389, 70, 34, percent, theme.ink, brand, DT_LEFT);
    text(dc, x + 103, 385, 161, 19, tb_ui_localized("Estimated time", "\xd4\xa4\xbc\xc6\xca\xb1\xbc\xe4"),
         theme.dim, regular, DT_RIGHT);
    text(dc, x + 103, 404, 161, 22, eta, theme.ink, regular, DT_RIGHT);
    tb_fill_rect(&canvas, x + 1, TB_SPLASH_FIRST_ROW_Y, TB_UI_SPLASH_WIDTH - 2, 20,
                 TB_SPLASH_CARD_COLOR);
    splash_row(dc, &canvas, TB_SPLASH_FIRST_ROW_Y, theme.point,
               tb_ui_localized("Startup", "\xb3\xf5\xca\xbc\xbb\xaf"),
               permille == 0 ? tb_ui_localized("Preparing", "\xd5\xfd\xd4\xda\xd7\xbc\xb1\xb8") :
               (permille < 1000u ? tb_ui_localized("Laying out page", "\xd5\xfd\xd4\xda\xc5\xc5\xb0\xe6") :
                tb_ui_localized("Preparing view", "\xd5\xfd\xd4\xda\xc9\xfa\xb3\xc9\xca\xd7\xc6\xc1")));
}

void tb_ui_draw_splash(HDC dc, uint32_t *pixels)
{
    const int x = TB_UI_SPLASH_X;
    TbCanvas canvas;
    MEMORYSTATUS memory = {0};
    char memory_label[24] = "--";
    memory.dwLength = sizeof(memory);
    GlobalMemoryStatus(&memory);
    if (memory.dwTotalPhys != 0) {
        const unsigned long megabytes = (unsigned long)(memory.dwTotalPhys >> 20);
        wsprintfA(memory_label, memory.dwTotalPhys == 0xffffffffu ? ">= %lu MB" : "%lu MB",
                  megabytes);
    }
    tb_canvas_init(&canvas, pixels, TB_UI_WIDTH, TB_UI_HEIGHT, TB_UI_WIDTH);
    tb_fill_rect(&canvas, 0, 0, TB_UI_WIDTH, TB_UI_HEIGHT, theme.background);
    dot(&canvas, 492, 240, 12, theme.point);
    dot(&canvas, 512, 240, 16, TB_SPLASH_SECOND);
    dot(&canvas, 532, 240, 12, theme.point);
    text(dc, x, 261, TB_UI_SPLASH_WIDTH, 42, "TIMEBRIDGE", theme.ink, headline, DT_CENTER);
    text(dc, x, 309, TB_UI_SPLASH_WIDTH, 23, "LIGHTWEIGHT BROWSER ENGINE",
         theme.dim, regular, DT_CENTER);
    outline(&canvas, x, TB_SPLASH_CARD_Y, TB_UI_SPLASH_WIDTH, 80,
            theme.line, TB_SPLASH_CARD_COLOR);
    splash_row(dc, &canvas, 498, TB_SPLASH_SECOND,
               tb_ui_localized("System", "\xcf\xb5\xcd\xb3"), splash_system());
    splash_row(dc, &canvas, 521, theme.point,
               tb_ui_localized("Memory", "\xc4\xda\xb4\xe6"), memory_label);
    tb_ui_update_splash(dc, pixels, 0, TB_ETA_UNKNOWN);
}

static void nav_button(TbCanvas *canvas, int x, int direction, uint32_t color)
{
    int step;
    const int y = 23;
    if (direction != 0) {
        tb_fill_rect(canvas, x - 6, y, 13, 1, color);
        for (step = 1; step < 5; ++step) {
            int dx = direction * (6 - step);
            tb_fill_rect(canvas, x + dx, y - step, 1, 1, color);
            tb_fill_rect(canvas, x + dx, y + step, 1, 1, color);
        }
    } else {
        /* Open circular arrow on a 13px grid, with a clockwise arrowhead. */
        tb_fill_rect(canvas, x - 2, y - 5, 5, 1, color);
        tb_fill_rect(canvas, x - 4, y - 4, 2, 1, color);
        tb_fill_rect(canvas, x - 5, y - 3, 1, 2, color);
        tb_fill_rect(canvas, x - 6, y - 1, 1, 3, color);
        tb_fill_rect(canvas, x - 5, y + 2, 1, 2, color);
        tb_fill_rect(canvas, x - 4, y + 4, 2, 1, color);
        tb_fill_rect(canvas, x - 2, y + 5, 5, 1, color);
        tb_fill_rect(canvas, x + 3, y + 4, 2, 1, color);
        tb_fill_rect(canvas, x + 5, y + 2, 1, 2, color);
        tb_fill_rect(canvas, x + 3, y - 4, 2, 1, color);
        tb_fill_rect(canvas, x + 5, y - 5, 1, 4, color);
        tb_fill_rect(canvas, x + 2, y - 2, 4, 1, color);
    }
}

static int tab_x(int index)
{
    return 20 + index * 180;
}

int tb_ui_hit(const TbBrowser *browser, int x, int y)
{
    if (y >= 7 && y < 40 && x >= 173 && x < 296) {
        const TbTab *tab = &browser->tabs[browser->active];
        if (x < 214) return tab->current > 0 ? TB_HIT_BACK : TB_HIT_NONE;
        if (x < 255) return tab->current + 1 < tab->count ? TB_HIT_FORWARD : TB_HIT_NONE;
        return TB_HIT_REFRESH;
    }
    if (y >= 6 && y < 42 && x >= TB_UI_ADDRESS_X && x < TB_UI_ADDRESS_X + TB_UI_ADDRESS_W)
        return TB_HIT_ADDRESS;
    if (y >= TB_UI_MENU_BUTTON_Y && y < TB_UI_MENU_BUTTON_BOTTOM &&
        x >= TB_UI_MENU_BUTTON_X && x < TB_UI_MENU_BUTTON_RIGHT) return TB_HIT_MENU;
    if (y >= TB_UI_TOP_HEIGHT && y < TB_UI_BODY_Y && x >= tab_x(0)) {
        int index = (x - tab_x(0)) / 180;
        if (index < browser->count) {
            int relative = x - tab_x(index);
            if (relative >= 154 && relative < 174 && y >= 57 && y < 80)
                return TB_HIT_CLOSE + index;
            return TB_HIT_TAB + index;
        }
        if (browser->count < TB_MAX_TABS && y >= 55 && y < 81 &&
            x >= tab_x(browser->count) + 11 && x < tab_x(browser->count) + 37)
            return TB_HIT_NEW;
    }
    return TB_HIT_NONE;
}

static uint32_t control_fill(int id, int hot, int pressed, uint32_t normal)
{
    if (id == hot) return id == pressed ? theme.line : theme.hover;
    return normal;
}

enum { MENU_INSET = 5, MENU_ROW_HEIGHT = 30 };

static const struct {
    const char *label, *simplified, *shortcut;
    int y;
} menu_rows[TB_MENU_COUNT] = {
    {"New tab", "\xd0\xc2\xbd\xa8\xb1\xea\xc7\xa9\xd2\xb3", "Ctrl+T", 5},
    {"Close tab", "\xb9\xd8\xb1\xd5\xb1\xea\xc7\xa9\xd2\xb3", "Ctrl+W", 35},
    {"Reading demo", "\xd4\xc4\xb6\xc1\xd1\xdd\xca\xbe", NULL, 73},
    {"Help", "\xb0\xef\xd6\xfa", NULL, 103},
    {"Exit TimeBridge", "\xcd\xcb\xb3\xf6 TimeBridge", NULL, 141},
};

int tb_ui_menu_enabled(TbMenuItem item, int tab_count)
{
    return item >= TB_MENU_NEW && item < TB_MENU_COUNT &&
           (item != TB_MENU_NEW || tab_count < TB_MAX_TABS);
}

TbMenuItem tb_ui_menu_hit(int x, int y)
{
    int i;
    x -= TB_UI_MENU_X;
    y -= TB_UI_MENU_Y;
    if (x < MENU_INSET || x >= TB_UI_MENU_W - MENU_INSET) return TB_MENU_NONE;
    for (i = 0; i < TB_MENU_COUNT; ++i) {
        if (y >= menu_rows[i].y && y < menu_rows[i].y + MENU_ROW_HEIGHT)
            return (TbMenuItem)i;
    }
    return TB_MENU_NONE;
}

void tb_ui_draw_menu(HDC dc, uint32_t *pixels, int tab_count,
                     TbMenuItem hot, TbMenuItem pressed,
                     HDC view_dc, uint32_t *view_pixels)
{
    TbCanvas canvas;
    const int aa = aa_ready();
    int i;
    tb_canvas_init(&canvas, pixels, TB_UI_MENU_W, TB_UI_MENU_H, TB_UI_MENU_W);
    outline(&canvas, 0, 0, TB_UI_MENU_W, TB_UI_MENU_H, theme.line, theme.background);
    if (aa) aa_attach(dc, pixels, TB_UI_MENU_W, TB_UI_MENU_H, 100);
    for (i = 0; i < TB_MENU_COUNT; ++i) {
        const int y = menu_rows[i].y;
        const int enabled = tb_ui_menu_enabled((TbMenuItem)i, tab_count);
        if (i == TB_MENU_READING || i == TB_MENU_EXIT)
            tb_fill_rect(&canvas, 15, y - 4, TB_UI_MENU_W - 30, 1, theme.line);
        if (enabled && i == (int)hot) {
            tb_fill_rect(&canvas, MENU_INSET, y, TB_UI_MENU_W - 2 * MENU_INSET,
                         MENU_ROW_HEIGHT, i == (int)pressed ? theme.line : theme.hover);
            tb_fill_rect(&canvas, MENU_INSET, y + 7, 2, MENU_ROW_HEIGHT - 14, theme.active);
        }
        text(dc, 16, y, menu_rows[i].shortcut ? 129 : TB_UI_MENU_W - 32, MENU_ROW_HEIGHT,
             tb_ui_localized(menu_rows[i].label, menu_rows[i].simplified),
             enabled ? theme.ink : theme.dim, regular, DT_LEFT);
        if (menu_rows[i].shortcut)
            text(dc, 152, y, TB_UI_MENU_W - 168, MENU_ROW_HEIGHT, menu_rows[i].shortcut,
                 theme.dim, regular, DT_RIGHT);
    }
    if (aa) aa_attach(view_dc, view_pixels, TB_UI_WIDTH, TB_UI_HEIGHT, 100);
}

static const char *tab_label(TbPage page)
{
    if (page == TB_PAGE_READING) return chinese ? "\xd4\xc4\xb6\xc1" : "Reading";
    if (page == TB_PAGE_WEB) return chinese ? "\xcd\xf8\xd2\xb3" : "Web page";
    if (page == TB_PAGE_FOLIO) return chinese ? "\xd7\xd6\xd0\xce\xd1\xf9\xd5\xc5" : "Type specimen";
    if (page == TB_PAGE_HELP) return chinese ? "\xb0\xef\xd6\xfa" : "Help";
    return chinese ? "\xd0\xc2\xb1\xea\xc7\xa9\xd2\xb3" : "New tab";
}

void tb_ui_draw_chrome(HDC dc, uint32_t *pixels, const TbBrowser *browser,
                       int hot, int pressed, int editing, int menu_open)
{
    const TbTab *tab = &browser->tabs[browser->active];
    int i;
    TbCanvas c;
    tb_canvas_init(&c, pixels, TB_UI_WIDTH, TB_UI_HEIGHT, TB_UI_WIDTH);
    tb_fill_rect(&c, 0, 0, TB_UI_WIDTH, TB_UI_TOP_HEIGHT, theme.background);
    tb_fill_rect(&c, 0, TB_UI_TOP_HEIGHT - 2, TB_UI_WIDTH, 2, theme.line);
    dot(&c, 23, 24, 6, theme.point);
    dot(&c, 33, 24, 8, TB_UI_THEME == TB_THEME_PINK_GREEN ? theme.system : theme.point);
    dot(&c, 43, 24, 6, theme.point);
    text(dc, 55, 0, 111, 46, "TIMEBRIDGE", theme.ink, brand, DT_LEFT);
    tb_fill_rect(&c, 172, 7, 124, 33, theme.line);
    for (i = 0; i < 3; ++i) {
        int enabled = i == 0 ? tab->current > 0 :
                      (i == 1 ? tab->current + 1 < tab->count : 1);
        tb_fill_rect(&c, 173 + i * 41, 8, 40, 31,
                     control_fill(TB_HIT_BACK + i, hot, pressed, theme.background));
        nav_button(&c, 193 + i * 41, i == 2 ? 0 : (i == 0 ? -1 : 1),
                   enabled ? theme.ink : theme.point);
    }
    outline(&c, TB_UI_ADDRESS_X, 6, TB_UI_ADDRESS_W, 36,
            editing || hot == TB_HIT_ADDRESS ? theme.active : theme.line, theme.background);
    if (editing) {
        outline(&c, TB_UI_ADDRESS_X + 1, 7, TB_UI_ADDRESS_W - 2, 34,
                theme.active, theme.background);
    }
    /* A paper icon identifies an internal page without implying HTTPS. */
    outline(&c, 325, 18, 9, 12, theme.dim, theme.background);
    tb_fill_rect(&c, 327, 22, 5, 1, theme.dim);
    tb_fill_rect(&c, 327, 25, 4, 1, theme.dim);
    if (!editing) {
        text(dc, TB_UI_EDIT_X, 7, TB_UI_EDIT_W, 34,
             tb_visit_address(&tab->visits[tab->current]), theme.ink, regular, DT_LEFT);
    }
    if (menu_open) {
        outline(&c, TB_UI_MENU_BUTTON_X, TB_UI_MENU_BUTTON_Y,
                TB_UI_MENU_BUTTON_RIGHT - TB_UI_MENU_BUTTON_X,
                TB_UI_MENU_BUTTON_BOTTOM - TB_UI_MENU_BUTTON_Y, theme.line, theme.hover);
    } else {
        tb_fill_rect(&c, TB_UI_MENU_BUTTON_X, TB_UI_MENU_BUTTON_Y,
                     TB_UI_MENU_BUTTON_RIGHT - TB_UI_MENU_BUTTON_X,
                     TB_UI_MENU_BUTTON_BOTTOM - TB_UI_MENU_BUTTON_Y,
                     control_fill(TB_HIT_MENU, hot, pressed, theme.background));
    }
    dot(&c, 975, 24, 6, theme.point);
    dot(&c, 985, 24, 6, theme.active);
    dot(&c, 995, 24, 6, theme.point);

    tb_fill_rect(&c, 0, TB_UI_TOP_HEIGHT, TB_UI_WIDTH, TB_UI_TAB_HEIGHT, theme.surface);
    tb_fill_rect(&c, 0, TB_UI_BODY_Y - 1, TB_UI_WIDTH, 1, theme.line);
    for (i = 0; i < browser->count; ++i) {
        const TbTab *item = &browser->tabs[i];
        int x = tab_x(i);
        int active = i == browser->active;
        int row;
        tb_fill_rect(&c, x, 48, 179, 39, control_fill(TB_HIT_TAB + i, hot, pressed,
                     active ? theme.background : theme.surface));
        if (active) tb_fill_rect(&c, x, 85, 179, 2, theme.active);
        tb_fill_rect(&c, x + 179, 48, 1, 39, theme.line);
        dot(&c, x + 16, 68, active ? 8 : 6, active ? theme.active : theme.point);
        text(dc, x + 28, 51, 122, 35, tab_label(item->visits[item->current].page),
             active ? theme.ink : theme.dim, regular, DT_LEFT);
        if (hot == TB_HIT_CLOSE + i)
            tb_fill_rect(&c, x + 154, 57, 20, 23,
                         control_fill(TB_HIT_CLOSE + i, hot, pressed, theme.surface));
        for (row = 0; row < 7; ++row) {
            tb_fill_rect(&c, x + 160 + row, 65 + row, 1, 1, theme.dim);
            tb_fill_rect(&c, x + 166 - row, 65 + row, 1, 1, theme.dim);
        }
    }
    if (browser->count < TB_MAX_TABS) {
        int x = tab_x(browser->count) + 11;
        outline(&c, x, 55, 26, 26, theme.line,
                control_fill(TB_HIT_NEW, hot, pressed, theme.surface));
        tb_fill_rect(&c, x + 8, 67, 10, 1, theme.dim);
        tb_fill_rect(&c, x + 12, 63, 1, 9, theme.dim);
    }
}

void tb_ui_draw_reading_intro(HDC dc, uint32_t *pixels, int scroll)
{
    const int offset = TB_UI_BODY_Y - scroll;
    const int x = TB_UI_READING_X;
    const int state = SaveDC(dc);
    TbCanvas canvas;
    if (!state) return;
    IntersectClipRect(dc, 0, TB_UI_BODY_Y, TB_UI_WIDTH, TB_UI_STATUS_Y);
    tb_canvas_init(&canvas, pixels, TB_UI_WIDTH, TB_UI_HEIGHT, TB_UI_WIDTH);
    if (offset + 38 >= TB_UI_BODY_Y) {
        tb_fill_rect(&canvas, x, offset + 38, 32, 2, theme.active);
    }
    text(dc, x, offset + 60, TB_UI_READING_W, 45, "A Quiet Reading Window",
         theme.ink, headline, DT_LEFT);
    if (offset + 128 >= TB_UI_BODY_Y) {
        tb_fill_rect(&canvas, x, offset + 128, TB_UI_READING_W, 1, theme.line);
    }
    RestoreDC(dc, state);
}

/* Draw only the content card; the address bar stays interactive. */
void tb_ui_draw_loading(HDC dc,uint32_t *pixels,const TbLoadProgress *p)
{
    TbCanvas c;
    char count[32], eta[24];
    const int x=TB_UI_SPLASH_X;
    const char *stage;
    tb_canvas_init(&c,pixels,TB_UI_WIDTH,TB_UI_HEIGHT,TB_UI_WIDTH);
    if(p->total)draw_loading_bar(&c,x,374,p->ready*1000u/p->total);
    else {
        unsigned step=p->motion<=16?p->motion:32-p->motion;
        draw_loading_bar(&c,x,374,0);
        tb_fill_rect(&c,x+(int)(step*(TB_UI_SPLASH_WIDTH-40)/16),374,40,TB_SPLASH_TRACK_HEIGHT,TB_SPLASH_SECOND);
    }
    if(p->bar_only)return;
    tb_fill_rect(&c,x,276,TB_UI_SPLASH_WIDTH,78,theme.background);
    dot(&c,492,290,12,theme.point);
    dot(&c,512,290,16,TB_SPLASH_SECOND);
    dot(&c,532,290,12,theme.point);
    text(dc,x,310,TB_UI_SPLASH_WIDTH,38,"TIMEBRIDGE",theme.ink,headline,DT_CENTER);

    outline(&c,x,398,TB_UI_SPLASH_WIDTH,66,theme.line,TB_SPLASH_CARD_COLOR);
    if (p->phase==TB_LOAD_ASSETS) {
        wsprintfA(count,"%u / %u",p->ready,p->total);
        stage=count;
    } else if(p->phase==TB_LOAD_BYTES){
        wsprintfA(count,"%u%%",p->ready);stage=count;
    } else {
        stage=p->phase==TB_LOAD_LAYOUT ? tb_ui_localized("Laying out page","\xd5\xfd\xd4\xda\xc5\xc5\xb0\xe6") : tb_ui_localized("Loading page","\xd5\xfd\xd4\xda\xbc\xd3\xd4\xd8\xcd\xf8\xd2\xb3");
    }
    splash_row(dc,&c,406,theme.point,p->phase==TB_LOAD_ASSETS ? tb_ui_localized("Assets ready","\xcb\xd8\xb2\xc4\xd2\xd1\xbe\xcd\xd0\xf7") : tb_ui_localized("Page","\xcd\xf8\xd2\xb3"),stage);
    tb_format_eta(eta,sizeof(eta),p->eta);
    splash_row(dc,&c,434,TB_SPLASH_SECOND,"ETA",p->eta==TB_ETA_UNKNOWN ? tb_ui_localized("Not yet known","\xd4\xdd\xce\xde\xb9\xc0\xbc\xc6") : eta);
}

void tb_ui_draw_local(HDC dc, uint32_t *pixels, TbPage page)
{
    TbCanvas c;
    tb_canvas_init(&c, pixels, TB_UI_WIDTH, TB_UI_HEIGHT, TB_UI_WIDTH);
    tb_fill_rect(&c, 0, TB_UI_BODY_Y, TB_UI_WIDTH, TB_UI_STATUS_Y - TB_UI_BODY_Y,
                 theme.background);
    if (page != TB_PAGE_HELP) return;
    text(dc, TB_UI_READING_X, 147, TB_UI_READING_W, 45,
         tb_ui_localized("TimeBridge Help", "TimeBridge \xb0\xef\xd6\xfa"), theme.ink, headline, DT_LEFT);
    tb_fill_rect(&c, TB_UI_READING_X, 216, TB_UI_READING_W, 1, theme.line);
    text(dc, TB_UI_READING_X, 234, TB_UI_READING_W, 28,
         tb_ui_localized("about:reading    Open the reading page", "about:reading    \xb4\xf2\xbf\xaa\xd4\xc4\xb6\xc1\xd2\xb3"),
         theme.ink, regular, DT_LEFT);
    text(dc, TB_UI_READING_X, 266, TB_UI_READING_W, 28,
         tb_ui_localized("about:blank       Open a blank page", "about:blank       \xb4\xf2\xbf\xaa\xbf\xd5\xb0\xd7\xd2\xb3"),
         theme.ink, regular, DT_LEFT);
    text(dc, TB_UI_READING_X, 292, TB_UI_READING_W, 28,
         tb_ui_localized("about:folio       Open the type specimen", "about:folio       \xb4\xf2\xbf\xaa\xd7\xd6\xd0\xce\xd1\xf9\xd5\xc5"),
         theme.ink, regular, DT_LEFT);
    text(dc, TB_UI_READING_X, 330, TB_UI_READING_W, 28,
         tb_ui_localized("Ctrl+L    Address      Ctrl+T    New tab      Ctrl+W    Close tab",
                         "Ctrl+L    \xb5\xd8\xd6\xb7\xc0\xb8      Ctrl+T    \xd0\xc2\xbd\xa8\xb1\xea\xc7\xa9      Ctrl+W    \xb9\xd8\xb1\xd5\xb1\xea\xc7\xa9"),
         theme.dim, regular, DT_LEFT);
    text(dc, TB_UI_READING_X, 362, TB_UI_READING_W, 28,
         tb_ui_localized("Alt+Left / Alt+Right    Back / Forward      F5    Refresh",
                         "Alt+Left / Alt+Right    \xba\xf3\xcd\xcb\xd3\xeb\xc7\xb0\xbd\xf8      F5    \xcb\xa2\xd0\xc2"),
         theme.dim, regular, DT_LEFT);
    text(dc, TB_UI_READING_X, 406, TB_UI_READING_W, 28,
         tb_ui_localized("Open an http:// or https:// address to read online", "\xd4\xda\xb5\xd8\xd6\xb7\xc0\xb8\xca\xe4\xc8\xeb\x20\x68\x74\x74\x70\x3a\x2f\x2f\x20\xbb\xf2\x20\x68\x74\x74\x70\x73\x3a\x2f\x2f\x20\xcd\xf8\xd6\xb7\xbf\xc9\xd4\xda\xcf\xdf\xd4\xc4\xb6\xc1"), theme.ink, regular, DT_LEFT);
}

void tb_ui_draw_ram(HDC dc, uint32_t *pixels, int load)
{
    TbCanvas c;
    char label[16];
    tb_canvas_init(&c,pixels,TB_UI_WIDTH,TB_UI_HEIGHT,TB_UI_WIDTH);
    tb_fill_rect(&c,TB_UI_RAM_X,TB_UI_STATUS_Y+1,TB_UI_RAM_RIGHT-TB_UI_RAM_X,TB_UI_STATUS_HEIGHT-1,theme.surface);
    if(load<0 || load>100)return;
    wsprintfA(label,"RAM %d%%",load);
    text(dc,TB_UI_RAM_X,737,74,31,label,theme.dim,regular,DT_RIGHT);
    tb_fill_rect(&c,706,751,48,2,theme.line);
    tb_fill_rect(&c,706,751,(48*load+50)/100,2,load>80?0xffe74c3cu:theme.system);
}

void tb_ui_draw_layout_status(HDC dc,uint32_t *pixels,int percent,uint32_t eta)
{
    TbCanvas c;
    tb_canvas_init(&c,pixels,TB_UI_WIDTH,TB_UI_HEIGHT,TB_UI_WIDTH);
    tb_fill_rect(&c,TB_UI_LAYOUT_X,TB_UI_STATUS_Y+1,TB_UI_LAYOUT_RIGHT-TB_UI_LAYOUT_X,
                 TB_UI_STATUS_HEIGHT-1,theme.surface);
    if(percent<0)return;
    char percent_text[8],eta_text[24],details[40];
    tb_format_percent(percent_text,sizeof(percent_text),(unsigned)percent*10u);
    tb_format_eta(eta_text,sizeof(eta_text),eta);
    wsprintfA(details,"%s   ETA %s",percent_text,eta_text);
    text(dc,TB_UI_LAYOUT_X,737,54,31,tb_ui_localized("Layout","\xba\xf3\xd0\xf8\xc5\xc5\xb0\xe6"),theme.dim,regular,DT_LEFT);
    tb_draw_bar(&c,832,750,64,3,(unsigned)percent*10u,theme.line,theme.active);
    text(dc,902,737,TB_UI_LAYOUT_RIGHT-902,31,details,theme.dim,regular,DT_RIGHT);
}

void tb_ui_draw_status(HDC dc, uint32_t *pixels, unsigned int percent,
                       int ready, int failed, TbPage page, const char *notice)
{
    TbCanvas c;
    char value[8];
    const char *label;
    tb_canvas_init(&c, pixels, TB_UI_WIDTH, TB_UI_HEIGHT, TB_UI_WIDTH);
    tb_fill_rect(&c, 0, TB_UI_STATUS_Y, TB_UI_WIDTH, TB_UI_STATUS_HEIGHT, theme.surface);
    tb_fill_rect(&c, 0, TB_UI_STATUS_Y, TB_UI_WIDTH, 1, theme.line);
    if (notice) label = notice;
    else if (failed) label = tb_ui_localized("Could not open the page", "\xce\xde\xb7\xa8\xb4\xf2\xbf\xaa\xd2\xb3\xc3\xe6");
    else if (!ready) label = tb_ui_localized("Opening page...", "\xd5\xfd\xd4\xda\xd4\xd8\xc8\xeb\xd2\xb3\xc3\xe6");
    else if (page == TB_PAGE_FOLIO) label = tb_ui_localized("Offline type specimen", "\xc0\xeb\xcf\xdf\xd7\xd6\xd0\xce\xd1\xf9\xd5\xc5");
    else if (page == TB_PAGE_READING) label = tb_ui_localized("Offline reading", "\xc0\xeb\xcf\xdf\xd4\xc4\xb6\xc1");
    else return;
    dot(&c, 24, 752, (failed || notice) ? 8 : 6,
        failed ? theme.rose : (ready && !notice ? theme.system : theme.amber));
    text(dc, 37, 737, TB_UI_RAM_X-45, 31, label, theme.dim, regular, DT_LEFT);
    if (notice || failed || (page != TB_PAGE_READING && page != TB_PAGE_FOLIO)) return;
    if (percent > 100) percent = 100;
    tb_format_percent(value, sizeof(value), percent * 10u);
    text(dc, 772, 737, 76, 31,
         ready ? tb_ui_localized("Read", "\xd4\xc4\xb6\xc1\xbd\xf8\xb6\xc8") : tb_ui_localized("Loading", "\xd4\xd8\xc8\xeb\xbd\xf8\xb6\xc8"),
         theme.dim, regular, DT_RIGHT);
    tb_fill_rect(&c, 861, 750, 90, 3, theme.line);
    tb_fill_rect(&c, 861, 750, (int)(90u * percent / 100u), 3, theme.active);
    text(dc, 956, 737, 48, 31, value, theme.dim, regular, DT_RIGHT);
}

#ifdef TB_WIN32_SMOKE_TEST
/* The old rasteriser dropped the ellipsis when the final glyph did not fit.
 * Draw a clipped run in blank chrome, then restore the same pixels. */
int tb_ui_test_font(HDC dc, uint32_t *pixels)
{
    RECT clip = {400, 52, 412, 84};
    TbCanvas canvas;
    int x, y, drew;
    int ink = 0;
    int outside_clean = 1;
    tb_canvas_init(&canvas, pixels, TB_UI_WIDTH, TB_UI_HEIGHT, TB_UI_WIDTH);
    drew = aa_text_rect(dc, " W", 2, &clip, regular, RGB(0, 0, 0),
                         DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
    for (y = clip.top; y < clip.bottom; ++y) {
        for (x = clip.left - 2; x < clip.right + 2; ++x) {
            if (pixels[y * TB_UI_WIDTH + x] != theme.surface) {
                if (x >= clip.left && x < clip.right) ink = 1;
                else outside_clean = 0;
            }
        }
    }
    tb_fill_rect(&canvas, clip.left - 2, clip.top, 16, 32, theme.surface);
    return drew && ink && outside_clean;
}
#endif
