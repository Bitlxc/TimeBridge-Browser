#include "html_entity.h"
#include <stdint.h>
#include <string.h>
#include "html_entities.inc"

static size_t numeric(const char *s,size_t cap,unsigned char *bytes,unsigned *size)
{
    uint32_t v=0;
    unsigned i=2,base=10,first;
    if(i<cap && (s[i]=='x' || s[i]=='X')){++i;base=16;}
    first=i;
    for(;i<cap && s[i]!=';';++i){
        unsigned c=(unsigned char)s[i],d;
        if(c>='0' && c<='9')d=c-'0';
        else if(base==16 && (c|32u)>='a' && (c|32u)<='f')d=(c|32u)-'a'+10u;
        else break;
        if(i>=12)return 0;
        if(v>(0x10ffffu-d)/base)return 0;
        v=v*base+d;
    }
    if(i==first || v<32 || v==127 || (v>=0xd800 && v<=0xdfff))return 0;
    if(v>=0x80 && v<0xa0){
        /* HTML's legacy Windows-1252 remapping for numeric references.
         * The reader does not emit the five unmapped control values. */
        static const uint16_t c1[]={
            0x20ac,0,0x201a,0x0192,0x201e,0x2026,0x2020,0x2021,
            0x02c6,0x2030,0x0160,0x2039,0x0152,0,0x017d,0,
            0,0x2018,0x2019,0x201c,0x201d,0x2022,0x2013,0x2014,
            0x02dc,0x2122,0x0161,0x203a,0x0153,0,0x017e,0x0178
        };
        v=c1[v-0x80];if(!v)return 0;
    }
    if(v==160)v=' ';
    *size=v<128?1u:v<2048?2u:v<65536?3u:4u;
    for(unsigned j=*size-1;j;j--){bytes[j]=(unsigned char)(0x80|(v&63));v>>=6;}
    bytes[0]=(unsigned char)(v|((unsigned[]){0,0,0xc0,0xe0,0xf0})[*size]);
    return i<cap && s[i]==';'?i+1:i;
}

static int ascii_alnum(unsigned c)
{
    return (c>='0' && c<='9') || ((c|32u)>='a' && (c|32u)<='z');
}

size_t tb_html_entity(const char *s,size_t cap,unsigned char bytes[TB_ENTITY_UTF8_MAX],unsigned *size)
{
    unsigned length=0,lo,hi;
    const unsigned char *keys;
    if(cap<3 || s[0]!='&')return 0;
    if(s[1]=='#')return numeric(s,cap,bytes,size);
    /* Common XML entities take the short path. All other names are bounded
     * ASCII spans and only search their own length bucket. */
#define FAST(t,c) do { if(cap>=sizeof(t) && !strncmp(s+1,t,sizeof(t)-1u)){ *size=1;bytes[0]=(c);return sizeof(t); } } while(0)
    switch(s[1]){
    case 'a': FAST("amp;",'&'); FAST("apos;",'\''); break;
    case 'g': FAST("gt;",'>'); break;
    case 'l': FAST("lt;",'<'); break;
    case 'n': FAST("nbsp;",' '); break;
    case 'q': FAST("quot;",'"'); break;
    }
#undef FAST
    while(length<TB_ENTITY_NAME_MAX && length+1u<cap && ascii_alnum((unsigned char)s[length+1u]))++length;
    if(!length || length+1u>=cap || s[length+1u]!=';')return 0;
    lo=entity_buckets[length].first;hi=entity_buckets[length+1].first;
    keys=entity_names+entity_buckets[length].offset;
    while(lo<hi){
        unsigned mid=lo+(hi-lo)/2;
        int cmp=memcmp(s+1,keys+(mid-entity_buckets[length].first)*length,length);
        if(cmp<0)hi=mid;
        else if(cmp>0)lo=mid+1;
        else {
            unsigned ref=entity_refs[mid],n=ref>>13;
            const unsigned char *value=entity_values+(ref&8191u);
            if(n==1 && (value[0]<32 || value[0]==127))return 0;
            if(n==2 && value[0]==0xc2 && value[1]==0xa0){bytes[0]=' ';*size=1;}
            else {memcpy(bytes,value,n);*size=n;}
            return length+2u;
        }
    }
    return 0;
}
