#ifndef TB_SVG_IMAGE_H
#define TB_SVG_IMAGE_H
#include "image.h"

enum { TB_SVG_NODES=128, TB_SVG_EDGES=4096, TB_SVG_CROSSINGS=256,
       TB_SVG_RULES=32, TB_SVG_DECLS=96 };
typedef struct {const char *p,*end;} TbSvgSpan;
typedef struct {TbSvgSpan attrs; unsigned char kind; unsigned short parent,next;} TbSvgNode;
typedef struct {short x,y,x1,y1; signed char sign;} TbSvgEdge;
typedef struct {short x; signed char sign;} TbSvgCrossing;
typedef struct {unsigned short lo,hi;} TbSvgRun;
typedef struct {
    unsigned short start;
    unsigned char length, first, count;
} TbSvgRule;
typedef struct {
    unsigned short start, length;
    unsigned char property;
} TbSvgDecl;
/* Images decode serially. Overlay this scratch with the bitmap row scratch;
 * never store input spans or working pointers in the published thumbnail. */
typedef struct {
    TbSvgNode node[TB_SVG_NODES+1];
    TbSvgSpan id[TB_SVG_NODES+1];
    TbSvgEdge edge[TB_SVG_EDGES];
    TbSvgCrossing cross[TB_SVG_CROSSINGS];
    TbSvgRun run[4][TB_SVG_CROSSINGS/2];
    uint32_t lut[257];
    unsigned char cover[TB_THUMB_W];
    TbSvgRule rule[TB_SVG_RULES];
    TbSvgDecl decl[TB_SVG_DECLS];
    unsigned nodes,edges,work,rules,decls,css_bytes;
    int (*cancel)(void *); void *ctx;
    TbThumb *out;
    const char *source, *source_end;
} TbSvgWorkspace;

typedef struct { unsigned start,skip,count; } TbImageClip;
typedef struct {
    TbImageClip x,y;
    unsigned object_w,object_h,num,den;
} TbImageObject;
typedef struct { unsigned width,height,left,top;int empty; } TbImagePlacement;

/* Passive, static SVG subset. Uses the ordinary image worker and output fit;
 * the rasterizer has no access to a document, a URL or an external loader. */
int tb_svg_image(TbSvgWorkspace *,const unsigned char *,size_t,uint32_t,TbThumb *,TbImageFit,
                 TbImagePlacement *,int (*cancel)(void *),void *);
TbImageObject tb_image_object(unsigned,unsigned,unsigned,unsigned,TbImageFit);
int tb_image_fit(TbThumb *,unsigned,unsigned,TbImageFit *);
#endif
