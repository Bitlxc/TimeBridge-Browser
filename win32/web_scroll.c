#include "web_scroll.h"
#include "web_view.h"
#include "article.h"
#include "flow_layout.h"
#include "geometric_ui.h"
#include "ui_font/aa_text.h"
#include <string.h>
#include <limits.h>

#define TRACK_WIDTH 12
#define VIEW_HEIGHT (TB_UI_STATUS_Y - TB_UI_BODY_Y - 60)
#define MIN_THUMB 24
#define WHEEL_MESSAGE 0x020a

static void blit_image(HDC dc,const RECT *dirty,const TbImageView *image,int x,int y);
static struct { const TbImageView *thumb; unsigned index,link; int line,invisible; } pictures[TB_ART_IMAGE_VIEWS];
static unsigned picture_count,image_links;
static HWND reader, track;
static WNDPROC original_proc;
static int line_height;
static UINT reader_acp;
static int unicode_reader,column_active;
void tb_scroll_widen(HWND edit)
{
    MoveWindow(edit,TB_UI_PAGE_X,TB_UI_BODY_Y+20,TB_UI_PAGE_W,VIEW_HEIGHT,FALSE);
    if(track)MoveWindow(track,TB_UI_PAGE_X+TB_UI_PAGE_W+2,TB_UI_BODY_Y+20,TRACK_WIDTH,VIEW_HEIGHT,FALSE);
}
void tb_scroll_column(HWND edit,const RECT *rect)
{
    /* GETRECT already included the original font margins. Do not add them
     * again when submitting the computed content box. No synthetic spaces. */
    SendMessageA(edit,EM_SETMARGINS,EC_LEFTMARGIN|EC_RIGHTMARGIN,0);
    SendMessageA(edit,EM_SETRECTNP,0,(LPARAM)rect);column_active=1;
}
static int page_lines, page_pixels, last_line, top_line, thumb_size, thumb_y;
static int grab = -1, menu_hidden;

static int clamp(int n, int max) { return n < 0 ? 0 : n > max ? max : n; }

/* Cache a quarter circle as row insets for paint and hit testing. */
#define STRIP_HEIGHT ((int)TB_READER_ROW_MAX)
static int corner(int radius,int w,int h,int y)
{
    static unsigned char inset[STRIP_HEIGHT/2+1][STRIP_HEIGHT/2],ready[STRIP_HEIGHT/2+1];
    int r=clamp(radius,clamp(w/2,h/2)),d=y<h-1-y?y:h-1-y;
    if(!r || d<0 || d>=r || r>STRIP_HEIGHT/2)return 0;
    if(!ready[r]){
        int cut=r;
        for(int j=0;j<r;++j){int dy=2*(r-j)-1;
            while(cut>0){int dx=2*(r-cut)+1;if(dx*dx+dy*dy>4*r*r)break;--cut;}
            inset[r][j]=(unsigned char)cut;}
        ready[r]=1;
    }
    return inset[r][d];
}
static int in_link(int x,int y,int a,int b,int height,const TbTextRun *run)
{
    a-=run->pad_left;b+=run->pad_right;
    int cut=corner(run->radius,b-a,height,y);
    return x>=a+cut && x<b-cut;
}
static void fill_span(uint32_t *row,int stride,int a,int b,int left,int right,uint32_t color)
{
    a=clamp(a,stride);b=clamp(b,stride);
    for(int i=a;i<b;++i)if(i<left || i>=right)row[i]=color;
}
static void paint_button(uint32_t *pixels,int stride,int pitch,int h,int a,int b,int radius,int bw,
                         uint32_t bg,uint32_t edge,int left,int right)
{
    if(!edge)bw=0;
    int w=b-a,r=clamp(radius,clamp(w/2,h/2));
    for(int y=0;y<h;++y){uint32_t *row=pixels+y*pitch;
        int cut=corner(r,w,h,y),l=a+cut,u=b-cut;
        if(bw && (2*bw>=w || y<bw || y>=h-bw)){fill_span(row,stride,l,u,left,right,edge);continue;}
        if(bw){int inner=bw+corner(clamp(r-bw,r),w-2*bw,h-2*bw,y-bw);
            fill_span(row,stride,l,a+inner,left,right,edge);fill_span(row,stride,b-inner,u,left,right,edge);
            l=a+inner;u=b-inner;}
        if(bg)fill_span(row,stride,l,u,left,right,bg);
    }
}

/* Published only on the UI thread; detached before a new worker starts. */
static const TbTextRun *runs;
static unsigned run_count,pressed_link,detail_focus,detail_count;
/* First mapped offset for each action, stored in document Tab order. */
static struct {unsigned short action,offset;} detail_keys[TB_ART_DISCLOSURES];
static int down_x,down_y;
static uint32_t palette[TB_CSS_COLORS];
/* Cheap luma guard for the static reader when an author's backdrop was not painted. */
static int luma(uint32_t c){return (77*((c>>16)&255)+150*((c>>8)&255)+29*(c&255))>>8;}
static uint32_t readable(uint32_t ink,uint32_t bg){
    int a=luma(ink),b=luma(bg),d=a-b;
    if(d>=48 || d<=-48)return ink;
    return b>=128?tb_ui_ink():0xffffffffu;
}
void tb_scroll_runs(const TbTextRun *p,unsigned n,const uint32_t *colors,unsigned nc,unsigned disclosures){
    runs=p;run_count=n;pressed_link=detail_focus=detail_count=0;
    if(nc)memcpy(palette,colors,nc*sizeof(*colors));
    if(!disclosures)return;
    uint32_t seen=0;
    for(unsigned i=0;i<n;++i){
        unsigned link=p[i].link-TB_WEB_DISCLOSURE_ACTION-1u;
        if(link>=TB_ART_DISCLOSURES || (seen&(UINT32_C(1)<<link)))continue;
        seen|=UINT32_C(1)<<link;
        detail_keys[detail_count].action=p[i].link;
        detail_keys[detail_count++].offset=p[i].begin;
    }
}
static const TbGridRow *grid_rows;static unsigned grids;
static const TbGridTracks *grid_tracks;
void tb_scroll_grid(const TbGridRow *rows,unsigned n,const TbGridTracks *tracks){grid_rows=rows;grids=n;grid_tracks=tracks;}

/* Render the grid from the same track positions that produced text stops.
 * A carried cell's top/bottom edge is absent, but its sides continue. */
static void span_grid(const TbGridRow *grid,uint32_t *strip,int stride,int height,int w,uint32_t edge)
{
    if(!w)return;
    const TbGridTracks *tracks=grid_tracks+grid->tracks-1;
    const TbGridRow *next=grid+1;
    unsigned after=0;
    if(next<grid_rows+grids && next->tracks==grid->tracks)after=next->cover;
    for(unsigned c=0;c<tracks->used;++c){
        int l=clamp(tracks->x[c],w),r=c+1==tracks->used?w:clamp(tracks->x[c+1],w);
        if(!(grid->cover&(1u<<c)))for(int j=l;j<r;++j)strip[j]=edge;
        if(!(after&(1u<<c)))for(int j=l;j<r;++j)strip[(height-1)*stride+j]=edge;
        if(c && l && l<w && (grid->edges&(1u<<c)))for(int y=0;y<height;++y)strip[y*stride+l-1]=edge;
    }
    for(int y=0;y<height;++y)strip[y*stride]=strip[y*stride+w-1]=edge;
}
static const TbGridRow *grid_at(unsigned at){unsigned a=0,b=grids;while(a<b){unsigned m=(a+b)/2;if(grid_rows[m].at<=at)a=m+1;else b=m;}
    if(!a)return NULL;
    const TbGridRow *r=grid_rows+a-1;return r->width && (r->at==at || (r->divider && at<r->end))?r:NULL;}
static unsigned first_run(unsigned index)
{
    unsigned a=0,b=run_count;while(a<b){unsigned m=a+(b-a)/2;if(runs[m].end<=index)a=m+1;else b=m;}return a;
}
/* The end insertion point can already belong to the next soft-wrapped row.
 * Use measured width for that one boundary, EDIT positions everywhere else. */
static int run_x(HWND w,int at,int index,int length,int width,int x)
{
    if(at<=index)return 0;
    if(at>=index+length)return width;
    LRESULT pos=SendMessageA(w,EM_POSFROMCHAR,(WPARAM)at,0);
    return pos==-1?width:clamp((short)LOWORD(pos)-x,width);
}
/* Font extents alone do not include native tab expansion. Use the position
 * of the last whole character plus its advance for selection/link bounds. */
static void tab_extent(HWND w,HDC dc,int at,int x,int n,const void *text,SIZE *extent){
    int j=n-1;if(j<0)return;SIZE tail={0};
    if(unicode_reader){const WCHAR *s=text;if(j && s[j]>=0xdc00 && s[j]<=0xdfff)--j;
        GetTextExtentPoint32W(dc,s+j,n-j,&tail);}
    else{const char *s=text;int last=0;for(int i=0;i<n;){last=i;i+=IsDBCSLeadByteEx(reader_acp,(BYTE)s[i]) && i+1<n?2:1;}j=last;
        GetTextExtentPoint32A(dc,s+j,n-j,&tail);}
    LRESULT last=SendMessageA(w,EM_POSFROMCHAR,at+j,0);if(last!=-1)extent->cx=(short)LOWORD(last)-x+tail.cx;
}
static int native_image_x(const RECT *rect,const TbImageView *image)
{
    if(image->w<=32 && image->h<=32)return rect->left;
    return column_active?rect->left+(rect->right-rect->left-(int)image->w)/2:(TB_UI_READING_W-(int)image->w)/2;
}
static unsigned hit_image(HWND w,int px,int py)
{
    if(!image_links)return 0;
    RECT r;SendMessageA(w,EM_GETRECT,0,(LPARAM)&r);
    if(py<r.top || py>=r.bottom)return 0;
    if(tb_flow_count()){
        LRESULT pt=SendMessageA(w,EM_CHARFROMPOS,0,MAKELPARAM(px,py));
        if(pt==-1)return 0;
        int line=HIWORD(pt),x,dy;unsigned link,part=0;
        const TbImageView *image=tb_flow_picture(line,part,&x,&dy,&link);
        if(!image)return 0;
        int y=r.top+tb_flow_offset(tb_flow_y(line))-tb_flow_offset((int)SendMessageA(w,EM_GETFIRSTVISIBLELINE,0,0));
        do{
            if(px>=x && px<x+(int)image->w && py>=y+dy && py<y+dy+(int)image->h)return link;
        }while((image=tb_flow_picture(line,++part,&x,&dy,&link))!=NULL);
        return 0;
    }
    int first=(int)SendMessageA(w,EM_GETFIRSTVISIBLELINE,0,0);
    for(unsigned i=0;i<picture_count;++i)if(!pictures[i].invisible && pictures[i].link && pictures[i].line>=0){
        const TbImageView *image=pictures[i].thumb;
        int y=r.top+(pictures[i].line-first)*line_height;
        if(py<y || py>=y+(int)image->h)continue;
        int x=native_image_x(&r,image);
        if(px>=x && px<x+(int)image->w)return pictures[i].link;
    }
    return 0;
}
static unsigned hit_text(HWND w,int px,int py)
{
    if(!run_count || px<0 || py<0)return 0;
    if(column_active){RECT r;SendMessageA(w,EM_GETRECT,0,(LPARAM)&r);if(px<r.left || px>=r.right)return 0;}
    LRESULT pt=SendMessageA(w,EM_CHARFROMPOS,0,MAKELPARAM(px,py));int line=HIWORD(pt);
    int index=(int)SendMessageA(w,EM_LINEINDEX,line,0);
    if(index<0)return 0;
    LRESULT pos=SendMessageA(w,EM_POSFROMCHAR,index,0);int x=(short)LOWORD(pos),y=(short)HIWORD(pos);
    int height=tb_flow_count()?tb_flow_row_height(line):line_height;
    if(pos==-1 || py<y || py>=y+height)return 0;
    if(tb_flow_count()){
        int stop=index+tb_flow_length(line);
        for(unsigned k=first_run((unsigned)index);k<run_count && runs[k].begin<stop;++k){
            TbTextRun hit=runs[k];
            if(!hit.link)continue;
            int a=tb_flow_x(line,hit.begin),b=tb_flow_glyph_end(line,hit.end);
            if(tb_flow_positioned(line)){
                int left,right;tb_flow_padding(line,hit.begin,hit.end,&left,&right);
                hit.pad_left=(unsigned short)left;hit.pad_right=(unsigned short)right;
                if(hit.begin<index || hit.end>stop)hit.radius=0;
            }else{
                if(!tb_flow_label(line))hit.pad_left=hit.pad_right=0;
            }
            if(in_link(px,py-y,a,b,height,&hit))return hit.link;}
        return 0;}
    if(px<x)return 0;
    /* Plain prose dominates hover traffic. Skip GDI measurement unless a
     * navigable run intersects this native row. */
    int stop=index+(int)SendMessageA(w,EM_LINELENGTH,index,0);
    unsigned first=first_run((unsigned)index);
    while(first<run_count && runs[first].begin<stop && !runs[first].link)++first;
    if(first==run_count || runs[first].begin>=stop)return 0;
    union {WORD cap;char a[512];WCHAR u[256];} text;int len;SIZE extent={0};
    HDC dc=GetDC(w);if(!dc)return 0;
    HGDIOBJ old=SelectObject(dc,tb_ui_reader_font());
    if(unicode_reader){text.cap=256;len=(int)SendMessageW(w,EM_GETLINE,line,(LPARAM)text.u);GetTextExtentPoint32W(dc,text.u,len,&extent);}
    else {text.cap=512;len=(int)SendMessageA(w,EM_GETLINE,line,(LPARAM)text.a);GetTextExtentPoint32A(dc,text.a,len,&extent);}
    if(unicode_reader){for(int j=0;j<len;++j)if(text.u[j]=='\t'){tab_extent(w,dc,index,x,len,text.u,&extent);break;}}
    else if(memchr(text.a,'\t',(size_t)len))tab_extent(w,dc,index,x,len,text.a,&extent);
    SelectObject(dc,old);ReleaseDC(w,dc);
    for(unsigned k=first;k<run_count && runs[k].begin<index+len;++k) {
        int a=run_x(w,runs[k].begin,index,len,extent.cx,x),b=run_x(w,runs[k].end,index,len,extent.cx,x);
        TbTextRun hit=runs[k];hit.pad_left=hit.pad_right=0;
        if(hit.link && in_link(px-x,py-y,a,b,height,&hit))return hit.link;
    }return 0;
}
static unsigned article_action(HWND w,int px,int py)
{
    unsigned link=hit_image(w,px,py);
    return link?link:hit_text(w,px,py);
}
static void update_top(void)
{
    int old = thumb_y;
    if (!reader || !track) return;
    int previous=top_line;
    top_line = (int)SendMessageA(reader, EM_GETFIRSTVISIBLELINE, 0, 0);
    if(previous!=top_line)tb_web_picture_scrolled(top_line);
    int current=tb_flow_height()?tb_flow_offset(clamp(top_line,last_line)):clamp(top_line,last_line);
    int range=tb_flow_height()?tb_flow_offset(last_line):last_line;
    thumb_y=range?current*(VIEW_HEIGHT-thumb_size)/range:0;
    if (thumb_y != old) InvalidateRect(track, NULL, FALSE);
}

int tb_scroll_at_end(void)
{
    if(!reader || !track || tb_flow_pending())return 0;
    update_top();
    return top_line>=last_line;
}

void tb_scroll_step(int lines)
{
    int target;
    if(lines>=65535)tb_web_finish_layout();
    if (!reader || !last_line) return;
    update_top();
    target = clamp(top_line + lines, last_line);
    SendMessageA(reader, EM_LINESCROLL, 0, target-top_line);
    update_top();
}

static int page_target(int row,int direction)
{
    int dist=page_pixels-(tb_flow_offset(row+1)-tb_flow_offset(row));
    int next=tb_flow_row_at(tb_flow_offset(row)+direction*(dist>0?dist:1));
    if(next==row && direction>0 && row+1<tb_flow_height())++next;
    return next;
}
static void scroll_page(int direction)
{
    if(tb_flow_height())tb_scroll_step(page_target(top_line,direction)-top_line);
    else tb_scroll_step(direction*page_lines);
}
int tb_scroll_key(WPARAM key)
{
    if (!reader) return 0;
    switch (key) {
    case VK_TAB:
        if(!detail_count || !IsWindowVisible(reader))return 0;
        SetFocus(reader);
        SendMessageA(reader,WM_KEYDOWN,VK_TAB,0);
        break;
    case VK_UP: tb_scroll_step(-1); break;
    case VK_DOWN: tb_scroll_step(1); break;
    case VK_HOME: tb_scroll_step(-65535); break;
    case VK_END: tb_scroll_step(65535); break;
    case VK_PRIOR: scroll_page(-1); break;
    case VK_NEXT: scroll_page(1); break;
    default: return 0;
    }
    return 1;
}

void tb_scroll_menu(int open)
{
    menu_hidden = open;
    if (track) ShowWindow(track, last_line && !open ? SW_SHOWNA : SW_HIDE);
}

static void update_flow_range(void)
{
    int total=tb_flow_offset(tb_flow_height());
    last_line=total>page_pixels?tb_flow_row_at(total-page_pixels-1)+1:0;
    if(last_line>=tb_flow_height())last_line=tb_flow_height()-1;
    thumb_size=last_line?VIEW_HEIGHT*page_pixels/total:VIEW_HEIGHT;
}

void tb_scroll_extend(void)
{
    int previous_last=last_line;
    if(!reader || !track || !tb_flow_height())return;
    update_flow_range();
    if(thumb_size<MIN_THUMB)thumb_size=MIN_THUMB;
    update_top();
    tb_scroll_menu(menu_hidden);
    InvalidateRect(track,NULL,FALSE);
    if(top_line>=previous_last)InvalidateRect(reader,NULL,FALSE);
}

void tb_scroll_sync(void)
{
    RECT format;
    TEXTMETRICA metrics;
    HFONT old;
    HDC dc;
    int count;
    if (!reader || !track) return;
    dc = GetDC(reader);
    if (!dc) return;
    old = (HFONT)SelectObject(dc, tb_ui_reader_font());
    GetTextMetricsA(dc, &metrics);
    SelectObject(dc, old);
    ReleaseDC(reader, dc);
    SendMessageA(reader, EM_GETRECT, 0, (LPARAM)&format);
    line_height = metrics.tmHeight;
    page_pixels=format.bottom-format.top;
    page_lines=metrics.tmHeight?page_pixels/metrics.tmHeight:1;
    if (page_lines < 1) page_lines = 1;
    count = (int)SendMessageA(reader, EM_GETLINECOUNT, 0, 0);
    if(tb_flow_height())update_flow_range();
    else{
        last_line=count>page_lines?count-page_lines:0;
        thumb_size=last_line?VIEW_HEIGHT*page_lines/count:VIEW_HEIGHT;
    }
    if (thumb_size < MIN_THUMB) thumb_size = MIN_THUMB;
    update_top();
    tb_scroll_menu(menu_hidden);
    InvalidateRect(track, NULL, FALSE);
}

/* EDIT remains the authority for wraps, selection and scrolling. Overlay
 * only damaged visible rows, using one reusable top-down 32-bit strip. */
static void paint_rows(HWND edit, HDC dc, const RECT *dirty)
{
    static uint32_t scratch[TB_UI_PAGE_W * STRIP_HEIGHT];
    BITMAPINFO info = {0};
    RECT format, bounds, clip;
    DWORD start = 0, end = 0;
    int first, count, saved;
    if (!line_height || line_height > STRIP_HEIGHT || !aa_ready()) return;
    SendMessageA(edit, EM_GETRECT, 0, (LPARAM)&format);
    int stride=clamp(format.right-format.left,TB_UI_PAGE_W),flow=tb_flow_height();
    bounds=format;
    if(flow){
        RECT client;
        GetClientRect(edit,&client);
        bounds.left=client.left;bounds.right=client.right;
    }
    if (!stride || !IntersectRect(&clip,&bounds,dirty)) return;
    first = (int)SendMessageA(edit, EM_GETFIRSTVISIBLELINE, 0, 0);
    count = (int)SendMessageA(edit, EM_GETLINECOUNT, 0, 0);
    if (GetFocus() == edit) SendMessageA(edit, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = stride;
    info.bmiHeader.biHeight = -line_height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    saved = SaveDC(dc);
    if (!saved) return;
    SelectObject(dc,tb_ui_reader_font());
    IntersectClipRect(dc, clip.left, clip.top, clip.right, clip.bottom);
    int bottom=flow?tb_flow_height():count;
    int limit,origin=0;
    if(flow){
        origin=tb_flow_offset(first);
        first=tb_flow_row_at(origin+clip.top-format.top);
        limit=tb_flow_row_at(origin+clip.bottom-format.top-1)+1;
    }else limit=first+(clip.bottom-format.top+line_height-1)/line_height;
    if(bottom>limit)bottom=limit;
    if(flow && tb_flow_surfaces()){
        int dy=format.top-origin;
        unsigned char positioned[TB_ART_SURFACES];
        unsigned pending=0,n=tb_flow_surfaces();
        for(unsigned i=0;i<n+pending;++i){
            RECT r;
            int overlay;
            uint32_t color=tb_flow_surface_rect(i<n?i:positioned[i-n],&r,&overlay);
            if(!color)continue;
            r.top+=dy;r.bottom+=dy;
            if(!IntersectRect(&r,&r,&clip))continue;
            if(overlay && i<n){
                positioned[pending++]=(unsigned char)i;
                continue;
            }
            SetBkColor(dc,RGB((color>>16)&255,(color>>8)&255,color&255));
            ExtTextOutA(dc,0,0,ETO_OPAQUE,&r,"",0,NULL);
        }
    }
    for (int visual = first; visual < bottom; ++visual){
        int cell_top=0,cell_bottom=0,table_x=0,table_y=0,table_h=0,compose=0;
        uint32_t table_tint=0;
        int first_cell=flow?tb_flow_table_row(visual,&cell_top,&cell_bottom):-1;
        const TbGridRow *cell_grid=first_cell>=0?grid_at((unsigned)tb_flow_start(first_cell)):NULL;
        if(cell_grid && (cell_grid->edges&TB_GRID_WRAPPED)){
            /* Subcells clip ink to their own width but step by the full
             * table pitch. Compose and transfer only one strip per slice. */
            int w=cell_grid->width;
            table_x=tb_flow_origin(first_cell)-TB_CELL_INSET;
            table_y=format.top+tb_flow_offset(visual)-origin;
            table_h=tb_flow_offset(visual+1)-tb_flow_offset(visual);
            const TbGridTracks *tracks=grid_tracks+cell_grid->tracks-1;
            uint32_t surface=tb_flow_surface_color(first_cell);
            table_tint=cell_grid->header || cell_grid->shade?tb_ui_code_bg():surface?surface:tb_ui_background();
            uint32_t edge=tb_ui_grid_line();
            for(int j=0;j<w;++j)scratch[j]=table_tint;
            scratch[0]=scratch[w-1]=edge;
            for(unsigned c=1;c<tracks->used;++c)scratch[tracks->x[c]-1]=edge;
            for(int y=1;y<table_h;++y)memcpy(scratch+y*w,scratch,(size_t)w*sizeof(*scratch));
            compose=w;
        }else cell_grid=NULL;
        for(int slot=0,slots=flow?tb_flow_slot_count(visual):1;slot<slots;++slot){
        int line=flow?tb_flow_slot(visual,slot):visual;if(line<0)continue;
        /* A row may span several index intervals. Draw it only at its start,
         * except when starting a dirty clip partway through the row. */
        if(flow && visual!=first && tb_flow_y(line)!=visual)continue;
        union { WORD capacity; char text[512]; } buffer;
        int index,x,y,n,left=0,right=0,positioned=flow && tb_flow_positioned(line);
        int row_height=flow?tb_flow_row_height(line):line_height;
        int glyph_top=flow?tb_flow_glyph_top(line):0;
        uint32_t selected = 0, bg = tb_ui_background(), default_ink=tb_ui_ink();
        if(flow){uint32_t surface=tb_flow_surface_color(line);
            if(surface){bg=surface;default_ink=readable(default_ink,bg);}}
        if(flow){
            index=tb_flow_start(line);
            x=tb_flow_origin(line);
            y=format.top+tb_flow_offset(tb_flow_y(line))-origin;
        }else{
            index=(int)SendMessageA(edit,EM_LINEINDEX,line,0);
            LRESULT pos=SendMessageA(edit,EM_POSFROMCHAR,index,0);
            if(pos==-1)break;
            x=(short)LOWORD(pos);y=(short)HIWORD(pos);
        }
        if (y >= clip.bottom) break;
        if (y + row_height <= clip.top) continue;
        int image_x,dy;
        const TbImageView *image=flow?tb_flow_picture(line,0,&image_x,&dy,NULL):NULL;
        if(image){
            unsigned part=0;
            do{blit_image(dc,&clip,image,image_x,y+dy);}
            while((image=tb_flow_picture(line,++part,&image_x,&dy,NULL))!=NULL);
            continue;
        }
        HFONT font=flow?tb_flow_font(line):tb_ui_reader_font();
        info.bmiHeader.biHeight=-row_height;
        int lead=flow?tb_flow_leading(line):0;
        if(flow){stride=tb_flow_width(line)+lead;info.bmiHeader.biWidth=stride;}
        int pitch=compose?compose:stride;
        uint32_t *strip=scratch+(compose?x-lead-table_x:0);
        int native_len;SIZE extent={0};unsigned k0=first_run((unsigned)index);

        WCHAR wide[256];
        if (unicode_reader) {
            wide[0] = sizeof(wide)/sizeof(*wide);
            int chars = (int)SendMessageW(edit, EM_GETLINE, line, (LPARAM)wide);
            if (chars <= 0 || chars >= (int)(sizeof(wide)/sizeof(*wide))) continue;
            native_len=chars;if(!flow && (start!=end || (k0<run_count && runs[k0].begin<index+native_len)))GetTextExtentPoint32W(dc,wide,chars,&extent);
            n = WideCharToMultiByte(CP_UTF8, 0, wide, chars, buffer.text, sizeof(buffer.text), NULL, NULL);
        } else {
            buffer.capacity = sizeof(buffer.text);
            n = (int)SendMessageA(edit, EM_GETLINE, line, (LPARAM)buffer.text);
            native_len=n;if(!flow && n>0 && (start!=end || (k0<run_count && runs[k0].begin<index+native_len)))GetTextExtentPoint32A(dc,buffer.text,n,&extent);
        }
        if (n <= 0 || n >= (int)sizeof(buffer.text)) continue;
        if(flow)extent.cx=tb_flow_glyph_end(line,index+native_len)-x;
        int positions[256];
        if(positioned)for(int i=0;i<native_len;++i)positions[i]=tb_flow_x(line,index+i)-x;
        int tab_x[512];int has_tabs=memchr(buffer.text,'\t',(size_t)n)!=NULL;
        if(has_tabs){int u=0;
            for(int j=0;j<n;++j){unsigned char c=(unsigned char)buffer.text[j];
                if(c=='\t'){
                    if(flow)tab_x[j]=clamp(tb_flow_glyph_end(line,index+u+1)-x,stride);
                    else {LRESULT next=SendMessageA(edit,EM_POSFROMCHAR,index+u+1,0);
                        tab_x[j]=next==-1?stride:clamp((short)LOWORD(next)-x,stride);}
                }
                if(!unicode_reader || (c&0xc0)!=0x80)u+=unicode_reader && c>=0xf0?2:1;}
            /* Tabs have native advances rather than the font's tab glyph. */
            if(!flow)tab_extent(edit,dc,index,x,native_len,unicode_reader?(void*)wide:(void*)buffer.text,&extent);
        }
        if (start != end) {
            int next=line+1<count?(flow?tb_flow_start(line+1):(int)SendMessageA(edit,EM_LINEINDEX,line+1,0)):INT_MAX;
            if(end>(DWORD)index && start<(DWORD)next){
                if(flow){
                    left=tb_flow_x(line,(int)start)-x;
                    right=end>=(DWORD)next?stride:tb_flow_glyph_end(line,(int)end)-x;
                }else{
                    LRESULT a=start<=(DWORD)index?x:SendMessageA(edit,EM_POSFROMCHAR,start,0);
                    LRESULT b=end>=(DWORD)next?-1:SendMessageA(edit,EM_POSFROMCHAR,end,0);
                    if(a==-1)continue;
                    left=(short)LOWORD(a)-x;
                    if(b!=-1)right=(short)LOWORD(b)-x;
                    else if(end>=(DWORD)next)right=format.right-x;
                    else {
                        /* Native EOF has no following glyph. */
                        if(line+1!=count)continue;
                        right=extent.cx;
                    }
                }
                tb_ui_selection_colors(dc);
                COLORREF c = GetBkColor(dc);
                selected = RGB(GetBValue(c), GetGValue(c), GetRValue(c));
            }
        }
        if(start!=end && right>left){left+=lead;right+=lead;}
        const TbGridRow *grid=cell_grid?cell_grid:grids?grid_at((unsigned)index):NULL;
        if(!cell_grid && grid && (grid->edges&TB_GRID_WRAPPED))grid=NULL;
        if(compose){
            if(left<right)for(int row=0;row<row_height;++row)
                fill_span(strip+row*pitch,stride,left,right,0,0,selected);
        }else for(int col=0;col<stride;++col)
            strip[col]=col>=left && col<right?selected:(grid && (grid->header || grid->shade) && col<grid->width?tb_ui_code_bg():bg);
        /* Cache the visible intervals on this row for both paint passes. */
        static struct Slice {int l,r;unsigned begin,end,flags,link,pad_left,pad_right,border_width,radius;uint32_t background,border_color,ink,base;} slices[TB_ART_RUNS];unsigned count_s=0;
        uint32_t inks[512];int have_ink=0;
        int row_w=clamp(extent.cx,stride);
        for(unsigned k=k0;k<run_count && runs[k].begin<index+native_len;++k) {
            int l=positioned?tb_flow_x(line,runs[k].begin)-x:run_x(edit,runs[k].begin,index,native_len,row_w,x);
            int r=positioned?tb_flow_glyph_end(line,runs[k].end)-x:run_x(edit,runs[k].end,index,native_len,row_w,x);
            if(r<=l)continue;
            l+=lead;r+=lead;
            struct Slice sl={l,r,runs[k].begin,runs[k].end,runs[k].flags,runs[k].link,runs[k].pad_left,runs[k].pad_right,runs[k].border_width,runs[k].radius,runs[k].background,runs[k].border_color,0,0};
            if(sl.flags&TB_RUN_BUTTON){
                if(!sl.background)sl.background=tb_ui_code_bg();
                if(!sl.border_color)sl.border_color=tb_ui_grid_line();
                if(!sl.border_width)sl.border_width=1;
            }
            if(positioned){
                int pl,pr;tb_flow_padding(line,runs[k].begin,runs[k].end,&pl,&pr);
                sl.pad_left=(unsigned)pl;sl.pad_right=(unsigned)pr;
                if(runs[k].begin<index || runs[k].end>index+native_len)sl.radius=0;
            }else if(!flow || !tb_flow_label(line))sl.pad_left=sl.pad_right=0;
            unsigned slot=(runs[k].flags>>TB_RUN_COLOR_SHIFT)&0x7fu;
            sl.base=(sl.flags&TB_RUN_CODE)?tb_ui_code_bg():(sl.link || (sl.flags&TB_RUN_BUTTON)) && sl.background?sl.background:
                grid && (grid->header || grid->shade)?tb_ui_code_bg():bg;
            sl.ink=readable(slot?palette[slot-1]:default_ink,sl.base);
            slices[count_s++]=sl;
            if(slot || sl.ink!=default_ink){if(!have_ink){for(int i=0;i<native_len;++i)inks[i]=default_ink;have_ink=1;}
                for(int i=clamp((int)runs[k].begin-index,native_len);i<clamp((int)runs[k].end-index,native_len);++i)inks[i]=sl.ink;}
        }
        if(!compose)for(int row=1;row<row_height;++row)
            memcpy(strip+row*pitch,strip,stride*sizeof(*strip));
        for(unsigned j=0;j<count_s;++j){struct Slice sl=slices[j];
            if((sl.link || (sl.flags&TB_RUN_BUTTON)) && (sl.background || (sl.border_width && sl.border_color)))
                paint_button(strip,stride,pitch,row_height,sl.l-(int)sl.pad_left,sl.r+(int)sl.pad_right,
                             sl.radius,sl.border_width,sl.background,sl.border_color,left,right);
            if(sl.flags&TB_RUN_CODE)for(int row=0;row<row_height;++row)
                fill_span(strip+row*pitch,stride,sl.l,sl.r,left,right,tb_ui_code_bg());
        }
        if(!have_ink && right>left && default_ink!=tb_ui_ink()){
            have_ink=1;for(int i=0;i<native_len;++i)inks[i]=default_ink;
        }
        if(have_ink && start!=end){for(int i=0;i<native_len;++i)if((DWORD)(index+i)>=start && (DWORD)(index+i)<end)inks[i]=tb_ui_ink();}
        for(unsigned j=0;j<count_s;++j)if(slices[j].flags&TB_RUN_INVISIBLE){
            int a=clamp((int)(slices[j].begin-index),native_len),b=clamp((int)(slices[j].end-index),native_len);
            if(!have_ink){for(int i=0;i<native_len;++i)inks[i]=default_ink;have_ink=1;}
            for(int i=a;i<b;++i)inks[i]=UINT32_MAX;
        }
        if (aa_reader_tabs(strip+glyph_top*pitch, stride, pitch, row_height-glyph_top, buffer.text, n,
                          reader_acp, font, default_ink,have_ink?inks:NULL,unicode_reader,has_tabs?tab_x:NULL,lead,
                          positioned?positions:NULL)) {
            /* Embolden coverage by one pixel without changing native advances. */
            for(unsigned j=0;j<count_s;++j){struct Slice sl=slices[j];
                unsigned slot=((sl.flags>>TB_RUN_COLOR_SHIFT)&0x7fu) || sl.ink!=tb_ui_ink() || sl.base!=tb_ui_background();
                uint32_t ink=sl.ink;
                if(sl.flags&TB_RUN_BOLD){
                    /* In colored text the darkest pixel need not have the most coverage.
                     * Compare on the channel with the largest ink/background contrast. */
                    uint32_t base=sl.base,mask=0;
                    int best=0,bright=0;
                    if(slot)for(unsigned shift=0;shift<24;shift+=8){int d=(int)((ink>>shift)&255)-(int)((base>>shift)&255);
                        int diff=d<0?-d:d;if(diff>best){best=diff;mask=255u<<shift;bright=d>0;}}
                    for(int row=0;row<row_height;++row){uint32_t *a=strip+row*pitch;
                        for(int col=sl.r-1;col>sl.l;--col){if(col==left || col==right)continue;
                            int take=slot && (col<left || col>=right)?(bright?(a[col-1]&mask)>(a[col]&mask):(a[col-1]&mask)<(a[col]&mask)):a[col-1]<a[col];
                            if(take)a[col]=a[col-1];}}}
                if(sl.link && !(sl.flags&TB_RUN_BUTTON))for(int col=sl.l;col<sl.r;++col)strip[(row_height-glyph_top-2)*pitch+col]=(col>=left && col<right)?tb_ui_ink():ink;
            }
            if(grid && !cell_grid){int w=clamp(grid->width,stride);uint32_t edge=tb_ui_grid_line();
                if(grid->tracks)span_grid(grid,strip,stride,row_height,w,edge);
                else{
                    for(int j=0;j<w;++j){if(index==grid->at)strip[j]=edge;if(!grid->divider || index+native_len>=grid->end)strip[(row_height-1)*stride+j]=edge;}
                    for(int j=0;j<row_height && w;++j){strip[j*stride]=strip[j*stride+w-1]=edge;
                        if(grid->divider && grid->divider<w)strip[j*stride+grid->divider-1]=edge;}
                    for(int j=0;j<n;++j)if(buffer.text[j]=='\t' && (j+1==n || buffer.text[j+1]!='\t') && tab_x[j]>0 && tab_x[j]<w){
                        for(int k=0;k<row_height;++k)strip[k*stride+tab_x[j]-1]=edge;}
                }
            }
            if(!compose)SetDIBitsToDevice(dc,x-lead,y,stride,row_height,0,0,0,row_height,
                                          strip,&info,DIB_RGB_COLORS);
        }else if(flow){
            if(compose){
                /* Discard only the failed AA cell before GDI draws it.
                 * Already composed cells survive; finish remaining cells
                 * with normal strip transfers for this one visual slice. */
                for(int row=0;row<row_height;++row)
                    fill_span(strip+row*pitch,stride,0,stride,0,0,table_tint);
                info.bmiHeader.biWidth=compose;info.bmiHeader.biHeight=-table_h;
                SetDIBitsToDevice(dc,table_x,table_y,compose,table_h,0,0,0,table_h,scratch,&info,DIB_RGB_COLORS);
                compose=0;
            }
            /* Native paint is suppressed in mixed layout. A missing AA glyph
             * must not erase the whole row: use GDI inside the same column. */
            RECT row={x,y,x+stride,y+row_height};SetBkMode(dc,TRANSPARENT);SelectObject(dc,font);
            uint32_t ink=default_ink;SetTextColor(dc,RGB((ink>>16)&255,(ink>>8)&255,ink&255));
            if(positioned){
                for(int i=0;i<native_len;){
                    unsigned c=unicode_reader?wide[i]:(BYTE)buffer.text[i];
                    int len=1;
                    if(i+1<native_len && (unicode_reader?
                       c>=0xd800 && c<=0xdbff && wide[i+1]>=0xdc00 && wide[i+1]<=0xdfff:
                       IsDBCSLeadByteEx(reader_acp,(BYTE)c)))len=2;
                    unsigned at=(unsigned)(index+i);int hidden=0;for(unsigned j=0;j<count_s;++j)if((slices[j].flags&TB_RUN_INVISIBLE) && at>=slices[j].begin && at<slices[j].end){hidden=1;break;}
                    if(c!='\t' && !hidden){
                        if(unicode_reader)ExtTextOutW(dc,x+positions[i],y+glyph_top,ETO_CLIPPED,&row,wide+i,len,NULL);
                        else ExtTextOutA(dc,x+positions[i],y+glyph_top,ETO_CLIPPED,&row,buffer.text+i,len,NULL);
                    }
                    i+=len;
                }
            }else {
                int hidden_run=0;for(unsigned j=0;j<count_s;++j)hidden_run|=(slices[j].flags&TB_RUN_INVISIBLE)!=0;
                if(!hidden_run){
                    if(unicode_reader)ExtTextOutW(dc,x,y+glyph_top,ETO_CLIPPED,&row,wide,native_len,NULL);
                    else ExtTextOutA(dc,x,y+glyph_top,ETO_CLIPPED,&row,buffer.text,native_len,NULL);
                }else for(int i=0;i<native_len;){
                    unsigned c=unicode_reader?wide[i]:(BYTE)buffer.text[i];int len=1;
                    if(i+1<native_len && (unicode_reader?c>=0xd800 && c<=0xdbff && wide[i+1]>=0xdc00 && wide[i+1]<=0xdfff:IsDBCSLeadByteEx(reader_acp,(BYTE)c)))len=2;
                    unsigned at=(unsigned)(index+i);int hidden=0;for(unsigned j=0;j<count_s;++j)if((slices[j].flags&TB_RUN_INVISIBLE) && at>=slices[j].begin && at<slices[j].end){hidden=1;break;}
                    if(!hidden && c!='\t'){LRESULT p=SendMessageA(edit,EM_POSFROMCHAR,index+i,0);if(p!=-1){
                        if(unicode_reader)ExtTextOutW(dc,(short)LOWORD(p),y+glyph_top,ETO_CLIPPED,&row,wide+i,len,NULL);
                        else ExtTextOutA(dc,(short)LOWORD(p),y+glyph_top,ETO_CLIPPED,&row,buffer.text+i,len,NULL);}}
                    i+=len;
                }
            }
        }
    }
        if(compose){
            uint32_t edge=tb_ui_grid_line();
            if(cell_top)fill_span(scratch,compose,0,compose,0,0,edge);
            if(cell_bottom)fill_span(scratch+(table_h-1)*compose,compose,0,compose,0,0,edge);
            info.bmiHeader.biWidth=compose;info.bmiHeader.biHeight=-table_h;
            SetDIBitsToDevice(dc,table_x,table_y,compose,table_h,0,0,0,table_h,scratch,&info,DIB_RGB_COLORS);
        }else if(cell_grid && (cell_top || cell_bottom)){
            uint32_t edge=tb_ui_grid_line();
            SetBkColor(dc,RGB((edge>>16)&255,(edge>>8)&255,edge&255));
            RECT border={table_x,table_y,table_x+cell_grid->width,table_y+1};
            if(cell_top)ExtTextOutA(dc,0,0,ETO_OPAQUE,&border,"",0,NULL);
            if(cell_bottom){border.top=table_y+table_h-1;border.bottom=border.top+1;
                ExtTextOutA(dc,0,0,ETO_OPAQUE,&border,"",0,NULL);}
        }
    }
    RestoreDC(dc,saved);
}

unsigned tb_scroll_add_image(const TbImageView *thumb,unsigned index,unsigned invisible)
{
    if (!thumb || !line_height || picture_count==TB_ART_IMAGE_VIEWS) return 0;
    pictures[picture_count].thumb=thumb; pictures[picture_count].index=index;
    pictures[picture_count].link=0;pictures[picture_count].invisible=(int)(invisible!=0);pictures[picture_count++].line=-1;
    return (thumb->h+(unsigned)line_height-1)/(unsigned)line_height;
}
unsigned tb_scroll_image(const TbThumb *thumb,unsigned index)
{
    static TbImageView standalone;
    picture_count=image_links=0;
    if(!thumb)return 0;
    standalone=(TbImageView){thumb->w,thumb->h,thumb->pixels};
    return tb_scroll_add_image(&standalone,index,0);
}
void tb_scroll_bind_image(unsigned ordinal,unsigned link)
{
    if(ordinal<picture_count)pictures[ordinal].link=link;
    image_links|=link!=0;
}
void tb_scroll_place_image(void)
{
    for (unsigned i=0;i<picture_count;++i)
        pictures[i].line=(int)SendMessageA(reader,EM_LINEFROMCHAR,pictures[i].index,0);
    if (picture_count) InvalidateRect(reader,NULL,FALSE);
}
/* Same document coordinate as EDIT; repaints only blit the cached thumbnail. */
static void paint_image(HWND edit,HDC dc,const RECT *dirty,const TbImageView *image,int image_line)
{
    RECT rect,clip;
    if (!image || image_line<0) return;
    SendMessageA(edit,EM_GETRECT,0,(LPARAM)&rect);
    clip=*dirty;
    if(clip.top<rect.top)clip.top=rect.top;
    if(clip.bottom>rect.bottom)clip.bottom=rect.bottom;
    int first=(int)SendMessageA(edit,EM_GETFIRSTVISIBLELINE,0,0);
    int x=native_image_x(&rect,image);
    blit_image(dc,&clip,image,x,rect.top+(image_line-first)*line_height);
}
static void blit_image(HDC dc,const RECT *dirty,const TbImageView *image,int x,int y)
{
    RECT box={x,y,x+(int)image->w,y+(int)image->h},clip;
    BITMAPINFO bi={0};
    if(!IntersectRect(&clip,&box,dirty))return;
    int saved=SaveDC(dc);
    if(!saved)return;
    IntersectClipRect(dc,clip.left,clip.top,clip.right,clip.bottom);
    bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER); bi.bmiHeader.biWidth=(LONG)image->w;
    bi.bmiHeader.biHeight=-(LONG)image->h; bi.bmiHeader.biPlanes=1; bi.bmiHeader.biBitCount=32;
    SetDIBitsToDevice(dc,x,y,image->w,image->h,0,0,0,image->h,image->pixels,&bi,DIB_RGB_COLORS);
    RestoreDC(dc,saved);
}
/* Mixed-width static articles keep the full unmodified EDIT text for copy
 * and selection. Paint, hit testing and visual scrolling share frozen rows. */
static int flow_top,dragging,anchor,caret;
static void flow_select(HWND w,int end){caret=end;SendMessageA(w,EM_SETSEL,anchor,caret);InvalidateRect(w,NULL,FALSE);}
static int row_at(int x,int y,int top)
{
    return tb_flow_pick(tb_flow_row_at(tb_flow_offset(flow_top)+y-top),x);
}
static void flow_reveal(int row)
{
    int line=tb_flow_y(row);
    if(line<flow_top){tb_scroll_step(line-flow_top);return;}
    RECT r;
    SendMessageA(reader,EM_GETRECT,0,(LPARAM)&r);
    int required=tb_flow_offset(line)+tb_flow_row_height(row)-(r.bottom-r.top);
    if(required>tb_flow_offset(flow_top))tb_scroll_step(tb_flow_row_at(required-1)+1-flow_top);
}
static LRESULT flow_message(HWND w,UINT msg,WPARAM wp,LPARAM lp,int *handled)
{
    int n=tb_flow_count();RECT r;int line,x=(short)LOWORD(lp),y=(short)HIWORD(lp);
    *handled=1;
    switch(msg){
    case EM_GETLINECOUNT:return n;
    case EM_LINEINDEX:line=(int)wp==-1?tb_flow_line(caret):(int)wp;return line>=0 && line<n?tb_flow_start(line):-1;
    case EM_LINEFROMCHAR:line=(int)wp==-1?caret:(int)wp;return n && tb_flow_ready_at(line)?tb_flow_line(line):-1;
    case EM_LINELENGTH:if(!n)return 0;return tb_flow_length(tb_flow_line((int)wp==-1?caret:(int)wp));
    case EM_GETLINE:return (int)wp>=0 && (int)wp<n?tb_flow_text((int)wp,(void*)lp,*(WORD*)lp):0;
    case EM_GETFIRSTVISIBLELINE:return flow_top;
    case EM_LINESCROLL:flow_top=clamp(flow_top+(int)lp,last_line);InvalidateRect(w,NULL,FALSE);update_top();return 1;
    case EM_POSFROMCHAR:
        if(!n || !tb_flow_ready_at((int)wp))return -1;
        line=tb_flow_line((int)wp);SendMessageA(w,EM_GETRECT,0,(LPARAM)&r);
        return MAKELONG(tb_flow_x(line,(int)wp),r.top+tb_flow_offset(tb_flow_y(line))-tb_flow_offset(flow_top));
    case EM_CHARFROMPOS:
        SendMessageA(w,EM_GETRECT,0,(LPARAM)&r);line=row_at(x,y,r.top);
        return line<0?-1:MAKELONG(tb_flow_hit(line,x),line);
    case WM_LBUTTONDOWN:
        SendMessageA(w,EM_GETRECT,0,(LPARAM)&r);line=row_at(x,y,r.top);
        if(line<0)return 0;
        SetFocus(w);SetCapture(w);dragging=1;
        if(!(wp&MK_SHIFT))anchor=tb_flow_hit(line,x);
        flow_select(w,tb_flow_hit(line,x));return 0;
    case WM_MOUSEMOVE:case WM_LBUTTONUP:
        if(!dragging)break;
        if(msg==WM_MOUSEMOVE && !(wp&MK_LBUTTON))return 0;
        SendMessageA(w,EM_GETRECT,0,(LPARAM)&r);if(y<r.top)tb_scroll_step(-1);else if(y>=r.bottom)tb_scroll_step(1);
        line=row_at(x,y,r.top);
        if(line>=0)flow_select(w,tb_flow_hit(line,x));
        if(msg==WM_LBUTTONUP){dragging=0;ReleaseCapture();tb_web_picture_scrolled(flow_top);}return 0;
    case WM_CAPTURECHANGED:case WM_CANCELMODE:dragging=0;break;
    case WM_KEYDOWN:
        if(wp==VK_UP || wp==VK_DOWN || wp==VK_HOME || wp==VK_END || wp==VK_PRIOR || wp==VK_NEXT){
            if(!n){
                if(wp==VK_PRIOR || wp==VK_NEXT)scroll_page(wp==VK_PRIOR?-1:1);
                else if(wp==VK_HOME || wp==VK_END)tb_scroll_step(wp==VK_HOME?-65535:65535);
                else tb_scroll_step(wp==VK_UP?-1:1);
                return 0;
            }
            int old=tb_flow_line(caret),dest=old,to=caret;
            if(wp==VK_HOME || wp==VK_END){if(GetKeyState(VK_CONTROL)<0)dest=wp==VK_HOME?0:n-1;
                to=tb_flow_start(dest)+(wp==VK_END?tb_flow_length(dest):0);}
            else{
                int px=tb_flow_x(old,caret),visual=tb_flow_y(old);
                if(wp==VK_UP || wp==VK_DOWN)dest=tb_flow_vertical(old,px,wp==VK_UP?-1:1);
                else{
                    int direction=wp==VK_PRIOR?-1:1;
                    int target=page_target(visual,direction);
                    while(target>=0 && target<tb_flow_height()){
                        dest=tb_flow_pick(target,px);
                        if(dest>=0)break;
                        target+=direction;
                    }
                    if(dest<0)dest=old;
                }
                to=tb_flow_hit(dest,px);
            }
            if(GetKeyState(VK_SHIFT)>=0)anchor=to;
            flow_select(w,to);flow_reveal(dest);return 0;}break;
    default:break;}
    *handled=0;return 0;
}
unsigned tb_scroll_disclosure_focus(void)
{
    return detail_focus && reader && GetFocus()==reader?detail_keys[detail_focus-1].action:0;
}
int tb_scroll_disclosure_row(unsigned action)
{
    if(!reader)return -1;
    for(unsigned i=0;i<detail_count;++i)if(detail_keys[i].action==action){
        int row=(int)SendMessageA(reader,EM_LINEFROMCHAR,detail_keys[i].offset,0);
        return row>=0 && tb_flow_count()?tb_flow_y(row):row;
    }
    return -1;
}
void tb_scroll_focus_disclosure(unsigned action)
{
    if(!reader || !action || !IsWindowVisible(reader))return;
    for(unsigned i=0;i<detail_count;++i)if(detail_keys[i].action==action){
        int at=detail_keys[i].offset;
        if(tb_flow_pending() && !tb_flow_ready_at(at))tb_web_finish_layout();
        int row=(int)SendMessageA(reader,EM_LINEFROMCHAR,at,0);
        if(row<0)return;
        detail_focus=i+1;SetFocus(reader);
        if(tb_flow_count())flow_reveal(row);
        else if(row<top_line || row>=top_line+page_lines)tb_scroll_step(row-top_line);
        InvalidateRect(reader,NULL,FALSE);
        return;
    }
}
static void paint_disclosure_focus(HWND w,HDC dc,const RECT *dirty)
{
    if(!detail_focus || GetFocus()!=w)return;
    unsigned at=detail_keys[detail_focus-1].offset;
    LRESULT p=SendMessageA(w,EM_POSFROMCHAR,at,0),q=SendMessageA(w,EM_POSFROMCHAR,at+3,0);
    if(p==-1 || q==-1 || HIWORD(p)!=HIWORD(q))return;
    int row=(int)SendMessageA(w,EM_LINEFROMCHAR,at,0);
    int h=tb_flow_count()?tb_flow_row_height(row):line_height;
    RECT edge={(short)LOWORD(p),(short)HIWORD(p)+h-2,(short)LOWORD(q),(short)HIWORD(p)+h-1};
    if(IntersectRect(&edge,&edge,dirty)){
        uint32_t c=tb_ui_ink();COLORREF old=SetBkColor(dc,RGB((c>>16)&255,(c>>8)&255,c&255));
        ExtTextOutA(dc,0,0,ETO_OPAQUE,&edge,"",0,NULL);SetBkColor(dc,old);
    }
}
static LRESULT CALLBACK reader_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    LRESULT result;
    if(tb_flow_pending() && ((msg==EM_LINESCROLL && (int)lp>last_line-flow_top) ||
       (msg==WM_KEYDOWN && wp==VK_END && GetKeyState(VK_CONTROL)<0)))tb_web_finish_layout();
    if (msg == WHEEL_MESSAGE) return SendMessageA(GetParent(hwnd), msg, wp, lp);
    if (msg == WM_PAINT || msg == WM_PRINTCLIENT) {
        RECT dirty;
        if (msg == WM_PRINTCLIENT || wp) GetClientRect(hwnd,&dirty);
        else if (!GetUpdateRect(hwnd,&dirty,FALSE)) SetRectEmpty(&dirty);
        if(tb_flow_height()){
            PAINTSTRUCT ps;HDC dc=wp?(HDC)wp:BeginPaint(hwnd,&ps);
            if(dc){uint32_t bg=tb_ui_background();COLORREF old=SetBkColor(dc,RGB((bg>>16)&255,(bg>>8)&255,bg&255));
                ExtTextOutA(dc,0,0,ETO_OPAQUE,&dirty,"",0,NULL);SetBkColor(dc,old);paint_rows(hwnd,dc,&dirty);paint_disclosure_focus(hwnd,dc,&dirty);}
            if(!wp)EndPaint(hwnd,&ps);
            return 0;}
        result = (unicode_reader ? CallWindowProcW : CallWindowProcA)(original_proc, hwnd, msg, wp, lp);
        if (!IsRectEmpty(&dirty)) {
            HDC dc = wp ? (HDC)wp : GetDC(hwnd);
            if (dc) {
                BOOL hidden = !wp && GetFocus()==hwnd && HideCaret(hwnd);
                paint_rows(hwnd,dc,&dirty);
                for (unsigned i=0;i<picture_count;++i)if(!pictures[i].invisible)paint_image(hwnd,dc,&dirty,pictures[i].thumb,pictures[i].line);
                paint_disclosure_focus(hwnd,dc,&dirty);
                if (hidden) ShowCaret(hwnd);
                if (!wp) ReleaseDC(hwnd,dc);
            }
        }
        return result;
    }
    /* The article lives in a child EDIT, not the shell's folio canvas. */
    if(msg==WM_SETCURSOR && (HWND)wp==hwnd && LOWORD(lp)==HTCLIENT && (run_count || image_links) && GetCapture()!=hwnd){
        POINT pt;
        if(GetCursorPos(&pt) && ScreenToClient(hwnd,&pt) && article_action(hwnd,pt.x,pt.y)){
            static HCURSOR hand;
            if(!hand)hand=LoadCursorA(NULL,MAKEINTRESOURCEA(32649));
            if(hand){SetCursor(hand);return TRUE;}
        }
    }
    if(msg==WM_CHAR && ((wp=='\t' && detail_count) || (detail_focus && (wp==' ' || wp=='\r' || wp==27))))return 0;
    if(msg==WM_KEYDOWN && wp==VK_TAB && GetKeyState(VK_CONTROL)<0)
        return SendMessageA(GetParent(hwnd),msg,wp,lp);
    if(msg==WM_KEYDOWN && GetKeyState(VK_CONTROL)>=0){
        unsigned at,stamp;
        if(wp==VK_NEXT && GetKeyState(VK_SHIFT)>=0 && tb_scroll_at_end() && tb_web_next_range(&at,&stamp)){
            if(!(lp & (1L<<30)))PostMessageA(GetParent(hwnd),TB_WEB_CONTINUE,0,(LPARAM)hwnd);
            return 0;
        }
        if(wp==VK_TAB && detail_count){
            unsigned i=GetKeyState(VK_SHIFT)<0?(detail_focus>1?detail_focus-2:detail_count-1):detail_focus%detail_count;
            tb_scroll_focus_disclosure(detail_keys[i].action);return 0;
        }
        if(detail_focus && (wp==VK_RETURN || wp==VK_SPACE)){
            if(!(lp & (1L<<30)))PostMessageA(GetParent(hwnd),WM_APP+7,detail_keys[detail_focus-1].action,(LPARAM)hwnd);
            return 0;
        }
        if(detail_focus){detail_focus=0;InvalidateRect(hwnd,NULL,FALSE);if(wp==VK_ESCAPE)return 0;}
    }
    if(msg==WM_KILLFOCUS && detail_focus){detail_focus=0;InvalidateRect(hwnd,NULL,FALSE);}
    if(msg==WM_LBUTTONDOWN && detail_focus){detail_focus=0;InvalidateRect(hwnd,NULL,FALSE);}
    if(msg==WM_LBUTTONDOWN){down_x=(short)LOWORD(lp);down_y=(short)HIWORD(lp);pressed_link=article_action(hwnd,down_x,down_y);
        if(pressed_link)SetCursor(LoadCursorA(NULL,IDC_IBEAM));}
    if(msg==WM_MOUSEMOVE && (wp&MK_LBUTTON) && pressed_link && ((short)LOWORD(lp)!=down_x || (short)HIWORD(lp)!=down_y))pressed_link=0;
    if(msg==WM_LBUTTONUP && pressed_link){unsigned candidate=pressed_link;pressed_link=0;
        if(article_action(hwnd,(short)LOWORD(lp),(short)HIWORD(lp))==candidate)
            PostMessageA(GetParent(hwnd),WM_APP+7,candidate,(LPARAM)hwnd);
    }
    if(msg==WM_CANCELMODE || msg==WM_CAPTURECHANGED)pressed_link=0;
    if(tb_flow_height()){int handled;result=flow_message(hwnd,msg,wp,lp,&handled);if(handled)return result;}
    /* Preserve the native caret and shift-selection keyboard behaviour. */
    result = (unicode_reader ? CallWindowProcW : CallWindowProcA)(original_proc, hwnd, msg, wp, lp);
    if(tb_flow_height()){
        if(msg==WM_SETFOCUS){HideCaret(hwnd);InvalidateRect(hwnd,NULL,FALSE);}
        if(msg==WM_KILLFOCUS)InvalidateRect(hwnd,NULL,FALSE);
        if(msg==EM_SETSEL && (int)wp>=0 && (int)lp>=0){anchor=(int)wp;caret=(int)lp;}
        if(tb_flow_count() && msg==WM_KEYDOWN){DWORD a=0,b=0;SendMessageA(hwnd,EM_GETSEL,(WPARAM)&a,(LPARAM)&b);
            caret=anchor==(int)b?(int)a:(int)b;if(a==b)anchor=caret;flow_reveal(tb_flow_line(caret));}
    }
    if (msg == WM_KEYDOWN || msg == WM_VSCROLL || msg == EM_LINESCROLL ||
        msg == WM_LBUTTONUP || (msg == WM_MOUSEMOVE && (wp & MK_LBUTTON)) || msg == WM_TIMER)
        update_top();
    if (GetFocus()==hwnd && (msg==EM_SETSEL || msg==WM_KEYDOWN || msg==WM_LBUTTONDOWN ||
        msg==WM_LBUTTONUP || (msg==WM_MOUSEMOVE && (wp & MK_LBUTTON))))
        InvalidateRect(hwnd,NULL,FALSE);
    return result;
}

static LRESULT CALLBACK track_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    int y = (short)HIWORD(lp);
    switch (msg) {
    case WM_PAINT: {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(hwnd, &paint);
        tb_ui_draw_scroll(dc, TRACK_WIDTH, VIEW_HEIGHT, thumb_y, thumb_size, grab >= 0);
        EndPaint(hwnd, &paint);
        return 0;
    }
#ifdef TB_AUTO_DEBUG
    case WM_PRINTCLIENT:
        tb_ui_draw_scroll((HDC)wp,TRACK_WIDTH,VIEW_HEIGHT,thumb_y,thumb_size,grab>=0);
        return 0;
#endif
    case WM_ERASEBKGND: return 1;
    case WM_LBUTTONDOWN:
        if (y < thumb_y) scroll_page(-1);
        else if (y >= thumb_y+thumb_size) scroll_page(1);
        else { grab = y-thumb_y; SetCapture(hwnd); InvalidateRect(hwnd, NULL, FALSE); }
        return 0;
    case WM_MOUSEMOVE:
        if (grab >= 0 && thumb_size < VIEW_HEIGHT) {
            int travel = VIEW_HEIGHT-thumb_size;
            int position=clamp(y-grab,travel);
            int target=tb_flow_height()?tb_flow_row_at((position*tb_flow_offset(last_line)+travel/2)/travel):
                (position*last_line+travel/2)/travel;
            tb_scroll_step(target-top_line);
        }
        return 0;
    case WM_LBUTTONUP: case WM_CANCELMODE:
        if (GetCapture()==hwnd) ReleaseCapture();
        /* fall through */
    case WM_CAPTURECHANGED:
        grab = -1; InvalidateRect(hwnd, NULL, FALSE); tb_web_picture_scrolled(top_line); return 0;
    case WHEEL_MESSAGE: return SendMessageA(GetParent(hwnd), msg, wp, lp);
    default: return DefWindowProcA(hwnd, msg, wp, lp);
    }
}

void tb_scroll_attach(HWND edit, HWND owner)
{
    static ATOM registered;
    HINSTANCE instance = GetModuleHandleA(NULL);
    reader = edit;
    reader_acp = GetACP();
    if (!registered) {
        WNDCLASSA wc = {0};
        wc.lpfnWndProc = track_proc; wc.hInstance = instance;
        wc.hCursor = LoadCursor(NULL, IDC_ARROW); wc.lpszClassName = "TimeBridgeScroll";
        registered = RegisterClassA(&wc);
    }
    track = CreateWindowExA(0,"TimeBridgeScroll","",WS_CHILD,
        TB_UI_READING_X+TB_UI_READING_W+2, TB_UI_BODY_Y+20, TRACK_WIDTH, VIEW_HEIGHT,
        owner,NULL,instance,NULL);
    unicode_reader = IsWindowUnicode(edit);
    original_proc = (WNDPROC)(LONG_PTR)(unicode_reader ? SetWindowLongPtrW : SetWindowLongPtrA)(edit,GWLP_WNDPROC,(LONG_PTR)reader_proc);
    tb_scroll_sync();
}

void tb_scroll_detach(void)
{
    tb_flow_clear();flow_top=dragging=anchor=caret=0;
    tb_scroll_grid(NULL,0,NULL);tb_scroll_runs(NULL,0,NULL,0,0);
    if (reader && original_proc) (unicode_reader ? SetWindowLongPtrW : SetWindowLongPtrA)(reader,GWLP_WNDPROC,(LONG_PTR)original_proc);
    if (track) DestroyWindow(track);
    picture_count=image_links=0; line_height=0;column_active=0;
    track = reader = NULL;
    original_proc = NULL;
    grab = -1; last_line = thumb_y = top_line = 0;
}
