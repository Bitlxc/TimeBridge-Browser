#include "article.h"
#include <string.h>
/* A bounded UTF-8 Markdown reader, not HTML expansion: source tags and links
 * never execute. Shares the exact same styled article and table renderer. */
static void append(TbArticle *a,const char *p,size_t n,unsigned flags)
{
    if(a->truncated || !n)return;
    unsigned start=a->len;
    if(n>TB_ART_TEXT-start){n=TB_ART_TEXT-start;while(n && ((unsigned char)p[n]&0xc0)==0x80)--n;a->truncated=1;}
    memcpy(a->text+start,p,n);a->len+=(unsigned)n;
    if(flags && n && a->runs<TB_ART_RUNS)a->run[a->runs++]=(TbTextRun){(unsigned short)start,(unsigned short)a->len,(unsigned short)flags,0,0,0,0,0,0,0};
}
/* Bounded, single-line literal labels. Leave unsupported forms readable. */
static const char *link_text(TbArticle *a,const char *p,const char *end,unsigned flags)
{
    const char *label=p+1,*q=label;
    while(q<end && *q!=']' && *q!='[' && *q!='`' && *q!='*' && *q!='\\')++q;
    if(q==label || end-q<3 || q[0]!=']' || q[1]!='(')return NULL;
    const char *url=q+2,*e=url;
    while(e<end && (size_t)(e-url)<=TB_ADDRESS_LIMIT && *e!=')'){
        unsigned char c=(unsigned char)*e;if(c<=32 || c>=127 || c=='(' || c=='\\' || c=='<' || c=='>')return NULL;++e;
    }
    size_t n=(size_t)(e-url),len=(size_t)(q-label);
    if(!n || n>TB_ADDRESS_LIMIT || n+1>sizeof(a->refs)-a->ref_used || e==end || *e!=')' || a->count>=64 || a->runs>=TB_ART_RUNS || len>TB_ART_TEXT-a->len)return NULL;
    TbArticleMark *m=&a->mark[a->count++];*m=(TbArticleMark){.offset=a->len,.kind=TB_ART_LINK,.value=a->refs+a->ref_used};a->ref_used+=(unsigned)n+1;memcpy(m->value,url,n);m->value[n]=0;
    append(a,label,len,0);
    a->run[a->runs++]=(TbTextRun){(unsigned short)m->offset,(unsigned short)a->len,(unsigned short)flags,(unsigned short)a->count,0,0,0,0,0,0};
    return e+1;
}
static void inline_text(TbArticle *a,const char *p,const char *end,unsigned flags)
{
    const char *start=p;
    while(p<end && !a->truncated){const char *q=p;while(q<end && *q!='`' && *q!='*' && *q!='[')++q;
        append(a,p,(size_t)(q-p),flags);if(q==end)break;
        if(*q=='['){const char *next=(q==start || (q[-1]!='!' && q[-1]!='\\'))?link_text(a,q,end,flags):NULL;
            if(next)p=next;else{append(a,q,1,flags);p=q+1;}continue;}
        int n=*q=='`'?1:(end-q>=2 && q[1]=='*'?2:0);
        const char *e=q+(n?n:1);
        while(n && end-e>=n && memcmp(e,q,(size_t)n))++e;
        if(n && end-e>=n && e>q+n){append(a,q+n,(size_t)(e-q-n),flags|(n==1?TB_RUN_CODE:TB_RUN_BOLD));p=e+n;}
        else{append(a,q,1,flags);p=q+1;}
    }
}
static void trim(const char **p,const char **e){while(*p<*e && (**p==' ' || **p=='\t'))++*p;while(*e>*p && ((*e)[-1]==' ' || (*e)[-1]=='\t'))--*e;}
static unsigned cells(TbArticle *a,const char *p,const char *end,int divider,unsigned flags)
{
    trim(&p,&end);if(p==end || !memchr(p,'|',(size_t)(end-p)))return 0;
    if(*p=='|')++p;
    if(p<end && end[-1]=='|')--end;
    unsigned n=0;while(p<=end){const char *q=memchr(p,'|',(size_t)(end-p)),*l=p,*r=q?q:end;trim(&l,&r);
        if(divider){if(l<r && *l==':')++l;if(l<r && r[-1]==':')--r;if(r-l<3)return 0;while(l<r)if(*l++!='-')return 0;}
        if(a){if(n)append(a," \t ",3,0);inline_text(a,l,r,flags);}
        ++n;if(!q)break;p=q+1;
    }return n;
}
static const char *line_end(const char *p){return p+strcspn(p,"\r\n");}
static const char *next_line(const char *e){if(*e=='\r')++e;if(*e=='\n')++e;return e;}
void tb_markdown_read(const char *p,TbArticle *a)
{
    a->range_at=a->next_range=0;
    a->viewport_tail=a->viewport_surface=0;a->paint_grids=0;
    a->disclosures=0;
    a->disclosure_open=a->disclosure_changed=a->disclosure_touched=0;
    a->fragment_at=-1;
    memset(&a->long_table,0,sizeof(a->long_table));
    a->surfaces=a->margins=a->pad_paints=a->ref_used=a->pairs=a->columns=a->boxes=a->bands=a->colors=a->runs=a->run_pressure=a->rail_mark=a->count=a->len=a->table_rows=0;
    a->figures=a->multicol=a->table_vspans=0;
    a->band_overflow=a->truncated=a->passive=0;int fence=0;unsigned table=0,group=0;
    if(!strncmp(p,"\xef\xbb\xbf",3))p+=3;
    while(*p && !a->truncated){const char *e=line_end(p),*next=next_line(e);unsigned flags=0;
        if(e-p>=3 && !memcmp(p,"```",3)){table=0;fence=!fence;p=next;continue;}
        if(fence)append(a,p,(size_t)(e-p),TB_RUN_CODE);
        else{unsigned n=cells(NULL,p,e,0,0);int header=0;
            if(!table && n>=2 && n<=TB_TABLE_COLS && *next){const char *d=line_end(next);if(cells(NULL,next,d,1,0)==n){header=1;table=n;group=a->table_rows+1;next=next_line(d);}}
            if(table && n==table && a->table_rows<TB_TABLE_ROWS){TbTableRow *r=&a->table_row[a->table_rows++];
                *r=(TbTableRow){(unsigned short)a->len,0,(unsigned short)group,0,TB_READER_FONT_SIZE,(unsigned char)header,0,0,{0},0};
                cells(a,p,e,0,header?TB_RUN_BOLD:0);r->end=(unsigned short)a->len;}
            else{table=0;const char *k=p;while(k<e && *k=='#' && k-p<6)++k;
                if(k>p && k<e && *k==' '){p=k+1;flags=TB_RUN_BOLD;}
                inline_text(a,p,e,flags);}}
        if(*e)append(a,"\r\n",2,0);
        p=next;
    }a->text[a->len]=0;
    if(a->table_rows){
        a->band[0]=(TbBand){0,0,0,TB_READER_FONT_SIZE,0,0,0};
        a->bands=1;
    }
}
