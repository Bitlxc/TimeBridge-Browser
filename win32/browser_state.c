#include "browser_state.h"

#include <string.h>

static const char *const addresses[] = {"about:reading", "about:blank", "about:help", "about:folio"};

static void init_tab(TbTab *tab, TbPage page)
{
    tab->current = 0;
    tab->count = 1;
    tab->visits[0] = (TbVisit){.page=page};
}

void tb_browser_init(TbBrowser *browser)
{
    browser->count = 1;
    browser->active = 0;
    init_tab(&browser->tabs[0], TB_PAGE_READING);
}

TbTab *tb_browser_tab(TbBrowser *browser)
{
    return &browser->tabs[browser->active];
}

TbVisit *tb_browser_visit(TbBrowser *browser)
{
    TbTab *tab = tb_browser_tab(browser);
    return &tab->visits[tab->current];
}

int tb_browser_new(TbBrowser *browser)
{
    if (browser->count == TB_MAX_TABS) return 0;
    browser->active = browser->count++;
    init_tab(tb_browser_tab(browser), TB_PAGE_BLANK);
    return 1;
}

void tb_browser_close(TbBrowser *browser, int index)
{
    if (index < 0 || index >= browser->count) return;
    if (browser->count == 1) {
        init_tab(&browser->tabs[0], TB_PAGE_BLANK);
        return;
    }
    --browser->count;
    memmove(&browser->tabs[index], &browser->tabs[index + 1],
            (size_t)(browser->count - index) * sizeof(browser->tabs[0]));
    if (browser->active > index || browser->active == browser->count) {
        --browser->active;
    }
}

static void append_visit(TbBrowser *browser, TbPage page)
{
    TbTab *tab = tb_browser_tab(browser);
    if (tab->current == TB_HISTORY_LIMIT - 1) {
        memmove(tab->visits, tab->visits + 1,
                (TB_HISTORY_LIMIT - 1u) * sizeof(tab->visits[0]));
        --tab->current;
    }
    ++tab->current;
    tab->visits[tab->current] = (TbVisit){.page=page};
    tab->count = tab->current + 1;
}

/* Section jumps create history positions, not a second network document. */
void tb_browser_section(TbBrowser *browser,int before,int after)
{
    TbVisit v=*tb_browser_visit(browser);
    if (v.page!=TB_PAGE_WEB || before==after) return;
    tb_browser_visit(browser)->scroll=before;
    append_visit(browser,TB_PAGE_WEB); v.scroll=after; *tb_browser_visit(browser)=v;
}

void tb_browser_open(TbBrowser *browser, TbPage page)
{
    if (tb_browser_visit(browser)->page != page) append_visit(browser, page);
}

void tb_browser_open_url(TbBrowser *browser, const char *url)
{
    TbVisit *visit = tb_browser_visit(browser);
    if (strlen(url)>TB_ADDRESS_LIMIT) return;
    if (visit->page != TB_PAGE_WEB || strcmp(visit->url,url)) {
        append_visit(browser,TB_PAGE_WEB);
        TbVisit *next=tb_browser_visit(browser);
        strcpy(next->url,url);next->scroll=TB_SCROLL_FRESH;
    }
}

/* A link back to the referring article starts a new visit at the point
 * where the reader left that article. Keep Back/Forward history intact. */
void tb_browser_follow_link(TbBrowser *browser, const char *url)
{
    TbTab *tab = tb_browser_tab(browser);
    int scroll = TB_SCROLL_FRESH;
    if (strlen(url) > TB_ADDRESS_LIMIT) return;
    if (tab->visits[tab->current].page == TB_PAGE_WEB &&
        strcmp(tab->visits[tab->current].url, url) == 0) return;
    if (tab->current > 0) {
        const TbVisit *previous = &tab->visits[tab->current - 1];
        if (previous->page == TB_PAGE_WEB && strcmp(previous->url, url) == 0)
            scroll = previous->scroll;
    }
    tb_browser_open_url(browser, url);
    tb_browser_visit(browser)->scroll = scroll;
}

void tb_browser_next_range(TbBrowser *browser,unsigned at,unsigned stamp)
{
    tb_browser_visit(browser)->range_stamp=stamp;
    TbVisit visit=*tb_browser_visit(browser);
    append_visit(browser,TB_PAGE_WEB);
    visit.document_id=0;
    visit.scroll=TB_SCROLL_FRESH;
    visit.range_at=at;
    visit.range_stamp=stamp;
    *tb_browser_visit(browser)=visit;
}

const char *tb_visit_address(const TbVisit *visit)
{
    return visit->page==TB_PAGE_WEB ? visit->url : tb_page_address(visit->page);
}

int tb_browser_history(TbBrowser *browser, int delta)
{
    TbTab *tab = tb_browser_tab(browser);
    int target = tab->current + delta;
    if (target < 0 || target >= tab->count) return 0;
    tab->current = target;
    return 1;
}

const char *tb_page_address(TbPage page)
{
    return addresses[page];
}

int tb_page_parse(const char *text, TbPage *page)
{
    size_t length;
    int i;
    while (*text == ' ' || *text == '\t') ++text;
    length = strlen(text);
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t')) --length;
    for (i = 0; i < (int)(sizeof(addresses)/sizeof(addresses[0])); ++i) {
        size_t j;
        if (length != strlen(addresses[i])) continue;
        for (j = 0; j < length; ++j) {
            char c = text[j];
            if (c >= 'A' && c <= 'Z') c = (char)(c + 'a' - 'A');
            if (c != addresses[i][j]) break;
        }
        if (j == length) {
            *page = (TbPage)i;
            return 1;
        }
    }
    return 0;
}
