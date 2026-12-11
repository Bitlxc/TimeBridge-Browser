#include "svg_image.h"
#include "gif_image.h"
#include <setjmp.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
#include "../third_party/ijg/jpeglib.h"
#include "../third_party/ijg/tbcoef.h"
#define SPNG_STATIC
#include "../third_party/spng/spng.h"

#define DIM 8192u
#define AREA (16u*1024u*1024u)
#define RB 0x00ff00ffu
#define ROUND 0x00020002u
static uint32_t half(uint32_t a,uint32_t b,uint32_t c,uint32_t d)
{
    uint32_t rb=(a&RB)+(b&RB)+(c&RB)+(d&RB)+ROUND;
    uint32_t ga=((a>>8)&RB)+((b>>8)&RB)+((c>>8)&RB)+((d>>8)&RB)+ROUND;
    return ((rb>>2)&RB)|(((ga>>2)&RB)<<8);
}
void tb_image_half_row(const uint32_t *a,const uint32_t *b,unsigned w,uint32_t *dst)
{
    while (w>=2) { *dst++=half(a[0],a[1],b[0],b[1]); a+=2; b+=2; w-=2; }
    if (w) *dst=half(*a,*a,*b,*b);
}

typedef struct { uint32_t r,g,b; } Sum;
typedef struct {
    Sum horiz[TB_THUMB_W],vert[TB_THUMB_W];
    unsigned sw,sh,y,dy,left;
} Resample;
/* The serial worker reuses raster storage for other formats; no extra surface. */
typedef struct { unsigned char raw[DIM*4]; uint32_t row[2][DIM]; Resample filter; } BitmapScratch;
typedef struct { TbGifWorkspace gif; Resample filter; } GifScratch;
typedef char TbSvgMustFitInImageScratch[(sizeof(TbSvgWorkspace)<=sizeof(BitmapScratch))?1:-1];
typedef char TbGifMustFitInImageScratch[(sizeof(GifScratch)<=sizeof(BitmapScratch))?1:-1];
static union {BitmapScratch bitmap;TbSvgWorkspace svg;GifScratch gif;} image_work;
#define bitmap (image_work.bitmap)
int tb_image_fit(TbThumb *t,unsigned w,unsigned h,TbImageFit *fit)
{
    if (!w || !h || w>DIM || h>DIM || w*h>AREA) return 0;
    /* Select scale-down against the natural dimensions before a codec
     * chooses a smaller decoding scale. */
    if(fit->mode==TB_IMAGE_FIT_SCALE_DOWN)
        fit->mode=w<=fit->width && h<=fit->height?TB_IMAGE_FIT_NONE:TB_IMAGE_FIT_CONTAIN;
    TbImageFit size=*fit;
    unsigned max_width=size.limit,max_height=TB_THUMB_H;
    if(size.mode==TB_IMAGE_FIT_CONTAIN){
        max_width=size.width;
        max_height=size.height;
    }else if(size.width && size.height){
        w=size.width;
        h=size.height;
    }else if(size.width && size.width<max_width)max_width=size.width;
    else if(size.height && size.height<max_height)max_height=size.height;
    if(size.mode!=TB_IMAGE_FIT_CONTAIN && (!!size.width==!!size.height)){
        if (w<=max_width && h<=max_height) {
            t->w=w;
            t->h=h;
            return 1;
        }
    }
    /* Single-axis requests fit against the original ratio. Using the original
     * dimensions avoids rounding an intermediate size before the second cap. */
    if(w*max_height>=h*max_width){
        t->w=max_width;
        t->h=(h*max_width+w/2)/w;
    }else{
        t->h=max_height;
        t->w=(w*max_height+h/2)/h;
    }
    if (!t->w) t->w=1;
    if (!t->h) t->h=1;
    return 1;
}
static void begin_filter(Resample *f,unsigned sw,unsigned sh)
{
    f->sw=sw; f->sh=sh; f->y=f->dy=0; f->left=sh;
    memset(f->vert,0,sizeof(f->vert));
}
typedef struct {unsigned x,y,w,h;} Crop;
#define POSITION_CLIP_AXIS (TB_IMAGE_POSITION_LENGTH|TB_IMAGE_POSITION_EXTENDED)
#define POSITION_CLIP_MASK (POSITION_CLIP_AXIS|(POSITION_CLIP_AXIS<<16))
static unsigned aligned_offset(unsigned slack,unsigned axis)
{
    if(!axis || axis>TB_IMAGE_POSITION_SCALE+1 || axis==TB_IMAGE_POSITION_SCALE/2+1)return slack/2;
    return slack*(axis-1)/TB_IMAGE_POSITION_SCALE;
}
static int positioned_start(int slack,unsigned axis,unsigned subpixel)
{
    if(axis&TB_IMAGE_POSITION_LENGTH){
        int offset=(int)(axis&TB_IMAGE_POSITION_VALUE)-(int)TB_IMAGE_POSITION_BIAS;
        return axis&TB_IMAGE_POSITION_END?slack-offset:offset;
    }
    int extended=(axis&TB_IMAGE_POSITION_EXTENDED)!=0;
    if(!extended && (!axis || axis>TB_IMAGE_POSITION_SCALE+1 || axis==TB_IMAGE_POSITION_SCALE/2+1))return slack/2;
    int fraction=extended?(int)(axis&TB_IMAGE_POSITION_VALUE)-(int)TB_IMAGE_POSITION_BIAS:(int)axis-1;
    if(subpixel){
        /* Split at 1000 before multiplying. Even an extreme cover aspect
         * ratio fits the signed 32-bit quotient and remainder products. */
        int scale=(int)TB_IMAGE_POSITION_SCALE;
        int units=(int)TB_IMAGE_POSITION_SUBPIXEL;
        int pixels=subpixel<32768u?(int)subpixel:(int)subpixel-65536;
        int whole=slack/scale*fraction;
        int remainder=slack%scale*fraction*units+pixels*scale+scale*units/2;
        if(remainder<0)remainder-=scale*units-1;
        return whole+remainder/(scale*units);
    }
    unsigned magnitude=(unsigned)(slack<0?-slack:slack);
    unsigned percent=(unsigned)(fraction<0?-fraction:fraction);
    /* Split the multiply to fit 32 bits even on the long axis of cover.
     * Snap extended positions to the nearest pixel before clipping. */
    unsigned rounding=extended?TB_IMAGE_POSITION_SCALE/2:0;
    int offset=(int)(magnitude/TB_IMAGE_POSITION_SCALE*percent+
                   ((magnitude%TB_IMAGE_POSITION_SCALE)*percent+rounding)/TB_IMAGE_POSITION_SCALE);
    return (slack<0)!=(fraction<0)?-offset:offset;
}

uint32_t tb_image_fill_position(uint32_t position,uint32_t offset)
{
    if(!(position&POSITION_CLIP_MASK))return 0;
    int x=positioned_start(0,position&0xffffu,offset&0xffffu);
    int y=positioned_start(0,position>>16,offset>>16);
    uint32_t a=x?TB_IMAGE_POSITION_LENGTH|(uint32_t)(x+(int)TB_IMAGE_POSITION_BIAS):0;
    uint32_t b=y?TB_IMAGE_POSITION_LENGTH|(uint32_t)(y+(int)TB_IMAGE_POSITION_BIAS):0;
    return a|(b<<16);
}

static TbImageClip clip_image_axis(unsigned box,unsigned object,int origin)
{
    int first=origin>0?origin:0;
    int end=origin+(int)object;
    if(end>(int)box)end=(int)box;
    if(end<=first)return (TbImageClip){0,0,0};
    return (TbImageClip){(unsigned)first,(unsigned)(first-origin),(unsigned)(end-first)};
}

static void cover_source_axis(TbImageClip clip,unsigned source,unsigned scale_num,unsigned scale_den,
                              unsigned *start,unsigned *count)
{
    unsigned first=(clip.skip*scale_den+scale_num/2)/scale_num;
    unsigned end=((clip.skip+clip.count)*scale_den+scale_num/2)/scale_num;
    if(first>=source)first=source-1;
    if(end>source)end=source;
    *start=first;
    *count=end>first?end-first:1;
}

TbImageObject tb_image_object(unsigned w,unsigned h,unsigned width,unsigned height,TbImageFit size)
{
    unsigned num=1,den=1,object_w=w,object_h=h;
    if(size.mode==TB_IMAGE_FIT_FILL){
        object_w=width;object_h=height;
    }else if(size.mode==TB_IMAGE_FIT_COVER){
        num=height;den=h;
        if(w*height<h*width){num=width;den=w;}
        object_w=(w*num+den/2)/den;object_h=(h*num+den/2)/den;
    }
    int x_start=positioned_start((int)width-(int)object_w,size.position&0xffffu,size.position_offset&0xffffu);
    int y_start=positioned_start((int)height-(int)object_h,size.position>>16,size.position_offset>>16);
    TbImageClip x=clip_image_axis(width,object_w,x_start);
    TbImageClip y=clip_image_axis(height,object_h,y_start);
    return (TbImageObject){x,y,object_w,object_h,num,den};
}

static Crop positioned_image(unsigned w,unsigned h,unsigned width,unsigned height,TbImageFit size,
                             TbThumb *t,TbImagePlacement *place)
{
    /* Round source coordinates to the nearest sample boundary, as in
     * centered raster cover. SVG consumes the same target-space geometry. */
    TbImageObject object=tb_image_object(w,h,width,height,size);
    TbImageClip x=object.x,y=object.y;
    *place=(TbImagePlacement){width,height,x.start,y.start,!x.count || !y.count};
    if(place->empty){
        /* Still run the codec to validate the original response. */
        t->w=t->h=1;
        return (Crop){0,0,1,1};
    }
    t->w=x.count;t->h=y.count;
    if(size.mode==TB_IMAGE_FIT_NONE)return (Crop){x.skip,y.skip,x.count,y.count};
    Crop c;
    cover_source_axis(x,w,object.num,object.den,&c.x,&c.w);
    cover_source_axis(y,h,object.num,object.den,&c.y,&c.h);
    return c;
}

static Crop image_crop(unsigned w,unsigned h,TbThumb *t,TbImageFit size,TbImagePlacement *place)
{
    Crop c={0,0,w,h};
    if(size.mode==TB_IMAGE_FIT_NONE || (size.mode==TB_IMAGE_FIT_COVER && (size.position&POSITION_CLIP_MASK)))
        return positioned_image(w,h,t->w,t->h,size,t,place);
    if(size.mode==TB_IMAGE_FIT_COVER){
        unsigned src=w*t->h,dst=h*t->w;
        if(src>dst){
            unsigned width=(dst+t->h/2)/t->h;
            c.w=width?width:1;
            c.x=aligned_offset(w-c.w,size.position&0xffffu);
        }else if(src<dst){
            unsigned height=(src+t->w/2)/t->w;
            c.h=height?height:1;
            c.y=aligned_offset(h-c.h,size.position>>16);
        }
    }
    return c;
}

/* Exact source/destination overlap. 255*AREA plus its rounding offset still fits. */
static void area_vertical(Resample *f,TbThumb *t)
{
    unsigned v=t->h,den=f->sw*f->sh;
    while (v) {
        unsigned n=v<f->left?v:f->left; v-=n; f->left-=n;
        for (unsigned i=0;i<t->w;++i) {
            Sum *p=f->vert+i; p->r+=f->horiz[i].r*n; p->g+=f->horiz[i].g*n; p->b+=f->horiz[i].b*n;
            if (!f->left) {
                t->pixels[f->dy*t->w+i]=0xff000000u|(((p->r+den/2)/den)<<16)|(((p->g+den/2)/den)<<8)|((p->b+den/2)/den);
                p->r=p->g=p->b=0;
            }
        }
        if (!f->left) { f->left=f->sh; ++f->dy; }
    }
}
static inline void accumulate(Sum *s,uint32_t p,unsigned n)
{ s->r+=((p>>16)&255u)*n; s->g+=((p>>8)&255u)*n; s->b+=(p&255u)*n; }
static void area_row(Resample *f,TbThumb *t,const uint32_t *row)
{
    unsigned x=0,remain=t->w;
    for (unsigned i=0;i<t->w;++i) {
        unsigned left=f->sw; Sum sum={0,0,0};
        while (left) {
            unsigned n=left<remain?left:remain;
            accumulate(&sum,row[x],n);
            left-=n; remain-=n;
            if (!remain) { ++x; remain=t->w; }
        }
        f->horiz[i]=sum;
    }
    area_vertical(f,t);
}
static void row_ready(TbThumb *t,const unsigned char *q,unsigned channels,uint32_t bg)
{
    Resample *f=&bitmap.filter;
    uint32_t *row=bitmap.row[f->y&1];
    for (unsigned x=0;x<f->sw;++x,q+=channels) {
        unsigned r=q[0],g=q[1],b=q[2];
        if (channels==4 && q[3]!=255) { /* Composite against the actual theme BEFORE filtering. */
            unsigned a=q[3],k=255-a;
            r=(r*a+((bg>>16)&255)*k+127)/255; g=(g*a+((bg>>8)&255)*k+127)/255; b=(b*a+(bg&255)*k+127)/255;
        }
        row[x]=0xff000000u|(r<<16)|(g<<8)|b;
    }
    if (f->sw==t->w && f->sh==t->h) memcpy(t->pixels+t->w*f->dy++,row,t->w*sizeof(*row));
    else if ((f->sw+1)/2==t->w && (f->sh+1)/2==t->h) {
        if ((f->y&1) || f->y+1==f->sh) tb_image_half_row(bitmap.row[0],row,f->sw,t->pixels+t->w*f->dy++);
    } else area_row(f,t,row);
    ++f->y;
}
/* Adam7 revisits rows. Stage RGBA in the unpublished thumbnail, not a
 * second full surface. For equal/shrinking pixel counts, the area filter
 * emits at most floor((source_y+1)*dh/sh)*dw pixels after a source row;
 * this never passes the consumed prefix. The half and identity paths
 * obey the same prefix bound. Convert a complete source row into the existing ARGB row before writing.
 * For expansion, require disjoint source/output ranges in the same slot. */
static int png_interlaced(spng_ctx *p,const struct spng_ihdr *h,uint32_t bg,TbThumb *t,Crop c,
                          int (*cancel)(void *),void *ctx)
{
    unsigned capacity=TB_THUMB_W*TB_THUMB_H,source=c.w*c.h,dest=t->w*t->h;
    if(h->width*h->height>capacity || dest>capacity || (dest>source && source>capacity-dest))return 0;
    int crop=c.w!=h->width || c.h!=h->height;
    uint32_t *stage=t->pixels+(!crop && dest>source?capacity-source:0);
    unsigned row_bytes=h->width*4;
    if(spng_decode_image(p,NULL,0,SPNG_FMT_RGBA8,SPNG_DECODE_TRNS|SPNG_DECODE_PROGRESSIVE))return 0;
    for(;;){
        struct spng_row_info info;
        int rc=spng_get_row_info(p,&info);
        if(rc==SPNG_EOI)break;
        if(rc || info.row_num>=h->height || (cancel && cancel(ctx)))return 0;
        rc=spng_decode_row(p,stage+info.row_num*h->width,row_bytes);
        if(rc==SPNG_EOI)break;
        if(rc)return 0;
    }
    if(spng_decode_chunks(p))return 0;
    /* Compact the crop before publishing an overlapping downsample. Both
     * row offsets move forward; a write can only cover consumed input. */
    if(crop){
        for(unsigned y=0;y<c.h;++y){
            if(cancel && cancel(ctx))return 0;
            memmove(stage+y*c.w,stage+(c.y+y)*h->width+c.x,c.w*sizeof(*stage));
        }
    }
    if(crop && dest>source){
        stage+=capacity-source;
        memmove(stage,t->pixels,source*sizeof(*stage));
    }
    begin_filter(&bitmap.filter,c.w,c.h);
    for(unsigned y=0;y<c.h;++y){
        if(cancel && cancel(ctx))return 0;
        row_ready(t,(const unsigned char *)(stage+y*c.w),4,bg);
    }
    return bitmap.filter.dy==t->h;
}
static int png_decode(const unsigned char *data,size_t len,uint32_t bg,TbThumb *t,TbImageFit size,
                      TbImagePlacement *place,int (*cancel)(void *),void *ctx)
{
    struct spng_ihdr h; spng_ctx *p=spng_ctx_new(0); int ok=0;
    if (!p) return 0;
    if (spng_set_image_limits(p,DIM,DIM) || spng_set_chunk_limits(p,TB_IMAGE_CAP,TB_IMAGE_CAP) ||
        spng_set_png_buffer(p,data,len) || spng_get_ihdr(p,&h) || !tb_image_fit(t,h.width,h.height,&size)) goto done;
    Crop c=image_crop(h.width,h.height,t,size,place);
    if(h.interlace_method){ok=png_interlaced(p,&h,bg,t,c,cancel,ctx);goto done;}
    if(spng_decode_image(p,NULL,0,SPNG_FMT_RGBA8,SPNG_DECODE_TRNS|SPNG_DECODE_PROGRESSIVE))goto done;
    begin_filter(&bitmap.filter,c.w,c.h);
    for (unsigned y=0;y<h.height;++y) {
        if (cancel && cancel(ctx)) goto done;
        if (spng_decode_row(p,bitmap.raw,h.width*4)!=(y+1==h.height?SPNG_EOI:0)) goto done;
        if(y-c.y<c.h)row_ready(t,bitmap.raw+c.x*4,4,bg);
    }
    ok=bitmap.filter.dy==t->h && !spng_decode_chunks(p);
done: spng_ctx_free(p); return ok;
}
/* Single worker storage also keeps libjpeg objects well-defined after longjmp. */
static struct jpeg_decompress_struct jd;
static jmp_buf trap;
static void jpeg_error(j_common_ptr c) { (void)c; longjmp(trap,1); }
static void jpeg_note(j_common_ptr c,int level) { if (level<0) jpeg_error(c); }
/* IJG needs a full coefficient store for multiple scans, even with
 * scaled IDCT. Bound exactly the padded arrays allocated by jdcoefct.c,
 * before jpeg_start_decompress can allocate them. Single-scan JPEGs
 * retain their original streaming path and large-image limits. */
#define JPEG_COEF_BYTES (512u*1024u)
#define JPEG_SCAN_LIMIT 24
#ifdef _WIN32
#define JPEG_STORE_BYTES (1024u*1024u)
#define JPEG_TRANSFER_BYTES (24u*1024u*1024u)
#define JPEG_STORE_MILLIS 2500u
/* Only this handle (not the per-decode accounting) is needed after longjmp. */
static HANDLE jpeg_spill_file=INVALID_HANDLE_VALUE;
#else
#define JPEG_STORE_BYTES JPEG_COEF_BYTES
#endif
static unsigned jpeg_progressive_bytes(const struct jpeg_decompress_struct *c)
{
    unsigned remaining=JPEG_STORE_BYTES/sizeof(JBLOCK);
    for(int i=0;i<c->num_components;++i){
        const jpeg_component_info *p=c->comp_info+i;
        unsigned hs=p->h_samp_factor,vs=p->v_samp_factor;
        unsigned w=p->width_in_blocks,h=p->height_in_blocks;
        w=((w+hs-1)/hs)*hs;
        h=((h+vs-1)/vs)*vs;
        if(!w || !h || w>remaining/h)return 0;
        remaining-=w*h;
    }
    return JPEG_STORE_BYTES-remaining*sizeof(JBLOCK);
}
typedef struct {
    struct jpeg_progress_mgr manager;
    int (*cancel)(void *);
    void *ctx;
#ifdef _WIN32
    TbJpegBacking backing;
    DWORD spill_start, transferred;
#endif
} JpegProgress;
#ifdef _WIN32
static HANDLE jpeg_open_scratch(void)
{
    char dir[MAX_PATH],path[MAX_PATH],root[]="C:\\";
    DWORD n=GetTempPathA(sizeof(dir),dir);
    if(n<3 || n>MAX_PATH-14 || dir[1]!=':' || dir[2]!='\\')return INVALID_HANDLE_VALUE;
    root[0]=dir[0];
    if(GetDriveTypeA(root)!=DRIVE_FIXED)return INVALID_HANDLE_VALUE;
    unsigned seed=(GetCurrentProcessId()^GetTickCount())&0xffffu;
    for(unsigned i=0;i<8;++i){
        /* A nonzero unique value only builds the name. CREATE_NEW is atomic;
         * no other process's file may be opened, truncated, or deleted. */
        UINT id=(seed+i)&0xffffu;
        if(!GetTempFileNameA(dir,"tbj",id?id:0xffffu,path))break;
        HANDLE h=CreateFileA(path,GENERIC_READ|GENERIC_WRITE,0,NULL,CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL|FILE_FLAG_DELETE_ON_CLOSE,NULL);
        if(h!=INVALID_HANDLE_VALUE)return h;
        DWORD err=GetLastError();
        if(err!=ERROR_FILE_EXISTS && err!=ERROR_ALREADY_EXISTS)break;
    }
    return INVALID_HANDLE_VALUE;
}
static int jpeg_spill_expired(const JpegProgress *p)
{
    return p->backing.transfer && GetTickCount()-p->spill_start>=JPEG_STORE_MILLIS;
}
static int jpeg_spill_transfer(void *ctx,int writing,long offset,void *data,long bytes)
{
    JpegProgress *p=ctx;
    DWORD moved=0,want=(DWORD)bytes;
    if(want>JPEG_TRANSFER_BYTES-p->transferred || jpeg_spill_expired(p) ||
       (p->cancel && p->cancel(p->ctx)))return 0;
    if(jpeg_spill_file==INVALID_HANDLE_VALUE)jpeg_spill_file=jpeg_open_scratch();
    if(jpeg_spill_file==INVALID_HANDLE_VALUE ||
       SetFilePointer(jpeg_spill_file,offset,NULL,FILE_BEGIN)!=(DWORD)offset)return 0;
    p->transferred+=want;
    if(!(writing?WriteFile(jpeg_spill_file,data,want,&moved,NULL):
                 ReadFile(jpeg_spill_file,data,want,&moved,NULL)) || moved!=want)return 0;
    return !jpeg_spill_expired(p);
}
#endif
static int jpeg_done(int ok)
{
    jpeg_destroy_decompress(&jd);
#ifdef _WIN32
    if(jpeg_spill_file!=INVALID_HANDLE_VALUE){
        CloseHandle(jpeg_spill_file);
        jpeg_spill_file=INVALID_HANDLE_VALUE;
    }
#endif
    return ok;
}
/* IJG calls the hook before each preload input step (an iMCU row or
 * scan boundary), not just while finally emitting RGB rows. */
static void jpeg_preload_progress(j_common_ptr c)
{
    const struct jpeg_decompress_struct *d=(j_decompress_ptr)c;
    const JpegProgress *p=c->client_data;
    if(d->input_scan_number>JPEG_SCAN_LIMIT || (p->cancel && p->cancel(p->ctx)))jpeg_error(c);
#ifdef _WIN32
    if(jpeg_spill_expired(p))jpeg_error(c);
#endif
}
static int jpeg_decode(const unsigned char *data,size_t len,TbThumb *t,TbImageFit size,
                       TbImagePlacement *place,int (*cancel)(void *),void *ctx)
{
    struct jpeg_error_mgr err; JpegProgress progress;
    memset(&jd,0,sizeof(jd)); jd.err=jpeg_std_error(&err); err.error_exit=jpeg_error; err.emit_message=jpeg_note;
    if (setjmp(trap)) return jpeg_done(0);
    jpeg_create_decompress(&jd); jpeg_mem_src(&jd,data,len);
    if (jpeg_read_header(&jd,TRUE)!=JPEG_HEADER_OK || !tb_image_fit(t,jd.image_width,jd.image_height,&size) ||
        jd.num_components>3) goto fail;
    if(jpeg_has_multiple_scans(&jd)){
        if(!jd.progressive_mode || jd.arith_code || jd.data_precision!=8)goto fail;
        unsigned bytes=jpeg_progressive_bytes(&jd);
        if(!bytes)goto fail;
        memset(&progress,0,sizeof(progress));
#ifdef _WIN32
        if(bytes>JPEG_COEF_BYTES){
            progress.backing.transfer=jpeg_spill_transfer;
            progress.backing.ctx=&progress;
            progress.backing.limit=bytes;
            progress.spill_start=GetTickCount();
            jd.mem->max_memory_to_use=JPEG_COEF_BYTES;
            tb_jpeg_set_backing((j_common_ptr)&jd,&progress.backing);
        }
#endif
        progress.manager.progress_monitor=jpeg_preload_progress;
        progress.cancel=cancel;progress.ctx=ctx;
        jd.client_data=&progress;jd.progress=&progress.manager;
    }
    jd.dct_method=JDCT_ISLOW; jd.out_color_space=JCS_RGB; jd.scale_num=1;
    Crop c;
    unsigned width=t->w,height=t->h;
    /* Natural-size crops address individual source pixels. Reduced IDCT
     * still applies to contain and to scale-down when it selected contain. */
    for (jd.scale_denom=size.mode==TB_IMAGE_FIT_NONE?1:8;;jd.scale_denom/=2) {
        jpeg_calc_output_dimensions(&jd);
        t->w=width;t->h=height;
        c=image_crop(jd.output_width,jd.output_height,t,size,place);
        if (jd.scale_denom==1 || (c.w>=t->w && c.h>=t->h)) break;
    }
    if (!jpeg_start_decompress(&jd) || jd.output_width>DIM || jd.output_components!=3) goto fail;
    jd.progress=NULL; /* The row loop already checks cancellation. */
    begin_filter(&bitmap.filter,c.w,c.h);
    while (jd.output_scanline<jd.output_height) {
        unsigned y=jd.output_scanline;
        JSAMPROW row=bitmap.raw;
        if ((cancel && cancel(ctx)) || jpeg_read_scanlines(&jd,&row,1)!=1) goto fail;
        if(y-c.y<c.h)row_ready(t,bitmap.raw+c.x*3,3,0);
    }
    if (!jpeg_finish_decompress(&jd) || bitmap.filter.dy!=t->h) goto fail;
#ifdef _WIN32
    if(jpeg_spill_file!=INVALID_HANDLE_VALUE && jpeg_spill_expired(&progress))goto fail;
#endif
    return jpeg_done(1);
fail: return jpeg_done(0);
}
typedef struct { TbThumb *out; const TbGifFrame *frame; unsigned x,skip; } GifDraw;
static inline uint32_t gif_pixel(const TbGifFrame *g,const unsigned char *line,unsigned x)
{ return line && x-g->x<g->fw?image_work.gif.gif.palette[line[x-g->x]]:g->backdrop; }

static void gif_row(void *arg,const unsigned char *line)
{
    GifDraw *draw=(GifDraw *)arg;
    TbThumb *t=draw->out;
    const TbGifFrame *g=draw->frame;
    Resample *f=&image_work.gif.filter;
    if(draw->skip){--draw->skip;return;}
    if(f->y>=f->sh)return;
    unsigned start=draw->x;
    if (f->sw==t->w && f->sh==t->h) {
        uint32_t *p=t->pixels+t->w*f->dy++;
        if(line && g->fw==g->w)for(unsigned i=0;i<t->w;++i)p[i]=image_work.gif.gif.palette[line[start+i]];
        else for(unsigned i=0;i<t->w;++i)p[i]=gif_pixel(g,line,start+i);
    }else if ((f->sw+1)/2==t->w && (f->sh+1)/2==t->h) {
        /* Horizontally pre-sum packed lanes; only keep one half-width row.
         * Match the odd-edge repetition and rounding of tb_image_half_row. */
        unsigned emit=(f->y&1u) || f->y+1==f->sh;
        uint32_t *p=t->pixels+t->w*f->dy;
        for(unsigned i=0;i<t->w;++i){
            unsigned j=2u*i;
            uint32_t a=gif_pixel(g,line,start+j),b=j+1<f->sw?gif_pixel(g,line,start+j+1):a;
            uint32_t rb=(a&RB)+(b&RB),ag=((a>>8)&RB)+((b>>8)&RB);
            Sum *prev=f->horiz+i;
            if(emit){
                rb+=((f->y&1u)?prev->r:rb)+ROUND;
                ag+=((f->y&1u)?prev->g:ag)+ROUND;
                p[i]=((rb>>2)&RB)|(((ag>>2)&RB)<<8);
            }else {prev->r=rb;prev->g=ag;}
        }
        f->dy+=emit;
    }else{
        unsigned x=start,remain=t->w;
        for(unsigned i=0;i<t->w;++i){
            unsigned left=f->sw; Sum sum={0,0,0};
            while(left){
                unsigned n=left<remain?left:remain;
                accumulate(&sum,gif_pixel(g,line,x),n);
                left-=n;remain-=n;
                if(!remain){++x;remain=t->w;}
            }
            f->horiz[i]=sum;
        }
        area_vertical(f,t);
    }
    ++f->y;
}

static int gif_decode(const unsigned char *data,size_t len,uint32_t bg,TbThumb *t,TbImageFit size,
                      TbImagePlacement *place,int (*cancel)(void *),void *ctx)
{
    TbGifFrame frame;
    if(!tb_gif_open(&image_work.gif.gif,&frame,data,len,bg,cancel,ctx) ||
       !tb_image_fit(t,frame.w,frame.h,&size))return 0;
    Crop c=image_crop(frame.w,frame.h,t,size,place);
    begin_filter(&image_work.gif.filter,c.w,c.h);
    GifDraw draw={t,&frame,c.x,c.y};
    return tb_gif_rows(&image_work.gif.gif,&frame,gif_row,&draw,cancel,ctx) && image_work.gif.filter.dy==t->h;
}

/* Expand the packed decode into its final box in the same thumbnail. Each
 * destination row starts at or above its source address in memory, so walking
 * backwards keeps unread pixels intact. Fill only the surrounding margins. */
static void place_image(TbThumb *out,unsigned width,unsigned height,unsigned left,unsigned top,uint32_t bg)
{
    bg|=0xff000000u;
    for(unsigned row=height;row>0;){
        --row;
        uint32_t *dst=out->pixels+row*width;
        if(row-top<out->h){
            const uint32_t *src=out->pixels+(row-top)*out->w;
            if(dst+left!=src)memmove(dst+left,src,out->w*sizeof(*dst));
            for(unsigned x=0;x<left;++x)dst[x]=bg;
            for(unsigned x=left+out->w;x<width;++x)dst[x]=bg;
        }else{
            for(unsigned x=0;x<width;++x)dst[x]=bg;
        }
    }
    out->w=width;
    out->h=height;
}

/* Move each visible row once, with equal source and destination strides.
 * Positive vertical offsets require bottom-to-top copying; horizontal
 * overlap is handled by memmove. The scaler's sampling grid stays intact. */
static void place_filled_image(TbThumb *out,TbImageFit size,uint32_t bg)
{
    unsigned width=out->w,height=out->h;
    TbImageObject object=tb_image_object(width,height,width,height,size);
    TbImageClip x=object.x,y=object.y;
    if(!x.count)y.count=0;
    bg|=0xff000000u;
    int backwards=y.start>y.skip;
    for(unsigned i=0;i<height;++i){
        unsigned row=backwards?height-1-i:i;
        uint32_t *dst=out->pixels+row*width;
        unsigned start=0,end=0;
        if(row-y.start<y.count){
            const uint32_t *src=out->pixels+(row-y.start+y.skip)*width;
            memmove(dst+x.start,src+x.skip,x.count*sizeof(*dst));
            start=x.start;end=x.start+x.count;
        }
        for(unsigned col=0;col<start;++col)dst[col]=bg;
        for(unsigned col=end;col<width;++col)dst[col]=bg;
    }
}

static void place_contained_image(TbThumb *out,TbImageFit size,uint32_t bg)
{
    unsigned width=size.width,height=size.height;
    unsigned x_axis=size.position&0xffffu,y_axis=size.position>>16;
    if(!(size.position&POSITION_CLIP_MASK)){
        if(out->w!=width || out->h!=height)
            place_image(out,width,height,aligned_offset(width-out->w,x_axis),aligned_offset(height-out->h,y_axis),bg);
        return;
    }
    int x_start=positioned_start((int)(width-out->w),x_axis,size.position_offset&0xffffu);
    int y_start=positioned_start((int)(height-out->h),y_axis,size.position_offset>>16);
    TbImageClip x=clip_image_axis(width,out->w,x_start);
    TbImageClip y=clip_image_axis(height,out->h,y_start);
    if(x.count && y.count && (x.skip || y.skip || x.count!=out->w)){
        /* Compact toward the start before expanding backward into the box. */
        for(unsigned row=0;row<y.count;++row){
            const uint32_t *src=out->pixels+(row+y.skip)*out->w+x.skip;
            memmove(out->pixels+row*x.count,src,x.count*sizeof(*src));
        }
    }
    out->w=x.count;out->h=x.count?y.count:0;
    place_image(out,width,height,x.start,y.start,bg);
}

int tb_image_decode_fit(int kind,const unsigned char *src,size_t len,uint32_t bg,TbThumb *out,
                        TbImageFit size,int (*cancel)(void *),void *ctx)
{
    int ok=0;
    TbImagePlacement place={0};
    if (!out) return 0;
    if (!size.limit || size.limit>TB_THUMB_W) size.limit=TB_THUMB_W;
    if((!size.width || !size.height) && size.mode!=TB_IMAGE_FIT_FILL){
        size.mode=TB_IMAGE_FIT_FILL;
        size.position=size.position_offset=0;
    }
    if(size.mode==TB_IMAGE_FIT_FILL && size.position){
        size.position=tb_image_fill_position(size.position,size.position_offset);
        size.position_offset=0;
    }
    if (src && len && len<=TB_IMAGE_CAP && size.width<=DIM && size.height<=DIM && !(cancel && cancel(ctx))) {
        if(size.mode>=TB_IMAGE_FIT_CONTAIN && (size.width>size.limit || size.height>TB_THUMB_H)){
            TbImageFit box=size;
            box.mode=TB_IMAGE_FIT_FILL;
            tb_image_fit(out,1,1,&box);
            size.width=out->w;
            size.height=out->h;
        }
        if (kind==TB_IMG_JPEG) ok=jpeg_decode(src,len,out,size,&place,cancel,ctx);
        if (kind==TB_IMG_PNG) ok=png_decode(src,len,bg,out,size,&place,cancel,ctx);
        if (kind==TB_IMG_SVG) ok=tb_svg_image(&image_work.svg,src,len,bg,out,size,&place,cancel,ctx);
        if (kind==TB_IMG_GIF) ok=gif_decode(src,len,bg,out,size,&place,cancel,ctx);
    }
    if(!ok)out->w=out->h=0;
    else if(place.width){
        if(place.empty)out->w=out->h=0;
        if(out->w!=place.width || out->h!=place.height)
            place_image(out,place.width,place.height,place.left,place.top,bg);
    }else if(size.mode>=TB_IMAGE_FIT_CONTAIN)place_contained_image(out,size,bg);
    else if(size.mode==TB_IMAGE_FIT_FILL && size.position)place_filled_image(out,size,bg);
    return ok;
}

int tb_image_decode_width(int kind,const unsigned char *src,size_t len,uint32_t bg,TbThumb *out,
                          unsigned limit,int (*cancel)(void *),void *ctx)
{ return tb_image_decode_fit(kind,src,len,bg,out,(TbImageFit){.limit=limit},cancel,ctx); }

int tb_image_decode(int kind,const unsigned char *src,size_t len,uint32_t bg,TbThumb *out,int (*cancel)(void *),void *ctx)
{ return tb_image_decode_width(kind,src,len,bg,out,TB_THUMB_W,cancel,ctx); }
