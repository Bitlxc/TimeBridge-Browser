#include "resource_cache.h"
#include "../src/image.h"
#include <stdio.h>
#include <string.h>
#include <windows.h>

int tb_asset_sha256(const unsigned char *data,size_t length,unsigned char digest[32]);

/* Each resource kind has sixteen slots. Probe one four-slot set per key. */
enum { SETS=4, WAYS=4, DIGEST=32, HEADER=4+32+12+128+32+32 };
static char directory[MAX_PATH-16];
static unsigned victim;

int tb_resource_tag(const char *tag)
{
    size_t n=strlen(tag);
    if(n>TB_RESOURCE_TAG_MAX)return 0;
    if(n>=2 && tag[0]=='W' && tag[1]=='/')tag+=2,n-=2;
    if(n<2 || tag[0]!='"' || tag[n-1]!='"')return 0;
    for(size_t i=1;i+1<n;++i){
        unsigned char c=(unsigned char)tag[i];
        if(c<0x21 || c>0x7e || c=='"')return 0;
    }
    return 1;
}

static int open_directory(void)
{
    if(directory[0])return 1;
    char path[MAX_PATH];
    DWORD length=GetTempPathA(sizeof(path),path);
    if(!length || length+sizeof("TimeBridge-Resources-v1")>sizeof(directory))return 0;
    strcat(path,"TimeBridge-Resources-v1");
    if(!CreateDirectoryA(path,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS)return 0;
    strcpy(directory,path);
    return 1;
}

static void path_for(char *path,unsigned kind,const unsigned char *key,unsigned way)
{
    sprintf(path,"%s\\%c%02u.bin",directory,kind==TB_RESOURCE_CSS?'c':'i',
            (key[0]%SETS)*WAYS+way);
}

static void put32(unsigned char *p,unsigned n)
{
    for(unsigned i=0;i<4;++i){p[i]=(unsigned char)n;n>>=8;}
}

static unsigned get32(const unsigned char *p)
{
    return p[0]|((unsigned)p[1]<<8)|((unsigned)p[2]<<16)|((unsigned)p[3]<<24);
}

static int key_matches(const unsigned char *header,const unsigned char *key)
{
    return !memcmp(header,"TBR1",4) && !memcmp(header+4,key,DIGEST);
}

static int decode_header(const unsigned char *header,unsigned kind,TbResourceMeta *meta)
{
    unsigned char check[DIGEST];
    if(tb_asset_sha256(header,HEADER-DIGEST,check) || memcmp(check,header+HEADER-DIGEST,DIGEST))return 0;
    meta->length=get32(header+36);
    meta->charset=get32(header+40);
    meta->image=get32(header+44);
    memcpy(meta->etag,header+48,sizeof(meta->etag));
    if(!meta->length || !memchr(meta->etag,0,sizeof(meta->etag)) || !tb_resource_tag(meta->etag))return 0;
    if(meta->charset!=65001 && meta->charset!=936 && meta->charset!=1252)return 0;
    return kind==TB_RESOURCE_CSS?meta->image==0:meta->image==TB_IMG_PNG || meta->image==TB_IMG_JPEG ||
           (meta->image==TB_IMG_SVG && meta->length<=TB_SVG_CAP) ||
           (meta->image==TB_IMG_GIF && meta->length<=TB_GIF_CAP);
}

int tb_resource_read(unsigned kind,const unsigned char key[TB_RESOURCE_KEY_SIZE],TbResourceMeta *meta,unsigned char *body,unsigned cap)
{
    if(!open_directory())return 0;
    for(unsigned way=0;way<WAYS;++way){
        char path[MAX_PATH];
        unsigned char header[HEADER],check[DIGEST];
        path_for(path,kind,key,way);
        FILE *f=fopen(path,"rb");
        if(!f)continue;
        int match=fread(header,1,sizeof(header),f)==sizeof(header) && key_matches(header,key);
        int ok=match && decode_header(header,kind,meta) && meta->length<=cap &&
               fread(body,1,meta->length,f)==meta->length && fgetc(f)==EOF && !ferror(f) &&
               !tb_asset_sha256(body,meta->length,check) &&
               !memcmp(check,header+HEADER-2*DIGEST,DIGEST);
        fclose(f);
        if(ok){body[meta->length]=0;return 1;}
    }
    return 0;
}

void tb_resource_remove(unsigned kind,const unsigned char key[TB_RESOURCE_KEY_SIZE])
{
    if(!directory[0])return;
    for(unsigned way=0;way<WAYS;++way){
        char path[MAX_PATH];
        unsigned char header[4+DIGEST];
        path_for(path,kind,key,way);
        FILE *f=fopen(path,"rb");
        if(!f)continue;
        int match=fread(header,1,sizeof(header),f)==sizeof(header) && key_matches(header,key);
        fclose(f);
        if(match)DeleteFileA(path);
    }
}

static unsigned choose_way(unsigned kind,const unsigned char *key)
{
    unsigned free_way=WAYS;
    for(unsigned way=0;way<WAYS;++way){
        char path[MAX_PATH];
        unsigned char header[4+DIGEST];
        path_for(path,kind,key,way);
        FILE *f=fopen(path,"rb");
        if(!f){if(free_way==WAYS)free_way=way;continue;}
        int complete=fread(header,1,sizeof(header),f)==sizeof(header);
        fclose(f);
        if(complete && key_matches(header,key))return way;
        if(!complete && free_way==WAYS)free_way=way;
    }
    return free_way<WAYS?free_way:victim++%WAYS;
}

void tb_resource_store(unsigned kind,const unsigned char key[TB_RESOURCE_KEY_SIZE],const TbResourceMeta *meta,const unsigned char *body)
{
    if(!open_directory())return;
    unsigned char header[HEADER]={0};
    char path[MAX_PATH],scratch[MAX_PATH];
    memcpy(header,"TBR1",4);
    memcpy(header+4,key,DIGEST);
    put32(header+36,meta->length);
    put32(header+40,meta->charset);
    put32(header+44,meta->image);
    strcpy((char *)header+48,meta->etag);
    if(tb_asset_sha256(body,meta->length,header+HEADER-2*DIGEST) ||
       tb_asset_sha256(header,HEADER-DIGEST,header+HEADER-DIGEST))return;
    if(!GetTempFileNameA(directory,"tbr",0,scratch))return;
    FILE *f=fopen(scratch,"wb");
    if(f){
        int written=fwrite(header,1,sizeof(header),f)==sizeof(header) &&
                    fwrite(body,1,meta->length,f)==meta->length;
        if(!fclose(f) && written){
            path_for(path,kind,key,choose_way(kind,key));
            DeleteFileA(path);
            if(MoveFileA(scratch,path))return;
        }
    }
    DeleteFileA(scratch);
}
