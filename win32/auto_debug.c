#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0400
#define _WIN32_WINNT 0x0400
#include "auto_debug.h"
#ifdef TB_NETWORK_VIDEO
#include "media_player.h"
#endif
#ifdef TB_FMP4_STARTUP_TEST
int tb_test_fmp4_demux(void);
#endif
#include "web.h"
#include "browser_state.h"
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef TB_AVC_DECODE_STARTUP_TEST
int tb_test_avc_decode(uint32_t *peak_bytes);
#endif

#define SCRIPT_BYTES 16384
#define STEPS 128
#define SHOTS 8
#define EVENTS 64
#define ACTION_BUDGET_MS (10ul*60ul*1000ul)

enum { CMD_LOG=32,CMD_SHOT,CMD_EXIT,CMD_FAILURE_SHOT,CMD_VIDEO_SHOT };
typedef struct { unsigned line,op; int n; char *arg; } Step;
static char script[SCRIPT_BYTES+1],base[MAX_PATH],output[MAX_PATH];
static Step steps[STEPS];
static HWND browser;
static TbDebugDraw draw_ui;
static unsigned count,next,shots;
static DWORD started,waiting,heartbeat;
static int active,result,updated,wait_started;
static DWORD step_tick;
static CRITICAL_SECTION event_lock;
static char events[EVENTS][220];
static unsigned event_begin,event_count;
static const char *failure_shot;

static int path_join(char *path,const char *dir,const char *name)
{
    if(strlen(dir)+1+strlen(name)>=MAX_PATH)return 0;
    strcpy(path,dir);strcat(path,"\\");strcat(path,name);return 1;
}
static int write_all(HANDLE file,const void *data,DWORD length)
{
    DWORD written;
    return WriteFile(file,data,length,&written,NULL) && written==length;
}
static int save(const char *name,const char *text,int append)
{
    char path[MAX_PATH];
    if(!path_join(path,output,name))return 0;
    HANDLE file=CreateFileA(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,append?OPEN_ALWAYS:CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE)return 0;
    if(append)SetFilePointer(file,0,NULL,FILE_END);
    int ok=write_all(file,text,(DWORD)strlen(text));
    return CloseHandle(file) && ok;
}
int tb_debug_enabled(void){return active;}
void tb_debug_event(const char *text)
{
    EnterCriticalSection(&event_lock);
    if(event_count==EVENTS){event_begin=(event_begin+1)%EVENTS;--event_count;}
    char *dst=events[(event_begin+event_count++)%EVENTS];
    strncpy(dst,text,sizeof(events[0])-1);dst[sizeof(events[0])-1]=0;
    LeaveCriticalSection(&event_lock);
}
void tb_debug_log(const char *label,const char *format,...)
{
    char text[400],line[520];
    va_list args;
    va_start(args,format);
    vsnprintf(text,sizeof(text),format,args);
    va_end(args);
    text[sizeof(text)-1]=0;
    snprintf(line,sizeof(line),"%lu ms step %u %s %s\r\n",(unsigned long)(GetTickCount()-started),next+1,label,text);
    if(!save("DEBUG.LOG",line,1))result=1;
}
static void flush_events(void)
{
    /* Never hold the worker's trace lock while writing to disk. */
    char snapshot[EVENTS][sizeof(events[0])];
    EnterCriticalSection(&event_lock);
    unsigned n=event_count;
    for(unsigned i=0;i<n;++i)strcpy(snapshot[i],events[(event_begin+i)%EVENTS]);
    event_count=0;
    LeaveCriticalSection(&event_lock);
    for(unsigned i=0;i<n;++i)tb_debug_log("resource","%s",snapshot[i]);
}
static int label_ok(const char *s)
{
    size_t n=strlen(s);
    if(!n || n>32)return 0;
    for(;*s;++s)if(!((*s>='A' && *s<='Z') || (*s>='a' && *s<='z') ||
                      (*s>='0' && *s<='9') || *s=='-' || *s=='_'))return 0;
    return 1;
}
static int capture_shot(const char *label, HWND window, TbDebugDraw draw)
{
    RECT client;
    if(shots>=SHOTS || !label_ok(label) || !GetClientRect(window,&client) ||
       client.right<=0 || client.bottom<=0 || client.right>1024 || client.bottom>768)return 0;
    BITMAPINFO info={0};
    BITMAPINFOHEADER *h=&info.bmiHeader;
    h->biSize=sizeof(*h);h->biWidth=client.right;h->biHeight=client.bottom;
    h->biPlanes=1;h->biBitCount=24;h->biSizeImage=((client.right*3+3)&~3)*client.bottom;
    BITMAPFILEHEADER file_header={0};
    file_header.bfType=0x4d42;
    file_header.bfOffBits=sizeof(file_header)+sizeof(*h);
    file_header.bfSize=file_header.bfOffBits+h->biSizeImage;
    HDC desktop=GetDC(window);
    if(!desktop)return 0;
    HDC memory=CreateCompatibleDC(desktop);
    void *pixels=NULL;
    HBITMAP bitmap=memory?CreateDIBSection(desktop,&info,DIB_RGB_COLORS,&pixels,NULL,0):NULL;
    HGDIOBJ previous=bitmap?SelectObject(memory,bitmap):NULL;
    int ok=0;
    if(previous && previous!=HGDI_ERROR &&
       draw(window,memory,&client) && GdiFlush()){
        char name[64],path[MAX_PATH],tmp[MAX_PATH];
        snprintf(name,sizeof(name),"%03u-%u-%s.bmp",next+1,shots+1,label);
        if(path_join(path,output,name) && path_join(tmp,output,"SHOT.TMP")){
            HANDLE f=CreateFileA(tmp,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
            if(f!=INVALID_HANDLE_VALUE){
                ok=write_all(f,&file_header,sizeof(file_header)) && write_all(f,h,sizeof(*h)) && write_all(f,pixels,h->biSizeImage);
                ok=CloseHandle(f) && ok;
                ok=ok && MoveFileA(tmp,path);
                if(!ok)DeleteFileA(tmp);
            }
        }
    }
    if(previous && previous!=HGDI_ERROR)SelectObject(memory,previous);
    if(bitmap)DeleteObject(bitmap);
    if(memory)DeleteDC(memory);
    ReleaseDC(window,desktop);
    if(ok)++shots;
    else tb_debug_log("screenshot","capture or write failed");
    return ok;
}

int tb_debug_shot(const char *label)
{
    return capture_shot(label,browser,draw_ui);
}

static int number(const char *arg,int min,int max,int *n)
{
    char *end;
    if(!*arg || strlen(arg)>7)return 0;
    long val=strtol(arg,&end,10);
    if(*end || val<min || val>max)return 0;
    *n=(int)val;return 1;
}
static int quoted(char **arg)
{
    char *s=*arg;
    size_t len=strlen(s);
    if(len<3 || len>254 || s[0]!='"' || s[len-1]!='"')return 0;
    s[len-1]=0;*arg=s+1;
    return !strchr(*arg,'"');
}
/* Reader-local pixel coordinates only, never a desktop mouse injector. */
int tb_debug_points(const char *text,int *out,unsigned count)
{
    for(unsigned i=0;i<count;++i){
        if(i){if(*text!=' ')return 0;while(*text==' ')++text;}
        if(*text<'0' || *text>'9')return 0;
        int v=0;
        do{v=v*10+*text++-'0';if(v>(i%2?767:1023))return 0;}while(*text>='0' && *text<='9');
        out[i]=v;
    }
    return !*text;
}
static int parse_step(char *line,Step *s)
{
    char *arg=strchr(line,' ');
    if(arg)*arg++=0;
    else arg=line+strlen(line);
    while(*arg==' ')++arg;
    s->arg=arg;
    if(!strcmp(line,"OPEN")){
        TbPage page;
        s->op=TB_DEBUG_OPEN;
#ifdef TB_NETWORK_VIDEO
        if(!strncmp(arg,"video:",6))return tb_web_url(arg+6);
#endif
        return tb_web_url(arg) || tb_page_parse(arg,&page);
    }
    if(!strcmp(line,"BACK")){s->op=TB_DEBUG_BACK;return !*arg;}
    if(!strcmp(line,"SCROLL")){s->op=TB_DEBUG_SCROLL;return number(arg,-65535,65535,&s->n);}
    if(!strcmp(line,"READER_HEIGHT")){s->op=TB_DEBUG_READER_HEIGHT;return number(arg,100,580,&s->n);}
    if(!strcmp(line,"READER_KEY")){
        s->op=TB_DEBUG_READER_KEY;
        return !strcmp(arg,"TAB") || !strcmp(arg,"ENTER") || !strcmp(arg,"SPACE");
    }
    if(!strcmp(line,"READER_INPUT")){
        s->op=TB_DEBUG_READER_INPUT;
        return !strcmp(arg,"PAGE_DOWN") ||
               !strcmp(arg,"PAGE_DOWN_REPEAT") || !strcmp(arg,"WHEEL_DOWN");
    }
    if(!strcmp(line,"SEARCH_CHOICE")){
        s->op=TB_DEBUG_SEARCH_CHOICE;
        return number(arg,0,7,&s->n);
    }
    if(!strcmp(line,"SEARCH_ENTER") || !strcmp(line,"SEARCH_CLICK")){
        s->op=!strcmp(line,"SEARCH_ENTER")?TB_DEBUG_SEARCH_ENTER:TB_DEBUG_SEARCH_CLICK;
        return quoted(&s->arg);
    }
    if(!strcmp(line,"QUERY_ACCEPT")){s->op=TB_DEBUG_QUERY_ACCEPT;return quoted(&s->arg);}
    if(!strcmp(line,"QUERY_CANCEL")){s->op=TB_DEBUG_QUERY_CANCEL;return !*arg;}
    int click=!strcmp(line,"CLICK_READER"),drag=!strcmp(line,"DRAG_READER");
    if(click || drag){
        int points[4];s->op=click?TB_DEBUG_CLICK_READER:TB_DEBUG_DRAG_READER;
        return tb_debug_points(arg,points,click?2:4);
    }
    static const struct {const char *name;TbDebugAction action;} text_actions[]={
        {"JUMP",TB_DEBUG_JUMP},{"ASSERT_TEXT",TB_DEBUG_ASSERT},
        {"ASSERT_UNLAID",TB_DEBUG_UNLAID},{"ASSERT_VISIBLE",TB_DEBUG_VISIBLE},
        {"MARK_VIEW",TB_DEBUG_MARK_VIEW},{"ASSERT_VIEW",TB_DEBUG_ASSERT_VIEW},
        {"ASSERT_SELECTED",TB_DEBUG_SELECTED},{"CLICK_PENDING",TB_DEBUG_CLICK_PENDING},{"CLICK_TEXT",TB_DEBUG_CLICK_TEXT},{"ASSERT_ABSENT",TB_DEBUG_ABSENT}
    };
    for(unsigned i=0;i<sizeof(text_actions)/sizeof(*text_actions);++i){
        if(!strcmp(line,text_actions[i].name)){s->op=text_actions[i].action;return quoted(&s->arg);}
    }
    if(!strcmp(line,"WAIT_LAYOUT")){s->op=TB_DEBUG_LAYOUT_PERCENT;return number(arg,1,99,&s->n);}
    if(!strcmp(line,"WAIT")){
        char *duration=strchr(arg,' ');
        if(!duration)return 0;
        *duration++=0;
        if(!strcmp(arg,"TEXT") || !strcmp(arg,"ABSENT") || !strcmp(arg,"ERROR")){
            char *text=strchr(duration,' ');
            if(!text)return 0;
            *text++=0;
            if(!strcmp(arg,"ERROR"))s->op=TB_DEBUG_WAIT_ERROR;
            else s->op=!strcmp(arg,"TEXT")?TB_DEBUG_WAIT_TEXT:TB_DEBUG_WAIT_ABSENT;
            s->arg=text;
            return number(duration,1,180000,&s->n) && quoted(&s->arg);
        }
#ifdef TB_NETWORK_VIDEO
        if(!strcmp(arg,"VIDEO_PLAYING") || !strcmp(arg,"VIDEO_BUFFERING") ||
           !strcmp(arg,"VIDEO_PAUSED") || !strcmp(arg,"VIDEO_FINISHED") || !strcmp(arg,"VIDEO_CLOSED")){
            s->op=TB_DEBUG_WAIT_VIDEO;
            return number(duration,1,180000,&s->n);
        }
#endif
        if(!strcmp(arg,"FIRST_PAINT"))s->op=TB_DEBUG_FIRST;
        else if(!strcmp(arg,"COMPLETE"))s->op=TB_DEBUG_COMPLETE;
        else if(!strcmp(arg,"PAINT"))s->op=TB_DEBUG_PAINT;
        else return 0;
        return number(duration,1,180000,&s->n);
    }
    if(!strcmp(line,"LOG")){s->op=CMD_LOG;return label_ok(arg);}
    if(!strcmp(line,"SHOT")){s->op=CMD_SHOT;return label_ok(arg);}
#ifdef TB_NETWORK_VIDEO
    if(!strcmp(line,"SHOT_VIDEO")){s->op=CMD_VIDEO_SHOT;return label_ok(arg);}
    if(!strcmp(line,"VIDEO")){
        s->op=TB_DEBUG_VIDEO;
        return !strcmp(arg,"PAUSE") || !strcmp(arg,"RESUME") || !strcmp(arg,"CLOSE");
    }
#endif
    if(!strcmp(line,"ON_FAILURE_SHOT")){s->op=CMD_FAILURE_SHOT;return label_ok(arg);}
    if(!strcmp(line,"EXIT")){s->op=CMD_EXIT;return !*arg;}
    return 0;
}
static unsigned parse(char *src)
{
    unsigned line=0,shot_count=0;
    while(*src){
        char *begin=src,*end=strchr(src,'\n');
        src=end?end+1:begin+strlen(begin);
        if(end)*end=0;
        end=begin+strlen(begin);
        if(end>begin && end[-1]=='\r')*--end=0;
        ++line;
        if(line==1){if(strcmp(begin,"TBDEBUG 1"))return line;continue;}
        if(!*begin || *begin=='#')continue;
        if(count==STEPS || (count && steps[count-1].op==CMD_EXIT))return line;
        Step *step=&steps[count++];step->line=line;
        if(!parse_step(begin,step))return line;
        if((step->op==CMD_SHOT || step->op==CMD_FAILURE_SHOT || step->op==CMD_VIDEO_SHOT) && ++shot_count>SHOTS)return line;
    }
    return count && steps[count-1].op==CMD_EXIT?0:line+1;
}
static void finish(HWND window,const char *status,unsigned line)
{
    char report[128];
    snprintf(report,sizeof(report),"status=%s\r\nline=%u\r\nscreenshots=%u\r\n",status,line,shots);
    if(!save("RESULT.TXT",report,0))result=1;
    updated=1;
    KillTimer(window,TB_DEBUG_TIMER);
    PostMessageA(window,WM_CLOSE,0,0);
}
void tb_debug_start(HWND window,TbDebugDraw draw)
{
    char path[MAX_PATH],mode[8];
    DWORD len=GetModuleFileNameA(NULL,base,sizeof(base));
    if(!len || len>=sizeof(base))return;
    char *slash=strrchr(base,'\\');if(!slash)return;*slash=0;
    if(!path_join(path,base,"timebridge.ini"))return;
    GetPrivateProfileStringA("Debug","auto_develop","false",mode,sizeof(mode),path);
    if(_stricmp(mode,"true"))return;
    started=GetTickCount();browser=window;draw_ui=draw;
    if(!path_join(output,base,"OUT") || (!CreateDirectoryA(output,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)){
        result=1;PostMessageA(window,WM_CLOSE,0,0);return;
    }
    InitializeCriticalSection(&event_lock);
    active=1;
#ifdef TB_FMP4_STARTUP_TEST
    if(tb_test_fmp4_demux()!=0){result=1;tb_debug_log("fmp4","self-test failed");finish(window,"fmp4_failed",0);return;}
    tb_debug_log("fmp4","init and fragment self-test passed");
    tb_debug_log("media","dual-track buffering self-test passed");
    tb_debug_log("media","local file matched reference: 5 fragments, 30 AVC, 109 AAC");
#endif
#ifdef TB_AVC_DECODE_STARTUP_TEST
    {
        uint32_t peak_bytes=0;
        if(tb_test_avc_decode(&peak_bytes)!=0){result=1;tb_debug_log("avc","decoder frame/reference self-test failed");finish(window,"avc_decode_failed",0);return;}
        tb_debug_log("avc","30 YUV420P frames matched; decoder allocation peak %lu bytes",(unsigned long)peak_bytes);
    }
#endif
    if(!path_join(path,base,"test.tbs")){result=1;finish(window,"script_path",0);return;}
    HANDLE file=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(file==INVALID_HANDLE_VALUE){result=1;finish(window,"script_missing",0);return;}
    DWORD got=0;
    int ok=ReadFile(file,script,sizeof(script),&got,NULL) && got && got<=SCRIPT_BYTES && !memchr(script,0,got);
    CloseHandle(file);
    unsigned line=ok?parse(script):1;
    if(line){result=1;tb_debug_log("script","invalid line %u",line);finish(window,"script_invalid",line);return;}
    if(!SetTimer(window,TB_DEBUG_TIMER,60,NULL)){result=1;finish(window,"timer_failed",0);}
}
void tb_debug_tick(HWND window,TbDebugDrive drive)
{
    if(!active || updated)return;
    DWORD now=GetTickCount();
    if(!heartbeat || now-heartbeat>=2000){
        char pulse[16];snprintf(pulse,sizeof(pulse),"%lu\n",(unsigned long)now);
        if(!save("PULSE.DAT",pulse,0)){result=1;finish(window,"heartbeat_write",0);return;}
        heartbeat=now;
    }
    Step *s=&steps[next];
    if(!wait_started){wait_started=1;step_tick=now;}
    int state=1;
    const char *error="step_failed";
    if(now-started>=ACTION_BUDGET_MS){state=-1;error="script_timeout";}
    else if(s->op==CMD_EXIT){finish(window,result?"log_write":"ok",s->line);return;}
    else if(s->op==CMD_LOG){
        tb_debug_log(s->arg,"line %u",s->line);flush_events();
        if(result){state=-1;error="log_write";}
    }else if(s->op==CMD_SHOT)state=tb_debug_shot(s->arg)?1:-1;
#ifdef TB_NETWORK_VIDEO
    else if(s->op==CMD_VIDEO_SHOT){
        HWND popup=tb_player_debug_window(window);
        state=popup && capture_shot(s->arg,popup,tb_player_debug_draw)?1:-1;
    }
#endif
    else if(s->op==CMD_FAILURE_SHOT)failure_shot=s->arg;
    else state=drive(window,(TbDebugAction)s->op,s->arg,s->n);
    if(!state){
        waiting=((s->op>=TB_DEBUG_FIRST && s->op<=TB_DEBUG_PAINT) || s->op==TB_DEBUG_WAIT_TEXT || s->op==TB_DEBUG_WAIT_ABSENT || s->op==TB_DEBUG_WAIT_ERROR || s->op==TB_DEBUG_WAIT_VIDEO)?(DWORD)s->n:30000u;
        if(now-step_tick>=waiting){state=-1;error="step_timeout";}
    }
    if(state<0){
        result=1;
        tb_debug_log("failure","line %u operation %u %s",s->line,s->op,error);
        flush_events();
        if(failure_shot)tb_debug_shot(failure_shot);
        finish(window,error,s->line);
    }else if(state>0){++next;wait_started=0;}
}
int tb_debug_stop(HWND window)
{
    if(active && !updated){result=1;finish(window,"cancelled",next<count?steps[next].line:0);}
    return result;
}
