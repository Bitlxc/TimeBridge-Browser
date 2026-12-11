#include "gif_image.h"
#include <string.h>

static unsigned le16(const unsigned char *p)
{ return (unsigned)p[0]|((unsigned)p[1]<<8); }

static uint32_t rgb(const unsigned char *p)
{ return 0xff000000u|((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2]; }

static int skip_blocks(const unsigned char **at,const unsigned char *end,int (*cancel)(void *),void *ctx)
{
    const unsigned char *p=*at;
    unsigned steps=0;
    while(p<end){
        unsigned n=*p++;
        if(!n){*at=p;return 1;}
        if(n>(size_t)(end-p) || ((++steps&63u)==0 && cancel && cancel(ctx)))return 0;
        p+=n;
    }
    return 0;
}

int tb_gif_open(TbGifWorkspace *work,TbGifFrame *f,const unsigned char *src,size_t len,
                uint32_t matte,int (*cancel)(void *),void *ctx)
{
    if(len<13 || len>TB_GIF_CAP || (memcmp(src,"GIF87a",6) && memcmp(src,"GIF89a",6)))return 0;
    const unsigned char *p=src+13,*end=src+len,*palette=p;
    unsigned w=le16(src+6),h=le16(src+8);
    if(!w || !h || w>TB_GIF_DIM || h>TB_GIF_DIM || w*h>TB_GIF_AREA)return 0;
    unsigned packed=src[10],global=packed&128u?2u<<(packed&7u):0,colors=global;
    if((size_t)(end-p)<3u*global)return 0;
    p+=3u*global;
    unsigned transparent=256u;
    unsigned extensions=0;
    while(p<end && *p==0x21u){
        ++p;
        if(p==end || ((++extensions&63u)==0 && cancel && cancel(ctx)))return 0;
        unsigned label=*p++;
        if(label==0xf9u){
            if((size_t)(end-p)<6 || p[0]!=4 || p[5])return 0;
            transparent=p[1]&1u?p[4]:256u;
            p+=6;
        }else{
            /* Plain Text is a rendering block, not metadata. Do not reassign
             * a Graphic Control Extension from it to a later image. */
            if(label==1u || !skip_blocks(&p,end,cancel,ctx))return 0;
        }
    }
    if((size_t)(end-p)<11 || *p++!=0x2cu)return 0;
    unsigned x=le16(p),y=le16(p+2),fw=le16(p+4),fh=le16(p+6);
    packed=p[8];p+=9;
    if(!fw || !fh || x>=w || fw>w-x || y>=h || fh>h-y ||
       ((packed&64u) && fw*fh>TB_GIF_INTERLACE))return 0;
    if(packed&128u){
        colors=2u<<(packed&7u);palette=p;
        if((size_t)(end-p)<3u*colors)return 0;
        p+=3u*colors;
    }
    if(!colors || (transparent!=256u && transparent>=colors) || p==end || *p<2 || *p>8)return 0;
    uint32_t bg=matte|0xff000000u;
    if(transparent==256u && src[11]<global)bg=rgb(src+13+3u*src[11]);
    for(unsigned i=0;i<colors;++i)
        work->palette[i]=i==transparent?(matte|0xff000000u):rgb(palette+3u*i);
    *f=(TbGifFrame){w,h,x,y,fw,fh,packed&64u,colors,bg,p+1,end,*p};
    return 1;
}

typedef struct {
    const unsigned char *p,*end;
    uint32_t bits;
    unsigned remain,width;
} Blocks;

static int code_read(Blocks *b,unsigned width,unsigned *code)
{
    while(b->width<width){
        if(!b->remain){
            if(b->p==b->end)return 0;
            b->remain=*b->p++;
            if(!b->remain || b->remain>(size_t)(b->end-b->p))return 0;
        }
        b->bits|=(uint32_t)*b->p++<<b->width;
        --b->remain;b->width+=8;
    }
    *code=b->bits&((1u<<width)-1u);
    b->bits>>=width;b->width-=width;
    return 1;
}

/* The decoder emits physical image rows in stream order. Only interlaced
 * images need an index buffer, never an RGBA canvas. */
typedef struct { unsigned x,y,pass,left; } Rows;
static void next_interlace(Rows *r,unsigned height)
{
    static const unsigned start[]={0,4,2,1},step[]={8,8,4,2};
    r->y+=step[r->pass];
    while(r->y>=height && r->pass<3)r->y=start[++r->pass];
}

int tb_gif_rows(TbGifWorkspace *work,const TbGifFrame *f,
                void (*row)(void *,const unsigned char *),void *row_ctx,
                int (*cancel)(void *),void *ctx)
{
    unsigned clear=1u<<f->minimum,end_code=clear+1u,first=end_code+1u;
    unsigned width=f->minimum+1u,next=first,last=end_code,head=0,code,steps=0;
    Blocks b={f->data,f->end,0,0,0};
    Rows r={0,0,0,f->fw*f->fh};
    unsigned char *dst=f->interlaced?work->interlace:work->line;
    if(!f->interlaced)for(unsigned i=0;i<f->y;++i){
        if(cancel && cancel(ctx))return 0;
        row(row_ctx,NULL);
    }
    while(code_read(&b,width,&code)){
        if((++steps&255u)==0 && cancel && cancel(ctx))return 0;
        if(code==end_code){
            if(r.left)return 0;
            /* Skip byte padding to the sub-block terminator, but not a
             * truncated stream or an illegal top-level block introducer. */
            b.p+=b.remain;
            if(b.p==b.end || *b.p++ || b.p==b.end ||
               (*b.p!=0x3bu && *b.p!=0x21u && *b.p!=0x2cu))return 0;
            if(f->interlaced){
                for(unsigned y=0;y<f->y+f->fh;++y){
                    if(cancel && cancel(ctx))return 0;
                    row(row_ctx,y<f->y?NULL:work->interlace+(y-f->y)*f->fw);
                }
            }
            for(unsigned y=f->y+f->fh;y<f->h;++y){
                if(cancel && cancel(ctx))return 0;
                row(row_ctx,NULL);
            }
            return !(cancel && cancel(ctx));
        }
        if(code==clear){width=f->minimum+1u;next=first;last=end_code;continue;}
        unsigned base=code,n=0;
        if(base==next && last!=end_code && next<TB_GIF_CODES){work->reverse[n++]=(unsigned char)head;base=last;}
        else if(base>=next)return 0;
        while(base>=first){
            if(n==TB_GIF_CODES-1u)return 0;
            work->reverse[n++]=work->suffix[base];base=work->prefix[base];
        }
        if(base>=clear || base>=f->colors || n>=r.left)return 0;
        head=base;work->reverse[n++]=(unsigned char)base;
        if(last!=end_code && next<TB_GIF_CODES){
            work->prefix[next]=(uint16_t)last;work->suffix[next]=(unsigned char)head;
            ++next;
            if(next==(1u<<width) && width<12u)++width;
        }
        last=code;r.left-=n;
        while(n){
            unsigned room=f->fw-r.x,take=n<room?n:room;
            unsigned char *p=dst+r.x;
            for(unsigned i=0;i<take;++i)*p++=work->reverse[--n];
            r.x+=take;
            if(r.x==f->fw){
                r.x=0;
                if(cancel && cancel(ctx))return 0;
                if(f->interlaced){
                    if(r.left || n){next_interlace(&r,f->fh);dst=work->interlace+r.y*f->fw;}
                }else row(row_ctx,work->line);
            }
        }
    }
    return 0;
}
