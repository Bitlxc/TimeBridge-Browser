#include "reader_symbols.h"
#include <stddef.h>
#include <string.h>
#include "ui_font/emoji_codes.inc"

/* Always advance on malformed input, never look across a source span edge. */
static unsigned scalar(const unsigned char **at,const unsigned char *end)
{
    const unsigned char *p=*at;
    if(p==end)return 0;
    unsigned c=*p++;
    if(c>=128){
        unsigned n=c<0xc2 || c>0xf4?0:c<0xe0?1:c<0xf0?2:3;
        unsigned v=c&(0x7fu>>(n+1)),i=0;
        while(i<n && p+i<end && (p[i]&0xc0)==0x80)v=(v<<6)|(p[i++]&63);
        if(!n || n!=i || (n==2 && v<0x800) || (n==3 && v<0x10000) ||
           (v>=0xd800 && v<=0xdfff) || v>0x10ffff)c='?';
        else {p+=n;c=v;}
    }
    *at=p;
    return c;
}
static unsigned lookup(unsigned cp)
{
    unsigned lo=0,hi=sizeof(scalars)/sizeof(*scalars);
    while(lo<hi){unsigned m=(lo+hi)/2;if(scalars[m]<cp)lo=m+1;else hi=m;}
    return lo<sizeof(scalars)/sizeof(*scalars) && scalars[lo]==cp?aliases[lo]:0;
}
static const unsigned char *selector_end(const unsigned char *p,const unsigned char *end)
{
    return end-p>=3 && p[0]==0xef && p[1]==0xb8 && (p[2]==0x8e || p[2]==0x8f)?p+3:p;
}
static unsigned keycap(unsigned cp,const unsigned char **at,const unsigned char *end)
{
    unsigned i=cp=='#'?0:cp=='*'?1:cp>='0' && cp<='9'?2+cp-'0':12;
    const unsigned char *p=*at;
    if(i==12 || end-p<3 || (p[0]!=0xe2 && p[0]!=0xef))return 0;
    if(end-p>=3 && p[0]==0xef && p[1]==0xb8 && p[2]==0x8f)p+=3;
    if(end-p>=3 && p[0]==0xe2 && p[1]==0x83 && p[2]==0xa3){*at=p+3;return keycaps[i];}
    return 0;
}
static unsigned tag_flag(const unsigned char **at,const unsigned char *end)
{
    const unsigned char *p=*at;
    if(end-p<24 || p[0]!=0xf3 || scalar(&p,end)!=0xe0067 || scalar(&p,end)!=0xe0062)return 0;
    unsigned k=0;
    for(unsigned i=0;i<3;++i){
        unsigned cp=scalar(&p,end);
        if(cp<0xe0061 || cp>0xe007a)return 0;
        k=(k<<8)|(cp-0xe0000);
    }
    if(scalar(&p,end)!=0xe007f)return 0;
    unsigned i=k==0x656e67?0:k==0x736374?1:k==0x776c73?2:3;
    if(i==3)return 0;
    *at=p;
    return tagged[i];
}

int tb_reader_alias_utf8(const char *src,int bytes,uint16_t *dst,int cap)
{
    if(bytes<0 || cap<0)return 0;
    const unsigned char *p=(const unsigned char *)src,*end=p+bytes;
    int used=0;
    while(p<end){
        if(used==cap)return 0;
        unsigned cp=scalar(&p,end),alias=0,secondary=0;
        if(cp<128)alias=keycap(cp,&p,end);
        else if(cp==0xa0 || cp==0x202f)alias=cp==0xa0?TB_READER_NBSP:TB_READER_NNBSP;
        else if(cp==0xa9 || cp==0xae || cp==0xb6 || (cp>=0x2000 && (cp<0x3300 || cp>=0x1f000))){
            if(cp>=0x1f1e6 && cp<0x1f200 && end-p>=4 && *p==0xf0){
                const unsigned char *next=p;
                unsigned other=scalar(&next,end);
                if(other>=0x1f1e6 && other<0x1f200){
                    /* Pair from the left even if no matching flag is baked. */
                    alias=regions[(cp-0x1f1e6)*26+other-0x1f1e6];
                    if(!alias)secondary=lookup(other);
                    p=next;
                }
            }else if(cp==0x1f3f4)alias=tag_flag(&p,end);
            if(!alias)alias=lookup(cp);
            if(alias){
                p=selector_end(p,end);
                /* Unsupported pictograph joins degrade to visible component
                 * glyphs, not a question mark for the join control. */
                if(cp>=0x1f000 && end-p>=6 && !memcmp(p,"\xe2\x80\x8d",3)){
                    const unsigned char *next=p+3;
                    unsigned glyph=scalar(&next,end);
                    if((glyph>=0x1f000 || (glyph>=0x2600 && glyph<=0x27bf)) && lookup(glyph))p+=3;
                }
            }
        }
        dst[used++]=(uint16_t)(alias?alias:cp<=0xffff?cp:'?');
        if(secondary){if(used==cap)return 0;dst[used++]=(uint16_t)secondary;}
    }
    return used;
}
