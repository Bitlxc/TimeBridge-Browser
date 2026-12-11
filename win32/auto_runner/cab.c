#define WIN32_LEAN_AND_MEAN
#define WINVER 0x0400
#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <string.h>
#include "cab.h"

/* One folder, no compression or spanning. Block size is bounded by CAB. */
#define BLOCK 32768u
#define FILES 16
static unsigned char block[BLOCK];
typedef struct {char name[64];DWORD size;} Member;

static int member_ok(const char *name)
{
    size_t n=strlen(name);
    if(!strcmp(name,"DEBUG.LOG") || !strcmp(name,"RESULT.TXT") || !strcmp(name,"AGENT.LOG"))return 1;
    if(n<11 || n>=64 || strcmp(name+n-4,".bmp") || name[3]!='-' || name[5]!='-')return 0;
    for(size_t i=0;i<n-4;++i){
        unsigned char c=(unsigned char)name[i];
        if(!((c>='0'&&c<='9') || (i>=6 && ((c>='a'&&c<='z') || (c>='A'&&c<='Z') || c=='_' || c=='-')) || i==3 || i==5))return 0;
    }
    return 1;
}
static int raw(FILE *f,const void *p,size_t n){return fwrite(p,1,n,f)==n;}
static int u16(FILE *f,unsigned n)
{
    unsigned char v[2]={(unsigned char)n,(unsigned char)(n>>8)};
    return raw(f,v,2);
}
static int u32(FILE *f,DWORD n){return u16(f,(unsigned)n) && u16(f,(unsigned)(n>>16));}
static int header(FILE *f,unsigned count,DWORD offset,DWORD data)
{
    unsigned blocks=(unsigned)((data+BLOCK-1)/BLOCK);
    return raw(f,"MSCF",4) && u32(f,0) && u32(f,offset+data+blocks*8u) && u32(f,0) &&
           u32(f,44) && u32(f,0) && u16(f,0x0103) && u16(f,1) && u16(f,count) &&
           u16(f,0) && u16(f,0) && u16(f,0) && u32(f,offset) && u16(f,blocks) && u16(f,0);
}
static int flush_block(FILE *out,unsigned used)
{
    return u32(out,0) && u16(out,used) && u16(out,used) && raw(out,block,used);
}
int tb_cab_make(const char *dir)
{
    if(strlen(dir)+70>=MAX_PATH)return 0;
    char path[MAX_PATH],temp[MAX_PATH],cab[MAX_PATH];
    sprintf(path,"%s\\OUT\\*",dir);
    WIN32_FIND_DATAA found;
    HANDLE find=FindFirstFileA(path,&found);
    if(find==INVALID_HANDLE_VALUE)return 0;
    Member members[FILES];
    unsigned count=0;
    DWORD total=0,offset=44;
    int ok=1;
    do {
        if((found.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY) || !member_ok(found.cFileName))continue;
        if(count==FILES || found.nFileSizeHigh || found.nFileSizeLow>TB_CAB_LIMIT-total){ok=0;break;}
        Member *m=&members[count++];
        strcpy(m->name,found.cFileName);
        m->size=found.nFileSizeLow;
        total+=m->size;
        offset+=16+(DWORD)strlen(m->name)+1;
    }while(FindNextFileA(find,&found));
    if(GetLastError()!=ERROR_NO_MORE_FILES)ok=0;
    FindClose(find);
    if(!ok || !count || !total)return 0;
    sprintf(temp,"%s\\CAB.TMP",dir);
    sprintf(cab,"%s\\RESULT.CAB",dir);
    FILE *out=fopen(temp,"wb");
    if(!out)return 0;
    ok=header(out,count,offset,total);
    DWORD position=0;
    for(unsigned i=0;ok && i<count;++i){
        Member *m=members+i;
        ok=u32(out,m->size) && u32(out,position) && u16(out,0) && u16(out,0x21) && u16(out,0) &&
           u16(out,0x20) && raw(out,m->name,strlen(m->name)+1);
        position+=m->size;
    }
    unsigned used=0;
    for(unsigned i=0;ok && i<count;++i){
        Member *m=members+i;
        strcpy(path,dir);strcat(path,"\\OUT\\");strcat(path,m->name);
        FILE *in=fopen(path,"rb");
        if(!in){ok=0;break;}
        for(DWORD left=m->size;ok && left;){
            unsigned n=left<BLOCK-used?(unsigned)left:BLOCK-used;
            if(fread(block+used,1,n,in)!=n){ok=0;break;}
            used+=n;left-=n;
            if(used==BLOCK){ok=flush_block(out,used);used=0;}
        }
        if(fgetc(in)!=EOF || ferror(in))ok=0;
        fclose(in);
    }
    if(ok && used)ok=flush_block(out,used);
    if(ok)ok=fflush(out)==0 && FlushFileBuffers((HANDLE)_get_osfhandle(_fileno(out)));
    if(fclose(out))ok=0;
    if(ok)ok=MoveFileA(temp,cab);
    if(!ok)DeleteFileA(temp);
    return ok;
}
