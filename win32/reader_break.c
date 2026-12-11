#include "reader_break.h"
#include "reader_symbols.h"
#include <stdint.h>
#include <string.h>

enum { WORD, EAST, OPEN, CLOSE, SPACE, HARD, GLUE };
/* A pair of bitsets, not a second copy of the document. A continuing native
 * unit has neither bit; a GBK trail byte can look like an ASCII letter. */
static TbBreakMap reader_map;
static int classify(unsigned c,int wide)
{
    if(c<128){if(c=='\r'||c=='\n')return HARD;return c==' '||c=='\t'?SPACE:WORD;}
    if(wide){switch(c){
        case 0xa0:case 0x202f:return GLUE;
        case 0xff0c:case 0x3002:case 0x3001:case 0xff1b:case 0xff1a:case 0xff01:case 0xff1f:case 0xff09:
        case 0x300b:case 0x3011:case 0x300d:case 0x300f:case 0x3009:case 0x201d:case 0x2019:case 0x3015:case 0xff3d:case 0xff5d:return CLOSE;
        case 0xff08:case 0x300a:case 0x3010:case 0x300c:case 0x300e:case 0x3008:case 0x201c:case 0x2018:case 0x3014:case 0xff3b:case 0xff5b:return OPEN;
        default:return (c>=0x2e80 && c<=0x9fff) || (c>=0xf900 && c<=0xfaff) || (c>=0x20000 && c<=0x323af)?EAST:WORD;}}
    switch(c){
        case TB_READER_NBSP_ANSI:case TB_READER_NNBSP_ANSI:return GLUE;
        case 0xa3ac:case 0xa1a3:case 0xa1a2:case 0xa3bb:case 0xa3ba:case 0xa3a1:case 0xa3bf:case 0xa3a9:
        case 0xa1b7:case 0xa1bf:case 0xa1b9:case 0xa1bb:case 0xa1b5:case 0xa1b1:case 0xa1af:case 0xa1b3:case 0xa3dd:case 0xa3fd:return CLOSE;
        case 0xa3a8:case 0xa1b6:case 0xa1be:case 0xa1b8:case 0xa1ba:case 0xa1b4:case 0xa1b0:case 0xa1ae:case 0xa1b2:case 0xa3db:case 0xa3fb:return OPEN;
        default:return c>=256?EAST:WORD;}
}
static unsigned take(const void *data,int *i,int n,int wide)
{
    if(wide){const uint16_t *p=data;unsigned c=p[(*i)++];
        if(c>=0xd800 && c<=0xdbff && *i<n && p[*i]>=0xdc00 && p[*i]<=0xdfff)
            c=0x10000+((c-0xd800)<<10)+(p[(*i)++]-0xdc00);
        return c;}
    const unsigned char *p=data;unsigned c=p[(*i)++];
    if(c>=0x81 && c<=0xfe && *i<n && p[*i]>=0x40 && p[*i]<=0xfe && p[*i]!=0x7f)c=c*256+p[(*i)++];
    return c;
}
static int allowed(int prev,int cur)
{
    if(prev==HARD || cur==HARD)return 1;
    if(prev==GLUE || cur==GLUE)return 0;
    return prev!=OPEN && cur!=CLOSE && cur!=SPACE && !(prev==WORD && cur==WORD);
}
unsigned tb_break_scan(const void *text,int *offset,int units,int wide,int *previous,unsigned *glyph)
{
    int start=*offset;
    *glyph=take(text,offset,units,wide);
    int current=classify(*glyph,wide);
    unsigned flags=(!start || allowed(*previous,current))?TB_BREAK_SCAN_BOUNDARY:0;
    if(current==SPACE)flags|=TB_BREAK_SCAN_SPACE;
    if(current==HARD)flags|=TB_BREAK_SCAN_HARD;
    if(current==WORD && *glyph>=128)flags|=TB_BREAK_SCAN_UNCLASSIFIED;
    *previous=current;
    return flags;
}
static void set(uint32_t *bits,int i){bits[i>>5]|=1u<<(i&31);}
static unsigned bit(const uint32_t *bits,int i){return (bits[i>>5]>>(i&31))&1u;}
int tb_break_boundary(const TbBreakMap *map,int at){return (int)bit(map->breaks,at);}
int tb_break_map_prepare(TbBreakMap *map,const void *text,int n,int wide)
{
    map->indexed=-1;if(!text || n<=0 || n>TB_BREAK_MAX)return 0;
    size_t bytes=((unsigned)n/32+1)*sizeof(*map->breaks);memset(map->breaks,0,bytes);memset(map->spaces,0,bytes);
    int relevant=0,eastern=0,glue=0,prev=HARD;
    for(int i=0;i<n;){int j=i,cur=classify(take(text,&i,n,wide),wide);
        if(allowed(prev,cur))set(map->breaks,j);
        if(cur==SPACE || cur==HARD)set(map->spaces,j);
        if(cur==CLOSE || cur==OPEN)relevant=1;
        if(cur==EAST)eastern=1;
        if(cur==GLUE)glue=1;
        prev=cur;}
    set(map->breaks,n);map->encoding=wide;if(glue || (relevant && eastern))map->indexed=n;return map->indexed==n;
}
/* A control may ask about a shorter slice rather than its full read-only
 * buffer. In that case decode exactly the supplied span, without guessing its
 * document offset. Never retain EDIT-owned pointers. */
static int slice_query(const void *text,int at,int n,int action,int wide)
{
    int last=0,prev=HARD;
    for(int i=0;i<n;){int j=i,cur=classify(take(text,&i,n,wide),wide);
        if(allowed(prev,cur)){if(j>at){if(action==TB_BREAK_RIGHT)return j;if(action==TB_BREAK_LEFT)break;}else last=j;}
        prev=cur;}
    return action==TB_BREAK_LEFT?last:action==TB_BREAK_RIGHT?n:0;
}
int tb_break_map_query(const TbBreakMap *map,const void *text,int at,int n,int action,int wide)
{
    if(!text || n<=0 || action<0 || action>TB_BREAK_DELIMITER)return 0;
    if(at<0)at=0;
    if(at>n)at=n;
    if(action==TB_BREAK_LEFT && at==n)--at;
    if(n!=map->indexed || wide!=map->encoding){
        if(action==TB_BREAK_DELIMITER){ /* ASCII whitespace cannot be a GBK trail. */
            if(at==n)return 0;
            unsigned c=wide?((const uint16_t*)text)[at]:((const unsigned char*)text)[at];
            return c==' ' || c=='\t' || c=='\r' || c=='\n';
        }
        return slice_query(text,at,n,action,wide);
    }
    if(action==TB_BREAK_DELIMITER)return at<n && bit(map->spaces,at);
    if(action==TB_BREAK_LEFT){while(at>0 && !bit(map->breaks,at)){if((at&31)==31 && !map->breaks[at>>5])at-=31;--at;}return at<0?0:at;}
    if(at==n)return n;
    for(++at;at<n && !bit(map->breaks,at);++at)if(!(at&31) && !map->breaks[at>>5])at+=31;
    return at>n?n:at;
}

int tb_break_prepare(const void *text,int n,int wide)
{
    return tb_break_map_prepare(&reader_map,text,n,wide);
}
int tb_break_query(const void *text,int at,int n,int action,int wide)
{
    return tb_break_map_query(&reader_map,text,at,n,action,wide);
}
