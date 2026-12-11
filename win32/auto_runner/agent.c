#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0400
#define _WIN32_WINNT 0x0400
#include <windows.h>
#include <wininet.h>
#include <mbedtls/md.h>
#include <mbedtls/sha256.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cab.h"

#define RESULT_LIMIT (TB_CAB_LIMIT+65536ul)
#define APP_LIMIT (16ul*1024ul*1024ul)
#define JOB_LIMIT 9999999ul
#define LOCAL_BUDGET (11ul*60ul*1000ul)
#define STALE_PULSE (35ul*1000ul)
#define POLL_TIME 3000

static char root[MAX_PATH],server[64],device[33];
static unsigned char key[32],buffer[32768];
static HINTERNET session,connection;
static unsigned nonce;

typedef struct {DWORD size;char hash[65];} Object;
typedef struct {DWORD seq;char id[33];Object object[3];} Job;
static const char *const filenames[]={"TB98.EXE","test.tbs","timebridge.ini"};

static int ascii_id(const char *s,unsigned low,unsigned high)
{
    size_t n=strlen(s);
    return n>=low && n<=high && strspn(s,"abcdefghijklmnopqrstuvwxyz0123456789-")==n;
}
static int lower_hex(const char *s,unsigned n)
{
    return strlen(s)==n && strspn(s,"0123456789abcdef")==n;
}
static int hex_value(char c){return c>='a'?c-'a'+10:c-'0';}
static void hex_encode(char dst[65],const unsigned char bytes[32])
{
    const char symbols[]="0123456789abcdef";
    for(unsigned i=0;i<32;++i){dst[2*i]=symbols[bytes[i]>>4];dst[2*i+1]=symbols[bytes[i]&15];}
    dst[64]=0;
}
static int same_mac(const char *a,const char *b)
{
    unsigned diff=0;
    if(!lower_hex(a,64))return 0;
    for(unsigned i=0;i<64;++i)diff|=(unsigned)(a[i]^b[i]);
    return !diff;
}
static int sign(char mac[65],const char *verb,const char *path,const char *hash)
{
    unsigned char digest[32];
    char message[340];
    int n=snprintf(message,sizeof(message),"%s %s %s",verb,path,hash);
    if(n<0 || (unsigned)n>=sizeof(message) || mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
        key,sizeof(key),(const unsigned char *)message,(size_t)n,digest))return 0;
    hex_encode(mac,digest);return 1;
}
static int path_join(char out[MAX_PATH],const char *dir,const char *name)
{
    if(strlen(dir)+strlen(name)+1>=MAX_PATH)return 0;
    strcpy(out,dir);strcat(out,"\\");strcat(out,name);return 1;
}
static int output_path(char out[MAX_PATH],const char *dir,const char *name)
{
    char sub[MAX_PATH];return path_join(sub,dir,"OUT") && path_join(out,sub,name);
}
static int write_text(const char *dir,const char *name,const char *text,int append)
{
    char path[MAX_PATH];
    if(!path_join(path,dir,name))return 0;
    HANDLE f=CreateFileA(path,GENERIC_WRITE,FILE_SHARE_READ,NULL,append?OPEN_ALWAYS:CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    if(append)SetFilePointer(f,0,NULL,FILE_END);
    DWORD len=(DWORD)strlen(text),written;
    int ok=WriteFile(f,text,len,&written,NULL) && written==len && FlushFileBuffers(f);
    return CloseHandle(f) && ok;
}
static int read_text(const char *dir,const char *name,char *dst,unsigned cap)
{
    char path[MAX_PATH];DWORD got;
    if(!path_join(path,dir,name))return 0;
    HANDLE f=CreateFileA(path,GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE,NULL,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,NULL);
    if(f==INVALID_HANDLE_VALUE)return 0;
    int ok=ReadFile(f,dst,cap,&got,NULL) && got<cap && !memchr(dst,0,got);
    CloseHandle(f);
    if(ok)dst[got]=0;
    return ok;
}
static int file_hash(FILE *file,DWORD cap,Object *out)
{
    mbedtls_sha256_context sha;
    unsigned char digest[32];
    unsigned n;
    out->size=0;
    mbedtls_sha256_init(&sha);
    int ok=!mbedtls_sha256_starts(&sha,0);
    while(ok && (n=(unsigned)fread(buffer,1,sizeof(buffer),file))!=0){
        if(n>cap-out->size){ok=0;break;}
        out->size+=n;
        ok=!mbedtls_sha256_update(&sha,buffer,n);
    }
    ok=ok && !ferror(file) && !mbedtls_sha256_finish(&sha,digest);
    mbedtls_sha256_free(&sha);
    if(ok)hex_encode(out->hash,digest);
    return ok;
}

static HINTERNET request(const char *verb,const char *path,const char *digest)
{
    char mac[65],header[180];
    if(!sign(mac,verb,path,digest))return NULL;
    HINTERNET req=HttpOpenRequestA(connection,verb,path,NULL,NULL,NULL,
        INTERNET_FLAG_RELOAD|INTERNET_FLAG_NO_CACHE_WRITE|INTERNET_FLAG_NO_AUTO_REDIRECT|
        INTERNET_FLAG_NO_COOKIES|INTERNET_FLAG_NO_AUTH|INTERNET_FLAG_NO_UI,0);
    if(!req)return NULL;
    snprintf(header,sizeof(header),"X-TB-Auth: %s\r\nX-TB-SHA256: %s\r\n",mac,digest);
    if(HttpAddRequestHeadersA(req,header,(DWORD)-1,HTTP_ADDREQ_FLAG_ADD))return req;
    InternetCloseHandle(req);return NULL;
}
static DWORD status(HINTERNET req)
{
    DWORD code=0,len=sizeof(code);
    if(!HttpQueryInfoA(req,HTTP_QUERY_STATUS_CODE|HTTP_QUERY_FLAG_NUMBER,&code,&len,NULL))return 0;
    return code;
}
static int authenticated_text(HINTERNET req,const char *path,char *out,unsigned cap)
{
    char mac[65],expected[65],hash[65];
    unsigned char digest[32];
    DWORD used=0,n,len=sizeof(mac);
    strcpy(mac,"X-TB-Reply");
    if(!HttpQueryInfoA(req,HTTP_QUERY_CUSTOM,mac,&len,NULL))return 0;
    do {
        if(used==cap || !InternetReadFile(req,out+used,cap-used,&n))return 0;
        used+=n;
    }while(n);
    if(memchr(out,0,used) || mbedtls_sha256((const unsigned char *)out,used,digest,0))return 0;
    out[used]=0;hex_encode(hash,digest);
    return sign(expected,"R",path,hash) && same_mac(mac,expected);
}
static int get_text(const char *path,char *out,unsigned cap)
{
    HINTERNET req=request("GET",path,"-");
    if(!req)return 0;
    int ok=HttpSendRequestA(req,NULL,0,NULL,0) && status(req)==200 && authenticated_text(req,path,out,cap);
    InternetCloseHandle(req);return ok;
}
static int download(const Job *job,unsigned index,const char *dir)
{
    char url[160],out[MAX_PATH],tmp[MAX_PATH];
    if(!path_join(out,dir,filenames[index]) || !path_join(tmp,dir,"DL.TMP"))return 0;
    const Object *target=job->object+index;
    Object actual;
    FILE *f=fopen(out,"rb");
    if(f){
        int valid=file_hash(f,target->size,&actual) && actual.size==target->size && !strcmp(actual.hash,target->hash);
        fclose(f);
        if(valid)return 1;
        if(!DeleteFileA(out))return 0;
    }
    snprintf(url,sizeof(url),"/v1/%s/file/%s/%u",device,job->id,index);
    HINTERNET req=request("GET",url,"-");
    if(!req)return 0;
    int ok=0;
    if(HttpSendRequestA(req,NULL,0,NULL,0) && status(req)==200){
        f=fopen(tmp,"w+b");
        if(f){
            DWORD size=0,n;
            ok=1;
            do {
                if(!InternetReadFile(req,buffer,sizeof(buffer),&n) || n>target->size-size || fwrite(buffer,1,n,f)!=n){ok=0;break;}
                size+=n;
            }while(n);
            ok=ok && size==target->size && !fflush(f) && !fseek(f,0,SEEK_SET) &&
               file_hash(f,target->size,&actual) && actual.size==target->size && !strcmp(actual.hash,target->hash);
            if(fclose(f))ok=0;
            if(ok)ok=MoveFileA(tmp,out);
            if(!ok)DeleteFileA(tmp);
        }
    }
    InternetCloseHandle(req);return ok;
}
static int parse_job(char *src,Job *job,DWORD after)
{
    int consumed=0;
    unsigned long seq;
    if(sscanf(src,"TB1 %7lu %32[0-9a-f]%n",&seq,job->id,&consumed)!=2 ||
       !consumed || src[consumed]!='\n' || !lower_hex(job->id,32) || seq<=after || seq>JOB_LIMIT)return 0;
    job->seq=(DWORD)seq;src+=consumed+1;
    const DWORD limit[]={APP_LIMIT,16384,4096};
    for(unsigned i=0;i<3;++i){
        unsigned long size;consumed=0;
        if(sscanf(src,"%9lu %64[0-9a-f]%n",&size,job->object[i].hash,&consumed)!=2 || !consumed ||
           src[consumed]!='\n' || !size || size>limit[i] || !lower_hex(job->object[i].hash,64))return 0;
        job->object[i].size=(DWORD)size;src+=consumed+1;
    }
    return !*src;
}
static DWORD last_done(void)
{
    char path[MAX_PATH],line[24];
    if(!path_join(path,root,"DONE.TXT"))return 0;
    FILE *f=fopen(path,"rb");
    if(!f)return 0;
    DWORD seq=0;
    while(fgets(line,sizeof(line),f)){
        char *end;
        unsigned long n=strtoul(line,&end,10);
        if(!strcmp(end,"\n") && n>seq && n<=JOB_LIMIT)seq=(DWORD)n;
    }
    fclose(f);return seq;
}
static int beat(const Job *job,const char *phase)
{
    char url[196],reply[16];
    DWORD sectors,bytes,free_clusters,clusters,free_mib=0;
    char volume[]={root[0],':','\\',0};
    if(GetDiskFreeSpaceA(volume,&sectors,&bytes,&free_clusters,&clusters)){
        DWORD cluster=sectors*bytes;
        unsigned long long available=(unsigned long long)cluster*free_clusters;
        free_mib=(DWORD)(available>>20);
    }
    snprintf(url,sizeof(url),"/v1/%s/beat/%s/%s/%lu/%lu-%u",device,job->id,phase,
             (unsigned long)free_mib,(unsigned long)GetTickCount(),++nonce);
    return get_text(url,reply,sizeof(reply)) && !strcmp(reply,"cancel\n");
}
static int diagnostic_text(const char *path,const char *text)
{
    char hash[65],reply[16];
    unsigned char digest[32];
    size_t length=strlen(text);
    if(!length || length>512 || mbedtls_sha256((const unsigned char *)text,length,digest,0))return 0;
    hex_encode(hash,digest);
    HINTERNET req=request("POST",path,hash);
    if(!req)return 0;
    INTERNET_BUFFERSA info={0};
    info.dwStructSize=sizeof(info);info.dwBufferTotal=(DWORD)length;
    int ok=HttpSendRequestExA(req,&info,NULL,0,0)!=0;
    DWORD sent=0;
    ok=ok && InternetWriteFile(req,(LPVOID)text,(DWORD)length,&sent) && sent==length;
    ok=ok && HttpEndRequestA(req,NULL,0,0) && status(req)==200 &&
       authenticated_text(req,path,reply,sizeof(reply)) && !strcmp(reply,"ok\n");
    InternetCloseHandle(req);return ok;
}
static int diagnostic_poll(void)
{
    char url[96],message[96],id[33],action[16],reply_path[128],reply[160];
    int consumed=0;
    snprintf(url,sizeof(url),"/v1/%s/diagnostic",device);
    if(!get_text(url,message,sizeof(message)))return 0;
    if(sscanf(message,"D1 %32[0-9a-f] %15[A-Z]%n",id,action,&consumed)!=2 ||
       !lower_hex(id,32) || consumed<=0 || message[consumed]!='\n' || message[consumed+1])return 0;
    if(!strcmp(action,"STATUS")){
        DWORD completed=last_done();
        snprintf(reply,sizeof(reply),"action=STATUS last_completed=%lu\n",(unsigned long)completed);
    }else if(!strcmp(action,"DISK")){
        DWORD sectors,bytes,free_clusters,clusters,free_mib=0;
        char volume[]={root[0],':','\\',0};
        if(GetDiskFreeSpaceA(volume,&sectors,&bytes,&free_clusters,&clusters))
            free_mib=(DWORD)(((unsigned long long)sectors*bytes*free_clusters)>>20);
        snprintf(reply,sizeof(reply),"action=DISK free_mib=%lu\n",(unsigned long)free_mib);
    }else if(!strcmp(action,"VERSION")){
        OSVERSIONINFOA version;
        ZeroMemory(&version,sizeof(version));version.dwOSVersionInfoSize=sizeof(version);
        if(!GetVersionExA(&version))return 0;
        snprintf(reply,sizeof(reply),"action=VERSION runner=1 os=%lu.%lu build=%lu platform=%lu\n",
                 (unsigned long)version.dwMajorVersion,(unsigned long)version.dwMinorVersion,
                 (unsigned long)version.dwBuildNumber,(unsigned long)version.dwPlatformId);
    }else return 0;
    snprintf(reply_path,sizeof(reply_path),"/v1/%s/diagnostic/%s",device,id);
    return diagnostic_text(reply_path,reply);
}
static BOOL CALLBACK request_close(HWND hwnd,LPARAM pid)
{
    DWORD owner;
    char name[32];
    GetWindowThreadProcessId(hwnd,&owner);
    if(owner==(DWORD)pid && GetClassNameA(hwnd,name,sizeof(name)) && !strcmp(name,"TimeBridgeMinimal98"))
        PostMessageA(hwnd,WM_CLOSE,0,0);
    return TRUE;
}
static void record(const char *dir,const char *state,DWORD code)
{
    char path[MAX_PATH],text[192];
    if(!output_path(path,dir,"AGENT.LOG"))return;
    char *name=strrchr(path,'\\');*name++=0;
    snprintf(text,sizeof(text),"state=%s\r\nexit=%lu\r\n",state,(unsigned long)code);
    write_text(path,name,text,1);
}
static void execute(const Job *job,const char *dir)
{
    char exe[MAX_PATH],pulse[32]="",latest[32],out[MAX_PATH];
    if(!path_join(exe,dir,filenames[0]) || !path_join(out,dir,"OUT"))return;
    STARTUPINFOA startup={0};PROCESS_INFORMATION child;
    startup.cb=sizeof(startup);
    if(!CreateProcessA(exe,NULL,NULL,NULL,FALSE,0,NULL,dir,&startup,&child)){
        record(dir,"launch_failed",GetLastError());return;
    }
    CloseHandle(child.hThread);
    DWORD start=GetTickCount(),last=start,previous=start-POLL_TIME,code=1;
    const char *state="exited";
    for(;;){
        DWORD wait=WaitForSingleObject(child.hProcess,300);
        if(wait==WAIT_OBJECT_0)break;
        DWORD now=GetTickCount();
        if(read_text(out,"PULSE.DAT",latest,sizeof(latest)) && strcmp(latest,pulse)){strcpy(pulse,latest);last=now;}
        if(wait!=WAIT_TIMEOUT || now-start>=LOCAL_BUDGET || now-last>=STALE_PULSE){state="browser_timeout";break;}
        if(now-previous>=POLL_TIME){previous=now;if(beat(job,"run")){state="cancelled";break;}}
    }
    if(strcmp(state,"exited")){
        EnumWindows(request_close,(LPARAM)child.dwProcessId);
        if(WaitForSingleObject(child.hProcess,4000)==WAIT_TIMEOUT){
            TerminateProcess(child.hProcess,1);
            WaitForSingleObject(child.hProcess,10000);
        }
    }
    GetExitCodeProcess(child.hProcess,&code);
    CloseHandle(child.hProcess);record(dir,state,code);
}
static int upload(const Job *job,const char *dir)
{
    char path[MAX_PATH],url[160],reply[16],sidecar[90];
    if(!path_join(path,dir,"RESULT.CAB"))return 0;
    FILE *f=fopen(path,"rb");if(!f)return 0;
    Object cab;
    int ok=file_hash(f,RESULT_LIMIT,&cab) && cab.size && !fseek(f,0,SEEK_SET);
    if(!ok){fclose(f);return 0;}
    snprintf(sidecar,sizeof(sidecar),"%s  RESULT.CAB\n",cab.hash);
    if(!write_text(dir,"RESULT.SHA",sidecar,0)){fclose(f);return 0;}
    snprintf(url,sizeof(url),"/v1/%s/result/%s",device,job->id);
    HINTERNET req=request("POST",url,cab.hash);
    if(!req){fclose(f);return 0;}
    INTERNET_BUFFERSA upload_info={0};upload_info.dwStructSize=sizeof(upload_info);upload_info.dwBufferTotal=cab.size;
    ok=HttpSendRequestExA(req,&upload_info,NULL,0,0)!=0;
    for(DWORD left=cab.size;ok && left;){
        DWORD n=left<sizeof(buffer)?left:sizeof(buffer),sent;
        ok=fread(buffer,1,n,f)==n && InternetWriteFile(req,buffer,n,&sent) && sent==n;
        left-=n;
    }
    fclose(f);
    ok=ok && HttpEndRequestA(req,NULL,0,0) && status(req)==200 && authenticated_text(req,url,reply,sizeof(reply)) && !strcmp(reply,"ok\n");
    InternetCloseHandle(req);return ok;
}
static int child_dir(const Job *job,char path[MAX_PATH])
{
    char folder[16];snprintf(folder,sizeof(folder),"R%07lu",(unsigned long)job->seq);
    return path_join(path,root,folder);
}
static int make_dir(const char *path){return CreateDirectoryA(path,NULL) || GetLastError()==ERROR_ALREADY_EXISTS;}
static int exists(const char *dir,const char *name)
{
    char path[MAX_PATH];return path_join(path,dir,name) && GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES;
}
static void remove_file(const char *dir,const char *name)
{
    char path[MAX_PATH];if(path_join(path,dir,name))DeleteFileA(path);
}
static void cleanup_old(DWORD previous)
{
    if(!previous)return;
    char dir[MAX_PATH],out[MAX_PATH],pattern[MAX_PATH];
    Job completed={0};completed.seq=previous;
    if(!child_dir(&completed,dir) || !path_join(out,dir,"OUT") || !path_join(pattern,out,"*"))return;
    WIN32_FIND_DATAA data;HANDLE scan=FindFirstFileA(pattern,&data);
    if(scan!=INVALID_HANDLE_VALUE){
        do {if(!(data.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY))remove_file(out,data.cFileName);}
        while(FindNextFileA(scan,&data));
        FindClose(scan);
    }
    RemoveDirectoryA(out);
    for(unsigned i=0;i<3;++i)remove_file(dir,filenames[i]);
    remove_file(dir,"RESULT.CAB");remove_file(dir,"RESULT.SHA");remove_file(dir,"STARTED");
    remove_file(dir,"CAB.TMP");remove_file(dir,"DL.TMP");
    RemoveDirectoryA(dir);
}
static int run_job(const Job *job,DWORD previous)
{
    char dir[MAX_PATH],out[MAX_PATH],ack[24];
    if(!child_dir(job,dir) || !make_dir(dir) || !path_join(out,dir,"OUT") || !make_dir(out))return 0;
    if(!exists(dir,"RESULT.CAB")){
        if(exists(dir,"STARTED"))record(dir,"interrupted",1);
        else {
            for(unsigned i=0;i<3;++i)if(!download(job,i,dir))return 0;
            if(!write_text(dir,"STARTED",job->id,0))return 0;
            execute(job,dir);
        }
        beat(job,"pack");
        if(!tb_cab_make(dir))return 0;
    }
    beat(job,"upload");
    if(!upload(job,dir))return 0;
    /* Leading newline isolates the next durable record from a torn append. */
    snprintf(ack,sizeof(ack),"\n%lu\n",(unsigned long)job->seq);
    if(!write_text(root,"DONE.TXT",ack,1))return 0;
    cleanup_old(previous);return 1;
}
static int config(char path[MAX_PATH],unsigned *port,int *once)
{
    char text[70];
    DWORD n=GetModuleFileNameA(NULL,root,sizeof(root));
    if(!n || n>=MAX_PATH-85 || !(root[1]==':' && root[2]=='\\'))return 0;
    char *slash=strrchr(root,'\\');if(slash==root+2)return 0;*slash=0;
    if(!path_join(path,root,"AGENT.INI"))return 0;
    GetPrivateProfileStringA("Agent","Server","",server,sizeof(server),path);
    GetPrivateProfileStringA("Agent","Device","",device,sizeof(device),path);
    GetPrivateProfileStringA("Agent","Key","",text,sizeof(text),path);
    if(!lower_hex(text,64) || !ascii_id(device,1,32))return 0;
    unsigned a,b,c,d;int end=0;
    if(sscanf(server,"%3u.%3u.%3u.%3u%n",&a,&b,&c,&d,&end)!=4 || !end || server[end] ||
       b>255 || c>255 || d>255 || !(a==127 || a==10 || (a==192 && b==168) || (a==172 && b>=16 && b<=31)))return 0;
    for(unsigned i=0;i<32;++i)key[i]=(unsigned char)(hex_value(text[i*2])*16+hex_value(text[i*2+1]));
    *port=GetPrivateProfileIntA("Agent","Port",8089,path);
    *once=GetPrivateProfileIntA("Agent","Once",0,path)!=0;
    return *port>0 && *port<65536;
}
int WINAPI WinMain(HINSTANCE instance,HINSTANCE old,LPSTR args,int show)
{
    (void)instance;(void)old;(void)args;(void)show;
    char config_path[MAX_PATH];unsigned port;int once;
    if(!config(config_path,&port,&once))return 2;
    HANDLE mutex=CreateMutexA(NULL,TRUE,"TimeBridgeWin98AutoRunner");
    if(!mutex)return 2;
    if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(mutex);return 2;}
    session=InternetOpenA("TimeBridge-Test/1",INTERNET_OPEN_TYPE_DIRECT,NULL,NULL,0);
    DWORD short_wait=3500,long_wait=10000;
    if(session){
        InternetSetOptionA(session,INTERNET_OPTION_CONNECT_TIMEOUT,&short_wait,sizeof(short_wait));
        InternetSetOptionA(session,INTERNET_OPTION_RECEIVE_TIMEOUT,&long_wait,sizeof(long_wait));
        InternetSetOptionA(session,INTERNET_OPTION_SEND_TIMEOUT,&long_wait,sizeof(long_wait));
        connection=InternetConnectA(session,server,(INTERNET_PORT)port,NULL,NULL,INTERNET_SERVICE_HTTP,0,0);
    }
    int rc=2;
    if(connection){
        DWORD after=last_done();
        for(;;){
            char route[128],manifest[384];Job job;
            if(diagnostic_poll() && once){rc=0;break;}
            snprintf(route,sizeof(route),"/v1/%s/next/%lu/%lu-%u",device,(unsigned long)after,(unsigned long)GetTickCount(),++nonce);
            if(get_text(route,manifest,sizeof(manifest)) && parse_job(manifest,&job,after) && run_job(&job,after)){
                after=job.seq;
                if(once){rc=0;break;}
            }
            Sleep(POLL_TIME);
        }
        InternetCloseHandle(connection);
    }
    if(session)InternetCloseHandle(session);
    CloseHandle(mutex);return rc;
}
