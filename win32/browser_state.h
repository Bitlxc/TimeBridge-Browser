#ifndef TB_BROWSER_STATE_H
#define TB_BROWSER_STATE_H

#define TB_VIEWPORT_WIDTH 1024
#define TB_MAX_TABS 5
#define TB_HISTORY_LIMIT 16
#define TB_ADDRESS_LIMIT 8192
#define TB_SCROLL_FRESH (-1) /* new web visit: honor an incoming fragment, if any */

typedef enum { TB_PAGE_READING, TB_PAGE_BLANK, TB_PAGE_HELP, TB_PAGE_FOLIO, TB_PAGE_WEB } TbPage;

typedef struct {
    TbPage page;
    int scroll;
    char url[TB_ADDRESS_LIMIT+1];
    unsigned document_id;
    unsigned range_at,range_stamp;
    int same_origin_search;
} TbVisit;

typedef struct {
    TbVisit visits[TB_HISTORY_LIMIT];
    int count;
    int current;
} TbTab;

typedef struct {
    TbTab tabs[TB_MAX_TABS];
    int count;
    int active;
} TbBrowser;

void tb_browser_init(TbBrowser *browser);
TbTab *tb_browser_tab(TbBrowser *browser);
TbVisit *tb_browser_visit(TbBrowser *browser);
int tb_browser_new(TbBrowser *browser);
void tb_browser_close(TbBrowser *browser, int index);
void tb_browser_open(TbBrowser *browser, TbPage page);
const char *tb_visit_address(const TbVisit *visit);
void tb_browser_open_url(TbBrowser *browser, const char *url);
void tb_browser_follow_link(TbBrowser *browser, const char *url);
void tb_browser_next_range(TbBrowser *browser,unsigned at,unsigned stamp);
void tb_browser_section(TbBrowser *browser,int before,int after);
int tb_browser_history(TbBrowser *browser, int delta);
const char *tb_page_address(TbPage page);
int tb_page_parse(const char *text, TbPage *page);

#endif
