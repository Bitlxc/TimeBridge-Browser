#include "search_panel.h"
#include "geometric_ui.h"
#include "ui_font/aa_text.h"
#include <string.h>

/* One foreground document. All URLs, labels and form values are owned by the
 * worker model until navigation first destroys this panel. No live HTML/DOM. */
static HWND panel,query,submit,choice,nav[TB_HOME_LINKS];
static WNDPROC edit_proc;
static int wide_edit;
static const TbHome *model;
static const TbThumb *logo;
static HBRUSH paper;
static COLORREF rgb(uint32_t c) {return RGB((c>>16)&255,(c>>8)&255,c&255);}
static int native(const char *utf8,char *dest,int cap)
{
    WCHAR w[256];return MultiByteToWideChar(CP_UTF8,0,utf8,-1,w,256) && WideCharToMultiByte(CP_ACP,0,w,-1,dest,cap,NULL,NULL);
}
static LRESULT CALLBACK key_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    if(msg==WM_CHAR && wp==VK_RETURN) {PostMessageA(GetParent(panel),WM_APP+7,0,(LPARAM)submit);return 0;}
    return (wide_edit?CallWindowProcW:CallWindowProcA)(edit_proc,w,msg,wp,lp);
}
static void ink_button(DRAWITEMSTRUCT *d)
{
    char text[160];RECT r=d->rcItem;HFONT font=tb_ui_font();
    int n=GetWindowTextA(d->hwndItem,text,sizeof(text));int width=r.right-r.left,height=r.bottom-r.top;
    uint32_t ink=tb_ui_ink(),bg=tb_ui_background();static uint32_t pixels[192*32];
    SIZE extent={0};SelectObject(d->hDC,font);GetTextExtentPoint32A(d->hDC,text,n,&extent);
    FillRect(d->hDC,&r,paper);int x=(width-extent.cx)/2;if(x<2)x=2;
    int y=(height-extent.cy)/2;if(y<0)y=0;
    if(width<=192 && height<=32 && width>x && height>y && n) {
        int w=width-x,h=height-y;for(int i=0;i<w*h;++i)pixels[i]=bg;
        if(aa_reader_run(pixels,w,h,text,n,GetACP(),font,ink)) {
            BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);bi.bmiHeader.biWidth=w;
            bi.bmiHeader.biHeight=-h;bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
            SetDIBitsToDevice(d->hDC,x,y,w,h,0,0,0,h,pixels,&bi,DIB_RGB_COLORS);
        } else {SetBkMode(d->hDC,TRANSPARENT);SetTextColor(d->hDC,rgb(ink));DrawTextA(d->hDC,text,n,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);}
    }
    if(d->hwndItem==submit) FrameRect(d->hDC,&r,(HBRUSH)GetStockObject(GRAY_BRUSH));
    if(d->itemState&(ODS_FOCUS|ODS_SELECTED)) {InflateRect(&r,-2,-2);DrawFocusRect(d->hDC,&r);}
}
static LRESULT CALLBACK pane_proc(HWND w,UINT msg,WPARAM wp,LPARAM lp)
{
    switch(msg) {
    case WM_COMMAND: if(HIWORD(wp)==BN_CLICKED && lp)PostMessageA(GetParent(w),WM_APP+7,0,lp);return 0;
    case WM_CTLCOLOREDIT:tb_ui_edit_colors((HDC)wp);return (LRESULT)paper;
    case WM_DRAWITEM:ink_button((DRAWITEMSTRUCT *)lp);return TRUE;
    case WM_ERASEBKGND:return 1;
#ifdef TB_AUTO_DEBUG
    case WM_PRINTCLIENT:
#endif
    case WM_PAINT:{PAINTSTRUCT ps;HDC dc;
        if(msg==WM_PAINT)dc=BeginPaint(w,&ps);
        else {dc=(HDC)wp;GetClientRect(w,&ps.rcPaint);}
        FillRect(dc,&ps.rcPaint,paper);
        if(logo && logo->w) {BITMAPINFO bi={0};bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            bi.bmiHeader.biWidth=(LONG)logo->w;bi.bmiHeader.biHeight=-(LONG)logo->h;
            bi.bmiHeader.biPlanes=1;bi.bmiHeader.biBitCount=32;
            SetDIBitsToDevice(dc,(TB_UI_WIDTH-(int)logo->w)/2,78+(240-(int)logo->h)/2,logo->w,logo->h,0,0,0,logo->h,logo->pixels,&bi,DIB_RGB_COLORS);}
        if(msg==WM_PAINT)EndPaint(w,&ps);
        return 0;}
    case WM_DESTROY:if(w==panel) {panel=query=submit=choice=NULL;memset(nav,0,sizeof(nav));model=NULL;logo=NULL;DeleteObject(paper);paper=NULL;}return 0;
    }
    return DefWindowProcA(w,msg,wp,lp);
}
HWND tb_home_panel(HWND parent,const TbHome *h,const TbThumb *img)
{
    static ATOM cls;HINSTANCE app=GetModuleHandleA(NULL);char label[256];int x=24,y=12;
    if(!cls) {WNDCLASSA wc={0};wc.hInstance=app;wc.lpfnWndProc=pane_proc;wc.lpszClassName="TimeBridgeSearchHome";
        wc.hCursor=LoadCursor(NULL,IDC_ARROW);cls=RegisterClassA(&wc);if(!cls)return NULL;}
    model=h;logo=img;paper=CreateSolidBrush(rgb(tb_ui_background()));if(!paper)return NULL;
    panel=CreateWindowExA(0,"TimeBridgeSearchHome","",WS_CHILD|WS_CLIPCHILDREN,0,TB_UI_BODY_Y,TB_UI_WIDTH,TB_UI_STATUS_Y-TB_UI_BODY_Y,parent,NULL,app,NULL);
    if(!panel){DeleteObject(paper);paper=NULL;return NULL;}
    HDC dc=GetDC(panel);if(!dc)goto fail;
    HFONT old=(HFONT)SelectObject(dc,tb_ui_font());
    for(unsigned i=0;i<h->count;++i) if(h->link[i].url[0] && h->link[i].label[0] && native(h->link[i].label,label,sizeof(label))) {
        SIZE sz={0};GetTextExtentPoint32A(dc,label,(int)strlen(label),&sz);int width=sz.cx+16;if(width>156)width=156;
        if(x+width>TB_UI_WIDTH-24){x=24;y+=32;}
        nav[i]=CreateWindowExA(0,"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,x,y,width,30,panel,NULL,app,NULL);x+=width+4;
    }
    SelectObject(dc,old);ReleaseDC(panel,dc);
    int query_x=208;
    if(h->options){
        choice=CreateWindowExA(0,"COMBOBOX","",WS_CHILD|WS_VISIBLE|WS_TABSTOP|CBS_DROPDOWNLIST|WS_VSCROLL,
                               208,328,196,184,panel,NULL,app,NULL);
        if(!choice)goto fail;
        SendMessageA(choice,WM_SETFONT,(WPARAM)tb_ui_font(),FALSE);
        for(unsigned i=0;i<h->options;++i){
            if(!native(h->option[i].label,label,sizeof(label)) ||
               SendMessageA(choice,CB_ADDSTRING,0,(LPARAM)label)!=(LRESULT)i)goto fail;
        }
        if(SendMessageA(choice,CB_SETCURSEL,h->selected,0)==CB_ERR)goto fail;
        query_x=412;
    }
    if(!native(h->field[h->query].value,label,sizeof(label))) label[0]=0;
    wide_edit=GetACP()==CP_UTF8 && !(GetVersion() & 0x80000000u);
    if(wide_edit) {WCHAR initial[256]={0};MultiByteToWideChar(CP_UTF8,0,h->field[h->query].value,-1,initial,256);
        query=CreateWindowExW(WS_EX_CLIENTEDGE,L"EDIT",initial,WS_CHILD|WS_TABSTOP|WS_VISIBLE|ES_AUTOHSCROLL,query_x,328,694-query_x,32,panel,NULL,app,NULL);
    }else query=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT",label,WS_CHILD|WS_TABSTOP|WS_VISIBLE|ES_AUTOHSCROLL,query_x,328,694-query_x,32,panel,NULL,app,NULL);
    if(!native(h->submit,label,sizeof(label)) || !label[0])strcpy(label,tb_ui_localized("Search","\xcb\xd1\xcb\xf7"));
    submit=CreateWindowExA(0,"BUTTON",label,WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_OWNERDRAW,702,328,114,32,panel,NULL,app,NULL);
    if(!query || !submit)goto fail;
    SendMessageA(query,WM_SETFONT,(WPARAM)tb_ui_reader_font(),FALSE);SendMessageA(query,EM_LIMITTEXT,TB_ADDRESS_LIMIT+1,0);
    edit_proc=(WNDPROC)(LONG_PTR)(wide_edit?SetWindowLongPtrW:SetWindowLongPtrA)(query,GWLP_WNDPROC,(LONG_PTR)key_proc);
    return panel;
fail: DestroyWindow(panel);return NULL;
}
int tb_home_target(HWND control,char out[TB_ADDRESS_LIMIT+1])
{
    if(!panel || !control)return 0;
    if(control==submit) {
        unsigned selected=choice?(unsigned)SendMessageA(choice,CB_GETCURSEL,0,0):0;
        if(choice && selected>=model->options)return 0;
        char q[TB_ADDRESS_LIMIT+2],utf8[TB_ADDRESS_LIMIT+1];WCHAR w[TB_ADDRESS_LIMIT+2]={0};
        if(wide_edit)GetWindowTextW(query,w,TB_ADDRESS_LIMIT+2);
        else {GetWindowTextA(query,q,sizeof(q));if(!MultiByteToWideChar(CP_ACP,0,q,-1,w,TB_ADDRESS_LIMIT+2))return 0;}
        if(WideCharToMultiByte(CP_UTF8,0,w,-1,utf8,sizeof(utf8),NULL,NULL) &&
           tb_home_query(model,model->action,utf8,selected,out)) return TB_HOME_SUBMIT;
        MessageBoxA(panel,tb_ui_localized("Search URL is too long. Shorten the query.","\xcb\xd1\xcb\xf7\xb5\xd8\xd6\xb7\xcc\xab\xb3\xa4\xa3\xac\xc7\xeb\xcb\xf5\xb6\xcc\xb9\xd8\xbc\xfc\xb4\xca\xa1\xa3"),"TimeBridge",MB_OK);return 0;
    }
    for(unsigned i=0;i<model->count;++i)if(control==nav[i]) {
        if(!_strnicmp(model->action,"https://",8) && !_strnicmp(model->link[i].url,"http://",7) &&
           MessageBoxA(panel,model->link[i].url,"Open unencrypted HTTP link?",MB_YESNO|MB_DEFBUTTON2)!=IDYES)return 0;
        strcpy(out,model->link[i].url);return TB_HOME_LINK;
    }
    return 0;
}

static HWND reader_dialog;
static const char *reader_initial;
static char *reader_output;

static INT_PTR CALLBACK reader_query_proc(HWND dialog,UINT msg,WPARAM wp,LPARAM lp)
{
    (void)lp;
    if(msg==WM_INITDIALOG){
        RECT client;
        if(!GetClientRect(dialog,&client) || client.right<80 || client.bottom<52){EndDialog(dialog,0);return TRUE;}
        HINSTANCE app=GetModuleHandleA(NULL);
        char initial[TB_SEARCH_INITIAL];
        if(!native(reader_initial,initial,sizeof(initial)))initial[0]=0;
        HWND edit=CreateWindowExA(WS_EX_CLIENTEDGE,"EDIT",initial,WS_CHILD|WS_VISIBLE|WS_TABSTOP|ES_AUTOHSCROLL,
                                   10,9,client.right-20,27,dialog,(HMENU)101,app,NULL);
        HWND search=CreateWindowExA(0,"BUTTON",tb_ui_localized("Search","\xcb\xd1\xcb\xf7"),
            WS_CHILD|WS_VISIBLE|WS_TABSTOP|BS_DEFPUSHBUTTON,client.right-162,43,74,24,dialog,(HMENU)IDOK,app,NULL);
        HWND cancel=CreateWindowExA(0,"BUTTON",tb_ui_localized("Cancel","\xc8\xa1\xcf\xfb"),
            WS_CHILD|WS_VISIBLE|WS_TABSTOP,client.right-80,43,70,24,dialog,(HMENU)IDCANCEL,app,NULL);
        if(!edit || !search || !cancel){EndDialog(dialog,0);return TRUE;}
        SendMessageA(edit,WM_SETFONT,(WPARAM)tb_ui_reader_font(),TRUE);
        SendMessageA(edit,EM_LIMITTEXT,TB_ADDRESS_LIMIT,0);
        SendMessageA(search,WM_SETFONT,(WPARAM)tb_ui_font(),TRUE);
        SendMessageA(cancel,WM_SETFONT,(WPARAM)tb_ui_font(),TRUE);
        reader_dialog=dialog;
        SetFocus(edit);
        SendMessageA(edit,EM_SETSEL,0,-1);
        return FALSE;
    }
    if(msg==WM_COMMAND && LOWORD(wp)==IDOK){
        char text[TB_ADDRESS_LIMIT+1];
        WCHAR unicode[TB_ADDRESS_LIMIT+1];
        if(GetDlgItemTextA(dialog,101,text,sizeof(text)) || !GetWindowTextLengthA(GetDlgItem(dialog,101))){
            if(MultiByteToWideChar(CP_ACP,0,text,-1,unicode,TB_ADDRESS_LIMIT+1) &&
               WideCharToMultiByte(CP_UTF8,0,unicode,-1,reader_output,TB_ADDRESS_LIMIT+1,NULL,NULL)){
                EndDialog(dialog,1);
                return TRUE;
            }
        }
        MessageBoxA(dialog,"Search query is too long.","TimeBridge",MB_OK);
        return TRUE;
    }
    if(msg==WM_CLOSE || (msg==WM_COMMAND && LOWORD(wp)==IDCANCEL)){EndDialog(dialog,0);return TRUE;}
    if(msg==WM_DESTROY && reader_dialog==dialog)reader_dialog=NULL;
    return FALSE;
}

int tb_reader_query(HWND owner,const char *initial,char utf8[TB_ADDRESS_LIMIT+1])
{
    /* Dialog templates carry UTF-16 strings even on the ANSI Win98 path. */
    static const struct {
        DLGTEMPLATE dialog;
        WORD menu,class_name;
        WCHAR title[7];
    } form={ {WS_POPUP|WS_CAPTION|WS_SYSMENU|DS_MODALFRAME|DS_CENTER,0,0,0,0,236,53},0,0,L"Search" };
    if(reader_dialog)return 0;
    reader_initial=initial;
    reader_output=utf8;
    INT_PTR result=DialogBoxIndirectParamA(GetModuleHandleA(NULL),&form.dialog,owner,reader_query_proc,0);
    reader_initial=NULL;
    reader_output=NULL;
    return result==1;
}

#ifdef TB_AUTO_DEBUG
int tb_reader_query_debug(const char *utf8,int accept)
{
    if(!reader_dialog)return -1;
    char text[256];
    if(accept && (!native(utf8,text,sizeof(text)) || !SetDlgItemTextA(reader_dialog,101,text)))return -1;
    SendMessageA(reader_dialog,WM_COMMAND,accept?IDOK:IDCANCEL,0);
    return 1;
}
int tb_home_debug_choice(unsigned index)
{
    if(!choice || !IsWindowVisible(choice) || index>=model->options)return -1;
    return SendMessageA(choice,CB_SETCURSEL,index,0)==(LRESULT)index?1:-1;
}
int tb_home_debug_submit(const char *utf8,int click)
{
    if(!query || !IsWindowVisible(query))return -1;
    if(wide_edit){
        WCHAR text[256];
        if(!MultiByteToWideChar(CP_UTF8,0,utf8,-1,text,256) || !SetWindowTextW(query,text))return -1;
    }else{
        char text[256];
        if(!native(utf8,text,sizeof(text)) || !SetWindowTextA(query,text))return -1;
    }
    if(click)SendMessageA(submit,BM_CLICK,0,0);
    else SendMessageA(query,WM_CHAR,VK_RETURN,0);
    return 1;
}
#endif
