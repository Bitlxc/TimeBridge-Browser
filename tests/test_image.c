#include "../src/image.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static uint32_t seed=3571;
static uint32_t random_pixel(void) { seed=1664525u*seed+1013904223u; return seed; }
/* Deliberately scalar, including alpha. Accumulate once; do not average pairs. */
static uint32_t mean4(uint32_t a,uint32_t b,uint32_t c,uint32_t d)
{
    uint32_t out=0;
    for (unsigned k=0;k<32;k+=8) {
        unsigned sum=((a>>k)&255)+((b>>k)&255)+((c>>k)&255)+((d>>k)&255);
        out|=((sum+2)/4)<<k;
    }
    return out;
}
static uint32_t a[98],b[98],out[51];
static unsigned char data[TB_IMAGE_CAP];
static TbThumb thumb;
static int calls;
static int cancel(void *ctx) { (void)ctx; return ++calls==4; }
static void codec(const char *path,int kind,unsigned w,unsigned h)
{
    FILE *f=fopen(path,"rb"); size_t n; assert(f); n=fread(data,1,sizeof(data),f); assert(feof(f)); fclose(f);
    assert(tb_image_decode(kind,data,n,0xfffafbfcu,&thumb,NULL,NULL)); assert(thumb.w==w && thumb.h==h);
    const uint32_t bg=0xfffafbfcu;
    assert(tb_image_decode_fit(kind,data,n,bg,&thumb,(TbImageFit){15,10,12,0,0,0},NULL,NULL));
    assert(thumb.w==12 && thumb.h==8);
    assert(tb_image_decode_fit(kind,data,n,bg,&thumb,(TbImageFit){0,60,608,0,0,0},NULL,NULL));
    assert(thumb.w==(kind==TB_IMG_JPEG?80u:152u) && thumb.h==60);
    calls=0; assert(!tb_image_decode(kind,data,n,0xfffafbfcu,&thumb,cancel,NULL)); assert(!thumb.w && !thumb.h);
    assert(!tb_image_decode(kind,data,n/2,0xfffafbfcu,&thumb,NULL,NULL));
    assert(!tb_image_decode(kind,data,TB_IMAGE_CAP+1,0,&thumb,NULL,NULL));
}
static size_t fixture(const char *path)
{
    FILE *f=fopen(path,"rb");assert(f);
    size_t n=fread(data,1,sizeof(data),f);assert(n && feof(f));fclose(f);return n;
}
static void contain_jpeg(void)
{
    const uint32_t matte=0xffe2eaddu;
    static uint32_t expected[72*64];
    size_t n=fixture("tests/fixtures/jpeg-baseline.jpg");
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,(TbImageFit){72,64,608,0,0,0},NULL,NULL));
    memcpy(expected,thumb.pixels,sizeof(expected));
    const TbImageFit fits[]={
        {97,64,608,TB_IMAGE_FIT_CONTAIN,0,0},
        {72,81,608,TB_IMAGE_FIT_CONTAIN,0,0},
        {194,128,97,TB_IMAGE_FIT_CONTAIN,0,0},
        {97,64,608,TB_IMAGE_FIT_CONTAIN,(501u<<16)|1001u,0},
        {72,81,608,TB_IMAGE_FIT_CONTAIN,(251u<<16)|501u,0}
    };
    for(unsigned i=0;i<sizeof(fits)/sizeof(*fits);++i){
        unsigned width=i==1 || i==4?72:97,height=i==1 || i==4?81:64;
        unsigned left=i==3?25:(width-72)/2,top=i==4?4:(height-64)/2;
        assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fits[i],NULL,NULL));
        assert(thumb.w==width && thumb.h==height);
        for(unsigned y=0;y<height;++y){
            for(unsigned x=0;x<width;++x){
                unsigned col=x-left,row=y-top;
                uint32_t pixel=col<72 && row<64?expected[row*72+col]:matte;
                assert(thumb.pixels[y*width+x]==pixel);
            }
        }
    }
    static const struct { unsigned width,height; uint32_t position; int left,top; } offsets[]={
        {97,64,0xe001e002u,23,-1}, {97,64,0xa0029ffeu,-2,2},
        {72,64,0x9ffda002u,2,-3}, {97,64,0xa064a001u,1,100},
        {97,64,0xa0019f9cu,-100,1}, {72,81,0xe002e003u,-3,15},
        {97,64,0x01f55fbau,-2,0}, {72,81,0x645601f5u,0,19},
        {97,64,0x01f57fffu,205,0}
    };
    for(unsigned i=0;i<sizeof(offsets)/sizeof(*offsets);++i){
        unsigned width=offsets[i].width,height=offsets[i].height;
        TbImageFit fit={width,height,TB_THUMB_W,TB_IMAGE_FIT_CONTAIN,offsets[i].position,0};
        assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
        assert(thumb.w==width && thumb.h==height);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x){
            unsigned col=(unsigned)((int)x-offsets[i].left),row=(unsigned)((int)y-offsets[i].top);
            assert(thumb.pixels[y*width+x]==(col<72 && row<64?expected[row*72+col]:matte));
        }
        assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n/2,matte,&thumb,fit,NULL,NULL));
        assert(!thumb.w && !thumb.h);
    }
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,(TbImageFit){72,0,608,TB_IMAGE_FIT_CONTAIN,0,0},NULL,NULL));
    assert(thumb.w==72 && thumb.h==64 && !memcmp(expected,thumb.pixels,sizeof(expected)));
    assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n/2,matte,&thumb,fits[0],NULL,NULL));
    assert(!thumb.w && !thumb.h);
    puts("PASS centered contain: horizontal and vertical matte, odd slack, capped box, auto axis and truncation");
}
static void positioned_fill_jpeg(void)
{
    const uint32_t matte=0xffe2eaddu;
    static uint32_t reference[73*64];
    size_t n=fixture("tests/fixtures/jpeg-baseline.jpg");
    TbImageFit fit={73,64,TB_THUMB_W,TB_IMAGE_FIT_FILL,0,0};
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
    memcpy(reference,thumb.pixels,sizeof(reference));
    static const struct {uint32_t position,offset;int x,y;} cases[]={
        {0xe001e002u,0,-2,-1},{0xa005a003u,0,3,5},{0x01f55f00u,0,0,0},
        {0x60006000u,0xffd80028u,3,-2},{0x0000a049u,0,73,0}
    };
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        fit.position=cases[i].position;fit.position_offset=cases[i].offset;
        assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
        assert(thumb.w==73 && thumb.h==64);
        for(unsigned y=0;y<64;++y)for(unsigned x=0;x<73;++x){
            unsigned sx=(unsigned)((int)x-cases[i].x),sy=(unsigned)((int)y-cases[i].y);
            assert(thumb.pixels[y*73+x]==(sx<73 && sy<64?reference[sy*73+sx]:matte));
        }
    }
    assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n/2,matte,&thumb,fit,NULL,NULL));
    assert(tb_image_fill_position(0xe001e002u,0)==0x9fff9ffeu);
    assert(tb_image_fill_position(0x7fff4001u,0)==0);
    assert(tb_image_fill_position(0x60006000u,0x00070007u)==0);
    puts("PASS positioned fill: original resample grid, overlap directions, matte, subpixels, canonical keys and truncation");
}
static void natural_fit_jpeg(void)
{
    const uint32_t matte=0xffe2eaddu;
    static uint32_t full[145*129],small[73*64];
    size_t n=fixture("tests/fixtures/jpeg-baseline.jpg");
    assert(tb_image_decode(TB_IMG_JPEG,data,n,matte,&thumb,NULL,NULL));
    assert(thumb.w==145 && thumb.h==129);
    memcpy(full,thumb.pixels,sizeof(full));
    TbImageFit fit={73,64,TB_THUMB_W,TB_IMAGE_FIT_NONE,0x03e903e9u,0};
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
    assert(thumb.w==73 && thumb.h==64);
    for(unsigned y=0;y<64;++y)
        assert(!memcmp(thumb.pixels+y*73,full+(y+65)*145+72,73*sizeof(uint32_t)));
    fit.mode=TB_IMAGE_FIT_CONTAIN;
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
    memcpy(small,thumb.pixels,sizeof(small));
    fit.mode=TB_IMAGE_FIT_SCALE_DOWN;
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
    assert(thumb.w==73 && thumb.h==64 && !memcmp(thumb.pixels,small,sizeof(small)));
    fit.width=169;fit.height=137;
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
    assert(thumb.w==169 && thumb.h==137);
    for(unsigned y=0;y<137;++y)for(unsigned x=0;x<169;++x){
        uint32_t expected=x>=24 && y>=8?full[(y-8)*145+(x-24)]:matte;
        assert(thumb.pixels[y*169+x]==expected);
    }
    fit.position=0xa001bfffu;
    assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,NULL,NULL));
    for(unsigned i=0;i<169*137;++i)assert(thumb.pixels[i]==matte);
    assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n/2,matte,&thumb,fit,NULL,NULL));
    calls=0;assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n,matte,&thumb,fit,cancel,NULL));
    puts("PASS natural and scale-down JPEG: crop at original resolution, contain parity, matte, cancellation and truncation");
}
static void progressive_jpeg(void)
{
    static uint32_t baseline[145u*129u];
    static const TbImageFit sizes[]={{0,0,608,0,0,0},{73,65,608,0,0,0},{29,0,608,0,0,0},{73,65,608,1,0,0}};
    for(unsigned i=0;i<sizeof(sizes)/sizeof(*sizes);++i){
        size_t n=fixture("tests/fixtures/jpeg-baseline.jpg");
        assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,0,&thumb,sizes[i],NULL,NULL));
        unsigned w=thumb.w,h=thumb.h;
        memcpy(baseline,thumb.pixels,w*h*sizeof(*baseline));
        n=fixture("tests/fixtures/jpeg-progressive.jpg");
        assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,0,&thumb,sizes[i],NULL,NULL));
        assert(thumb.w==w && thumb.h==h && !memcmp(baseline,thumb.pixels,w*h*sizeof(*baseline)));
        calls=0;
        assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n,0,&thumb,sizes[i],cancel,NULL));
        assert(calls==4 && !thumb.w && !thumb.h);
        assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n/2,0,&thumb,sizes[i],NULL,NULL));
        assert(!thumb.w && !thumb.h);
    }
    size_t n=fixture("tests/fixtures/jpeg-gray-512.jpg");
    assert(tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    assert(thumb.w==240 && thumb.h==240 && thumb.pixels[0]==0xff7d7d7du);
    /* DC plus distinct AC bands: both valid inputs, only one in budget. */
    n=fixture("tests/fixtures/jpeg-gray-scan-24.jpg");
    assert(tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    assert(thumb.w==8 && thumb.h==8 && thumb.pixels[0]==0xff808080u);
    n=fixture("tests/fixtures/jpeg-gray-scan-25.jpg");
    assert(!tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    assert(!thumb.w && !thumb.h);
    puts("PASS bounded progressive JPEG: coefficient/scan caps, scaled pixel parity, cancel and truncation");
}
#ifdef _WIN32
static int has_spill(const char *glob)
{
    WIN32_FIND_DATAA result;
    HANDLE find=FindFirstFileA(glob,&result);
    if(find==INVALID_HANDLE_VALUE)return 0;
    FindClose(find);
    return 1;
}
static int cancel_after_spill(void *ctx)
{
    if((++calls&7)==0 && has_spill(ctx))return 1;
    return 0;
}
static int delay_after_spill(void *ctx)
{
    if((++calls&7)==0 && has_spill(ctx))Sleep(2600);
    return 0;
}
/* The fixed 24-scan gray fixture has one zero Huffman bit per 8x8 block
 * in every scan. Expand its one-block image without altering scan semantics. */
static size_t expand_zero_scans(unsigned width)
{
    unsigned char seed_jpeg[512];
    size_t n=fixture("tests/fixtures/jpeg-gray-scan-24.jpg"),at=0,out_at=0;
    assert(n<=sizeof(seed_jpeg));
    memcpy(seed_jpeg,data,n);
    size_t entropy=(width/8u)*(512u/8u)/8u;
    unsigned scans=0,sof=0;
    while(at<n){
        unsigned byte=seed_jpeg[at];
        if(byte==255 && at+12<n && seed_jpeg[at+1]==0xc2){
            seed_jpeg[at+5]=2;seed_jpeg[at+6]=0;
            seed_jpeg[at+7]=(unsigned char)(width>>8);seed_jpeg[at+8]=0;
            ++sof;
        }
        if(byte==255 && at+10<n && seed_jpeg[at+1]==0xda){
            assert(seed_jpeg[at+10]==0x7f && out_at+10+entropy<sizeof(data));
            memcpy(data+out_at,seed_jpeg+at,10);out_at+=10;
            memset(data+out_at,0,entropy);out_at+=entropy;
            at+=11;++scans;
        }else data[out_at++]=seed_jpeg[at++];
    }
    assert(sof==1 && scans==24);
    return out_at;
}
static void progressive_spill(void)
{
    static uint32_t ref[TB_THUMB_W*TB_THUMB_H];
    static const TbImageFit fit[]={{0,0,608,0,0,0},{73,91,608,0,0,0},{175,0,608,0,0,0}};
    char temp[MAX_PATH],dir[MAX_PATH],glob[MAX_PATH],old[MAX_PATH],old_tmp[MAX_PATH];
    DWORD saved=GetEnvironmentVariableA("TEMP",old,sizeof(old));
    DWORD saved_tmp=GetEnvironmentVariableA("TMP",old_tmp,sizeof(old_tmp));
    assert(saved<sizeof(old) && saved_tmp<sizeof(old_tmp));
    DWORD ntemp=GetFullPathNameA("build",sizeof(temp),temp,NULL);
    assert(ntemp && ntemp<sizeof(temp));
    assert(GetTempFileNameA(temp,"tbt",0,dir));
    assert(DeleteFileA(dir) && CreateDirectoryA(dir,NULL));
    assert(strlen(dir)+sizeof("\\tbj*.tmp")<=sizeof(glob));
    strcpy(glob,dir);strcat(glob,"\\tbj*.tmp");
    assert(SetEnvironmentVariableA("TEMP",dir) && SetEnvironmentVariableA("TMP",dir));
    for(unsigned i=0;i<sizeof(fit)/sizeof(*fit);++i){
        size_t n=fixture("tests/fixtures/jpeg-spill-baseline.jpg");
        assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,0,&thumb,fit[i],NULL,NULL));
        unsigned w=thumb.w,h=thumb.h;
        memcpy(ref,thumb.pixels,w*h*sizeof(*ref));
        n=fixture("tests/fixtures/jpeg-spill-progressive.jpg");
        assert(tb_image_decode_fit(TB_IMG_JPEG,data,n,0,&thumb,fit[i],NULL,NULL));
        assert(thumb.w==w && thumb.h==h && !memcmp(ref,thumb.pixels,w*h*sizeof(*ref)));
        assert(!has_spill(glob));
        calls=0;
        assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n,0,&thumb,fit[i],cancel_after_spill,glob));
        assert(calls>8 && !has_spill(glob) && !thumb.w && !thumb.h);
        assert(!tb_image_decode_fit(TB_IMG_JPEG,data,n-2,0,&thumb,fit[i],NULL,NULL));
        assert(!has_spill(glob) && !thumb.w && !thumb.h);
    }
    size_t n=fixture("tests/fixtures/jpeg-gray-513.jpg");
    assert(tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    assert(thumb.w==240 && thumb.h==240 && thumb.pixels[0]==0xff7d7d7du && !has_spill(glob));
    n=fixture("tests/fixtures/jpeg-spill-gray-1024.jpg");
    assert(tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    assert(thumb.w==480 && thumb.h==240 && thumb.pixels[480*240-1]==0xff7d7d7du && !has_spill(glob));
    n=expand_zero_scans(512);
    assert(tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    assert(thumb.w==240 && thumb.h==240 && thumb.pixels[0]==0xff808080u);
    n=expand_zero_scans(1024);
    assert(!tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL)); /* 24 scans fit, disk traffic does not */
    assert(!thumb.w && !thumb.h && !has_spill(glob));
    n=fixture("tests/fixtures/jpeg-spill-progressive.jpg");
    calls=0;
    assert(!tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,delay_after_spill,glob));
    assert(calls>8 && !thumb.w && !thumb.h && !has_spill(glob));
    n=fixture("tests/fixtures/jpeg-spill-gray-1025.jpg");
    calls=0;
    assert(!tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,cancel_after_spill,glob));
    assert(calls<=1 && !has_spill(glob)); /* reject before preloading coefficients */
    assert(RemoveDirectoryA(dir)); /* no leaked temp files on any path */
    n=fixture("tests/fixtures/jpeg-spill-progressive.jpg");
    assert(!tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL)); /* absent temp dir */
    assert(!thumb.w && !thumb.h);
    n=fixture("tests/fixtures/jpeg-gray-512.jpg");
    assert(tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    n=fixture("tests/fixtures/jpeg-spill-baseline.jpg");
    assert(tb_image_decode(TB_IMG_JPEG,data,n,0,&thumb,NULL,NULL));
    assert(SetEnvironmentVariableA("TEMP",saved?old:NULL));
    assert(SetEnvironmentVariableA("TMP",saved_tmp?old_tmp:NULL));
    puts("PASS progressive JPEG windows: 3 pixel-exact scaled fits, 1 MiB edge, transfer/time caps, live cancel and scratch cleanup");
}
#endif
#define SVG_OPEN "<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10' viewBox='0 0 10 10'>"
#define SVG_PUBLIC_ID "-//W3C//DTD SVG 1.1//EN"
#define SVG_SYSTEM_ID "http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd"
#define SVG_DOCTYPE "<!DOCTYPE svg PUBLIC '" SVG_PUBLIC_ID "' \"" SVG_SYSTEM_ID "\">"
#define SVG_BG 0xfffdfcfbu
#define SVG_EDITORS " xmlns:inkscape='http://www.inkscape.org/namespaces/inkscape'" \
                    " xmlns:sodipodi='http://sodipodi.sourceforge.net/DTD/sodipodi-0.dtd'"
#define SVG_EXPORT_OPEN "<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10'" SVG_EDITORS
#define SVG_RAMP "<linearGradient id='p' gradientUnits='userSpaceOnUse' x1='2e-8' y1='0' x2='10' y2='0'>"
#define SVG_RAMP_END "<stop offset='1' stop-color='blue'/></linearGradient>"
#define SVG_RAMP_PAINT "<rect width='10' height='10' fill='url(#p)'/>"
static int svg(const char *xml)
{
    return tb_image_decode(TB_IMG_SVG,(const unsigned char *)xml,strlen(xml),SVG_BG,&thumb,NULL,NULL);
}
static void svg_tests(void)
{
    const char *scene=SVG_OPEN
        "<defs><clipPath id='cut'><rect width='6' height='10'/></clipPath>"
        "<linearGradient id='shade' gradientUnits='userSpaceOnUse' x1='0' y1='0' x2='6' y2='0'>"
        "<stop offset='0' stop-color='#ff0000'/><stop style='stop-color:#0000ff' offset='100%'/></linearGradient></defs>"
        "<g clip-path='url(#cut)' transform='translate(1 0)'>"
        "<path fill='url(#shade)' fill-rule='evenodd' d='M0 0 H9 V10 H0 Z M2 2 h2 v3 h-2 z'/></g>"
        "<rect x='7.5' y='7' width='2' height='2' fill='#000' fill-opacity='.5'/></svg>";
    assert(svg(scene) && thumb.w==10 && thumb.h==10);
    assert(thumb.pixels[0]==SVG_BG && thumb.pixels[7]==SVG_BG);
    assert(thumb.pixels[1]==0xffea0015u && thumb.pixels[6]==0xff1500eau);
    assert(thumb.pixels[23]==SVG_BG && thumb.pixels[25]!=SVG_BG);
    assert(thumb.pixels[77]==0xffbebdbcu && thumb.pixels[78]==0xff7f7e7eu);
    assert(svg(SVG_OPEN
        "<g display='none'><g display='inline'><rect display='inline' width='10' height='10' fill='blue' opacity='.3'/></g></g>"
        "<rect display='none' width='10' height='10' fill='red'/>"
        "<rect display='inline' x='2' y='2' width='4' height='4' fill='#447755'/></svg>"));
    assert(thumb.pixels[0]==SVG_BG && thumb.pixels[22]==0xff447755u && thumb.pixels[66]==SVG_BG);
    assert(!svg(SVG_OPEN "<g display='none'><script/></g></svg>"));
    assert(!svg(SVG_OPEN "<g display='none'><use href='other.svg#shape'/></g></svg>"));
    assert(!svg(SVG_OPEN "<g display='none'><rect/></svg>"));
    assert(!svg(SVG_OPEN "<rect display='inline' opacity='.3' width='10' height='10'/></svg>"));
    const char *legacy="<?xml version='1.0'?>\n<!-- legacy export -->" SVG_DOCTYPE
        "<svg xmlns='http://www.w3.org/2000/svg' xmlns:xlink='http://www.w3.org/1999/xlink' "
        "width='10' height='10' viewBox='0 0 10 10' x='7px' y='3' xml:space='preserve' enable-background='new 0 0 10 10'>"
        "<g><rect width='10' height='10' fill='url(#ink)'/>"
        "<linearGradient id='ink' gradientUnits='userSpaceOnUse' x1='2' y1='0' x2='8' y2='0'>"
        "<stop offset='0' style='stop-color:#070'/><stop offset='1' stop-color='#44c'/>"
        "</linearGradient></g></svg>";
    assert(svg(legacy) && thumb.w==10 && thumb.h==10);
    assert(thumb.pixels[0]==0xff007700u && thumb.pixels[9]==0xff4444ccu);
    assert(thumb.pixels[5]!=thumb.pixels[0] && thumb.pixels[5]!=thumb.pixels[9]);
    assert(svg(SVG_OPEN "<rect width='5' height='10' style='fill:rgb(300,128.4,-5)'/>"
        "<rect x='5' width='5' height='5' fill='rgb(50%, 25%, 100%)'/>"
        "<rect x='5' y='5' width='5' height='5' fill='lime'/></svg>"));
    assert(thumb.pixels[0]==0xffff8000u && thumb.pixels[5]==0xff8040ffu && thumb.pixels[55]==0xff00ff00u);
    assert(!svg(SVG_OPEN "<rect width='10' height='10' fill='rgb(1%,2,3%)'/></svg>"));
    assert(!svg(SVG_OPEN "<rect width='10' height='10' fill='rgb(1,2,3,4)'/></svg>"));
    uint32_t expected[100];
    assert(svg(SVG_OPEN SVG_RAMP "<stop offset='0' stop-color='red'/>" SVG_RAMP_END SVG_RAMP_PAINT "</svg>"));
    memcpy(expected,thumb.pixels,sizeof(expected));
    assert(svg(SVG_EXPORT_OPEN " sodipodi:docname='Figure.svg'>"
        "<sodipodi:namedview id='page' pagecolor='#fff' borderopacity='1' inkscape:pageopacity='0'/>"
        "<g inkscape:label='Example' inkscape:groupmode='layer'>"
        SVG_RAMP "<stop stop-color='red'/>" SVG_RAMP_END SVG_RAMP_PAINT "</g></svg>"));
    assert(!memcmp(expected,thumb.pixels,sizeof(expected)));
    assert(svg(SVG_EXPORT_OPEN " inkscape:version='1.2.2' sodipodi:docname='export.svg'>"
        "<sodipodi:namedview id='namedview54' pagecolor='#fff' bordercolor='#000' borderopacity='0.25' "
        "showgrid='false' inkscape:showpageshadow='2' inkscape:pageopacity='0' "
        "inkscape:pagecheckerboard='0' inkscape:deskcolor='#d1d1d1' inkscape:document-units='in' "
        "inkscape:zoom='2.1' inkscape:cx='239' inkscape:cy='240' inkscape:window-width='2560' "
        "inkscape:window-height='1382' inkscape:window-x='0' inkscape:window-y='0' "
        "inkscape:window-maximized='1' inkscape:current-layer='Layer_1'/>"
        SVG_RAMP "<stop stop-color='red'/>" SVG_RAMP_END SVG_RAMP_PAINT "</svg>"));
    assert(!memcmp(expected,thumb.pixels,sizeof(expected)));
    assert(svg(SVG_OPEN SVG_RAMP "<stop offset='.5' stop-color='red'/><stop stop-color='#00ff00'/>"
        SVG_RAMP_END SVG_RAMP_PAINT "</svg>"));
    assert(thumb.pixels[0]==0xffff0000u && thumb.pixels[6]!=thumb.pixels[0]);
    assert(svg(SVG_OPEN "<g aria-label='icon' transform='rotate(90,5,5)'>"
        "<rect x='2' y='4' width='4' height='2' fill='#23c'/></g></svg>"));
    assert(thumb.pixels[24]==0xff2233ccu && thumb.pixels[55]==0xff2233ccu);
    assert(thumb.pixels[23]==SVG_BG && thumb.pixels[64]==SVG_BG);
    assert(svg(SVG_OPEN "<circle cx='5' cy='5' r='3' fill='none' stroke='blue' stroke-width='2' "
        "fill-opacity='0'/></svg>"));
    assert(thumb.pixels[15]!=SVG_BG && thumb.pixels[25]==0xff0000ffu);
    assert(thumb.pixels[55]==SVG_BG && thumb.pixels[44]==SVG_BG);
    assert(svg(SVG_OPEN "<g fill='none' stroke='black' stroke-opacity='.5' stroke-width='2'>"
        "<path d='M2 5 8 5'/></g></svg>"));
    assert(thumb.pixels[42]==0xff7f7e7eu && thumb.pixels[57]==0xff7f7e7eu);
    assert(thumb.pixels[41]==SVG_BG && thumb.pixels[48]==SVG_BG && thumb.pixels[32]==SVG_BG);
    assert(svg(SVG_OPEN "<line x1='2' x2='8' y1='5' y2='5' stroke='red' stroke-width='2' stroke-linecap='square'/></svg>"));
    assert(thumb.pixels[41]==0xffff0000u && thumb.pixels[48]==0xffff0000u && thumb.pixels[40]==SVG_BG);
    assert(svg(SVG_OPEN "<path d='m2 5h6' fill='none' stroke='red' stroke-width='2' stroke-linecap='round'/></svg>"));
    assert(thumb.pixels[41]!=SVG_BG && thumb.pixels[41]!=0xffff0000u && thumb.pixels[42]==0xffff0000u);
    assert(svg(SVG_OPEN "<path d='M5 5L5 5' fill='none' stroke='red' stroke-width='4' stroke-linecap='round'/></svg>"));
    assert(thumb.pixels[55]==0xffff0000u && thumb.pixels[77]==SVG_BG);
    assert(svg(SVG_OPEN "<path d='M5 5' fill='none' stroke='red' stroke-width='4' stroke-linecap='round'/></svg>"));
    assert(thumb.pixels[55]==SVG_BG);
    assert(svg(SVG_OPEN "<circle cx='5' cy='5' r='1' fill='none' stroke='blue' stroke-width='4'/></svg>"));
    assert(thumb.pixels[55]==0xff0000ffu);
    assert(svg(SVG_OPEN "<g fill='none' stroke='red' stroke-width='2' stroke-dasharray='2'>"
        "<path d='M1 2H9M1 7H9'/></g></svg>"));
    assert(thumb.pixels[11]==0xffff0000u && thumb.pixels[12]==0xffff0000u && thumb.pixels[13]==SVG_BG &&
           thumb.pixels[15]==0xffff0000u && thumb.pixels[17]==SVG_BG);
    for(unsigned i=1;i<10;++i)assert(thumb.pixels[10+i]==thumb.pixels[60+i]);
    assert(svg(SVG_OPEN "<line x1='1' x2='9' y1='5' y2='5' stroke='red' stroke-width='2' "
        "style='stroke-dasharray: 3, 2; stroke-dashoffset: -2'/></svg>"));
    assert(thumb.pixels[41]==SVG_BG && thumb.pixels[42]==SVG_BG && thumb.pixels[43]==0xffff0000u &&
           thumb.pixels[45]==0xffff0000u && thumb.pixels[46]==SVG_BG);
    assert(svg(SVG_OPEN "<path d='M2 2H8V8H2Z' fill='none' stroke='black' stroke-opacity='.5' "
        "stroke-width='2' stroke-dasharray='32 4'/></svg>"));
    assert(thumb.pixels[11]==0xff7f7e7eu && thumb.pixels[22]==0xff7f7e7eu && thumb.pixels[44]==SVG_BG);
    assert(svg(SVG_OPEN "<path d='M1 2H9' fill='none' stroke='red' stroke-width='2' stroke-dasharray='0 0'/></svg>"));
    assert(thumb.pixels[11]==0xffff0000u && thumb.pixels[18]==0xffff0000u);
    assert(!svg(SVG_OPEN "<path d='M1 2H9' fill='none' stroke='red' stroke-dasharray='0 2'/></svg>"));
    assert(!svg(SVG_OPEN "<path d='M1 2H9' fill='none' stroke='red' stroke-dasharray='2,'/></svg>"));
    assert(!svg(SVG_OPEN "<path d='M1 2H9' fill='none' stroke='red' stroke-dasharray='2 -1'/></svg>"));
    assert(!svg(SVG_OPEN "<path d='M1 2H9' fill='none' stroke='red' stroke-dasharray='.0001'/></svg>"));
    assert(!svg(SVG_OPEN "<path d='M1 2H9' fill='none' stroke='red' stroke-dasharray='1 2 1 2 1 2 1 2 1'/></svg>"));
    assert(!svg(SVG_OPEN "<path d='M1 2H4' transform='scale(2 1)' fill='none' stroke='red' stroke-dasharray='2'/></svg>"));
    assert(svg(SVG_OPEN "<use href='#tile' x='1' fill='red'></use><use href='#tile' x='6' fill='blue'/>"
        "<defs><g id='tile' transform='translate(0 2)'><rect width='2' height='3'/></g></defs></svg>"));
    assert(thumb.pixels[31]==0xffff0000u && thumb.pixels[36]==0xff0000ffu && thumb.pixels[39]==SVG_BG);
    assert(svg(SVG_OPEN "<g mask='url(#cut)' fill='red'><rect width='10' height='10'/></g>"
        "<mask id='cut'><rect width='10' height='10' fill='white'/><rect id='hole' x='2' y='2' width='3' height='4'/>"
        "<use href='#hole' transform='translate(8 0) scale(-1 1)'/></mask></svg>"));
    assert(thumb.pixels[30]==0xffff0000u && thumb.pixels[33]==SVG_BG && thumb.pixels[34]==SVG_BG &&
        thumb.pixels[35]==SVG_BG && thumb.pixels[37]==0xffff0000u);
    assert(svg(SVG_OPEN "<path d='M3 3H7V7H3Z' fill='red' stroke='red' stroke-width='2' stroke-linejoin='round'/></svg>"));
    assert(thumb.pixels[52]==0xffff0000u && thumb.pixels[55]==0xffff0000u && thumb.pixels[51]==SVG_BG);
    assert(svg(SVG_OPEN "<polygon points='3,3 7,3 5,7' fill='red' stroke='red' stroke-width='2' stroke-linejoin='round'/></svg>"));
    assert(thumb.pixels[25]==0xffff0000u && thumb.pixels[85]==SVG_BG);
    assert(svg(SVG_OPEN "<path data-name='Arc 1' d='M1 5a4 4 0 018 0 4 4 0 01-8 0Z' fill='red'/></svg>"));
    assert(thumb.pixels[25]==0xffff0000u && thumb.pixels[75]==0xffff0000u && thumb.pixels[0]==SVG_BG);
    assert(svg(SVG_OPEN "<path d='M1 5A-1 -1 0 0 1 9 5Z' fill='red'/></svg>"));
    assert(thumb.pixels[25]==0xffff0000u && thumb.pixels[75]==SVG_BG);
    assert(svg(SVG_OPEN "<path d='M1 5A1 1 0 1 0 9 5Z' fill='red'/></svg>"));
    assert(thumb.pixels[25]==SVG_BG && thumb.pixels[75]==0xffff0000u);
    assert(svg(SVG_OPEN "<path d='M1 1A0 1 5 1 1 9 1A2 3 0 1 0 9 1V9H1Z' fill='red'/></svg>"));
    assert(thumb.pixels[55]==0xffff0000u && thumb.pixels[0]==SVG_BG);
    static const char *const bad[]={
        "<!DOCTYPE svg [<!ENTITY f SYSTEM 'file:///bad'>]>" SVG_OPEN "</svg>",
        "<!DOCTYPE svg PUBLIC '" SVG_PUBLIC_ID "' '" SVG_SYSTEM_ID "' []>" SVG_OPEN "</svg>",
        "<!DOCTYPE svg PUBLIC '" SVG_PUBLIC_ID "' 'https://example.invalid/other.dtd'>" SVG_OPEN "</svg>",
        "<!DOCTYPE svg SYSTEM '" SVG_SYSTEM_ID "'>" SVG_OPEN "</svg>",
        SVG_DOCTYPE SVG_DOCTYPE SVG_OPEN "</svg>", SVG_OPEN SVG_DOCTYPE "</svg>",
        SVG_DOCTYPE SVG_OPEN "<g xml:space='preserve'/></svg>",
        SVG_DOCTYPE SVG_OPEN "<defs><linearGradient href='https://example.invalid/p'/></defs></svg>",
        SVG_DOCTYPE SVG_OPEN "<linearGradient><rect width='4' height='4'/></linearGradient></svg>",
        SVG_DOCTYPE SVG_OPEN "<linearGradient><stop><rect/></stop></linearGradient></svg>",
        SVG_OPEN "<script/><rect height='4' width='4'/></svg>",
        SVG_OPEN "<sodipodi:namedview/></svg>",
        SVG_OPEN "<g inkscape:groupmode='layer'/></svg>",
        SVG_EXPORT_OPEN "><sodipodi:namedview><script/></sodipodi:namedview></svg>",
        SVG_EXPORT_OPEN "><sodipodi:namedview></sodipodi:namedview></svg>",
        SVG_EXPORT_OPEN "><sodipodi:namedview onload='start()'/></svg>",
        SVG_EXPORT_OPEN "><sodipodi:namedview href='image.svg'/></svg>",
        SVG_EXPORT_OPEN "><g><sodipodi:namedview/></g></svg>",
        SVG_EXPORT_OPEN "><g inkscape:unknown='flag'/></svg>",
        SVG_EXPORT_OPEN "><g xmlns:inkscape='http://www.inkscape.org/namespaces/inkscape'/></svg>",
        SVG_EXPORT_OPEN " sodipodi:docname='x' sodipodi:docname='y'></svg>",
        SVG_EXPORT_OPEN "><sodipodi:namedview id='x'/><g id='x'/></svg>",
        SVG_EXPORT_OPEN "><sodipodi:namedview pagecolor='#fff' pagecolor='#222'/></svg>",
        SVG_EXPORT_OPEN "><foreignObject/></svg>",
        "<svg xmlns='http://www.w3.org/2000/svg' xmlns:sodipodi='https://example.invalid/ns'>"
        "<sodipodi:namedview/></svg>",
        "<svg xmlns='http://www.w3.org/2000/svg' sodipodi:docname='x'></svg>",
        SVG_OPEN SVG_RAMP "<stop offset='' stop-color='red'/>" SVG_RAMP_END SVG_RAMP_PAINT "</svg>",
        SVG_OPEN "<image/></svg>", SVG_OPEN "<use/></svg>",
        SVG_OPEN "<use href='#unresolved'/></svg>",
        SVG_OPEN "<use xlink:href='#r'/><rect id='r' width='2' height='2'/></svg>",
        SVG_OPEN "<use href='other.svg#r'/></svg>",
        SVG_OPEN "<g id='g'><use href='#g'/></g></svg>",
        SVG_OPEN "<rect width='9' height='9' mask='url(#cut)'/><mask id='cut' mask-type='alpha'>"
        "<rect width='10' height='10' fill='white'/></mask></svg>",
        SVG_OPEN "<rect width='9' height='9' mask='url(#cut)'/><mask id='cut'>"
        "<rect width='10' height='10' fill='white'/><circle r='3' fill-opacity='.5'/></mask></svg>",
        SVG_OPEN "<path d='M2 2 H6 V6' stroke='black' stroke-linejoin='round'/></svg>",
        SVG_OPEN "<g style='display:none'/></svg>", SVG_OPEN "<rect onclick='x'/></svg>",
        SVG_OPEN "<rect width='4' height='4' fill='url(https://example.invalid/p)'/></svg>",
        SVG_OPEN "<rect width='4' height='4' fill='url(#missing)'/></svg>",
        SVG_OPEN "<rect width='4' height='4' fill='&#35;e00'/></svg>",
        SVG_OPEN "<g><rect/></svg>", SVG_OPEN "<g id='a'/><g id='a'/></svg>",
        SVG_OPEN "<path d='M0 0 A2 2 0 2 0 2 2'/></svg>",
        SVG_OPEN "<path d='M0 0 A2 2 0 0 +1 2 2'/></svg>",
        SVG_OPEN "<path d='M0 0 A2 2 0 0,0,'/></svg>",
        SVG_OPEN "<path d='M0 0 A2 2 0.010 2 2'/></svg>",
        SVG_OPEN "<path d='M0 0 A5 .000001 0 0 1 2 2'/></svg>",
        SVG_OPEN "<path data-name='a' data-name='b' d='M1 1h5v5z'/></svg>",
        SVG_OPEN "<path d='M0 0 L0 1e999'/></svg>",
        SVG_OPEN "<g transform='rotate(90 5)'><rect width='4' height='4'/></g></svg>",
        SVG_OPEN "<g transform='rotate(90,5,5,5)'><rect width='4' height='4'/></g></svg>",
        SVG_OPEN "<path d='M2 2h6v6' fill='none' stroke='red' transform='scale(1,2)'/></svg>",
        SVG_OPEN "<circle cx='5' cy='5' r='3' fill='none' stroke='url(#other)'/></svg>",
        SVG_OPEN "<path d='M0 0 L99999 1'/></svg>",
        SVG_OPEN "<rect width='10' height='10' fill='red'/><path d='M1,'/></svg>",
        "<svg width='10' height='10'><rect width='5' height='5'/></svg>",
        "<?xml-stylesheet href='http://example.invalid/s'?>" SVG_OPEN "</svg>",
        SVG_OPEN "<g><g><g><g><g><g><g><g><g><g><g><g/></g></g></g></g></g></g></g></g></g></g></g></svg>"
    };
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i){assert(!svg(bad[i]));assert(!thumb.w && !thumb.h);}
    calls=0;assert(!tb_image_decode(TB_IMG_SVG,(const unsigned char *)scene,strlen(scene),SVG_BG,&thumb,cancel,NULL));
    assert(calls==4 && !thumb.w && !thumb.h);
    memset(data,' ',TB_SVG_CAP+1);strcpy((char *)data,SVG_OPEN "</svg>");
    memset(data+strlen((char *)data),' ',TB_SVG_CAP+1-strlen((char *)data));
    assert(tb_image_decode(TB_IMG_SVG,data,TB_SVG_CAP,SVG_BG,&thumb,NULL,NULL));
    assert(!tb_image_decode(TB_IMG_SVG,data,TB_SVG_CAP+1,SVG_BG,&thumb,NULL,NULL));
    /* One row with 258 crossings: hit the explicit bound, not the edge
     * allocator. The result is unpublished rather than a half-painted image. */
    char path[8192]=SVG_OPEN "<path d='";
    size_t n=strlen(path);
    for(unsigned i=0;i<129;++i){const char box[]="M1 1h8v8h-8z ";memcpy(path+n,box,sizeof(box)-1);n+=sizeof(box)-1;}
    strcpy(path+n,"'/></svg>");assert(!svg(path) && !thumb.w && !thumb.h);
    puts("PASS SVG: gradient, clip, winding, alpha, caps, cancel, inert rejection");
}
static void svg_circle_runs(void)
{
    static const char circles[]= "<circle r='2.5' cy=\"5\" cx='4'/> <circle cx='6' cy='5' r='2.5' />";
    static const char single[]= "<circle r='2.5' cy='5' cx='4'/><!-- break run --><circle cx='6' cy='5' r='2.5'/>";
    char page[512];uint32_t expected[100];
    const char *paint[]={"fill='blue' fill-opacity='.5'", "fill='none' stroke='blue' stroke-width='1'"};
    for(unsigned i=0;i<sizeof(paint)/sizeof(*paint);++i){
        snprintf(page,sizeof(page),"%s<g %s>%s</g></svg>",SVG_OPEN,paint[i],single);
        assert(svg(page));
        memcpy(expected,thumb.pixels,sizeof(expected));
        snprintf(page,sizeof(page),"%s<g %s>%s</g></svg>",SVG_OPEN,paint[i],circles);
        assert(svg(page) && !memcmp(expected,thumb.pixels,sizeof(expected)));
    }
    const char lead[]=SVG_OPEN "<clipPath id='visible'><rect height='10' width='5'/></clipPath>"
        "<g clip-path='url(#visible)' fill='blue'>";
    const char one[]="<circle cx='5' cy='5' r='3'/>";
    char *at=(char *)data;
    memcpy(at,lead,sizeof(lead)-1);at+=sizeof(lead)-1;
    for(unsigned i=0;i<576;++i){memcpy(at,one,sizeof(one)-1);at+=sizeof(one)-1;}
    strcpy(at,"</g></svg>");
    assert(svg((const char *)data) && thumb.w==10 && thumb.h==10);
    assert(thumb.pixels[54]==0xff0000ffu && thumb.pixels[55]==SVG_BG);
    strcpy(at,"<circle cx='0' cy='0' r='2' onload='x'/></g></svg>");
    assert(!svg((const char *)data) && !thumb.w && !thumb.h);
    assert(!svg(SVG_OPEN "<g><circle cx='1' cy='2' r='1'/><circle cx='2' cy='3' r='bad'/></g></svg>"));
    assert(!svg(SVG_OPEN "<clipPath><g><rect width='5' height='5'/></g></clipPath></svg>"));
    const char ramp[]=SVG_OPEN
        "<linearGradient id='alpha' gradientUnits='userSpaceOnUse' x1='2.5' y1='0' x2='6.5' y2='0'>"
        "<stop offset='0' stop-color='red'/><stop offset='1' stop-color='blue' stop-opacity='0'/>"
        "</linearGradient><rect width='10' height='10' fill='url(#alpha)' fill-opacity='50%'/></svg>";
    assert(svg(ramp));
    assert(thumb.pixels[54]==0xffdebddcu && thumb.pixels[57]==SVG_BG);
    puts("PASS SVG circle runs: ordered shared paint, 576 clipped circles, passive parsing and alpha ramp");
}
static void svg_class_styles(void)
{
    const char page[]= "<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10' "
        "class='root' style='enable-background:new 0 0 10 10'>"
        "<defs><rect id='stamp' class='stamp' width='2' height='2'/></defs>"
        "<style type='text/css'>/* order */ .root { fill:#455a64 }"
        ".late, .stamp { fill:green } .second {fill:blue}</style>"
        "<g class='root'><circle cx='2' cy='7' r='1'/><circle cx='4' cy='7' r='1'/></g>"
        "<rect width='2' height='4' class='second&#32;late'/>"
        "</svg>";
    /* Attribute entities remain outside this XML subset. */
    assert(!svg(page));
    assert(svg("<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10' "
        "class='root' style='enable-background:new 0 0 10 10'>"
        "<defs><rect id='stamp' class='stamp' width='2' height='2'/></defs>"
        "<style type='text/css'>/* order */ .root { fill:#455a64 }"
        ".late, .stamp { fill:green } .second {fill:blue}</style>"
        "<g class='root'><circle cx='2' cy='7' r='1'/><circle cx='4' cy='7' r='1'/></g>"
        "<rect width='2' height='4' class='second late' fill='red'/>"
        "<rect x='2' width='2' height='4' class='late second' fill='red' style='fill:#0f0'/>"
        "<rect x='4' width='2' height='4' class='ROOT'/>"
        "<use href='#stamp' x='6'/>"
        "<rect x='8' width='2' height='4' class='second extra'/>"
        "<style><![CDATA[.extra {fill:#c93}]]></style></svg>"));
    assert(thumb.pixels[10]==0xff0000ffu && thumb.pixels[12]==0xff00ff00u);
    assert(thumb.pixels[14]==0xff455a64u && thumb.pixels[16]==0xff008000u);
    assert(thumb.pixels[18]==0xffcc9933u && thumb.pixels[71]!=SVG_BG && thumb.pixels[73]!=SVG_BG);
    assert(svg("<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10' viewBox='0 0 10 10' clip-rule='evenodd'>"
        "<defs><clipPath id='cut'><path d='M0 0h8v8h-8z M2 2h4v4h-4z'/></clipPath></defs>"
        "<rect width='10' height='10' fill='red' clip-path='url(#cut)'/></svg>"));
    assert(thumb.pixels[11]==0xffff0000u && thumb.pixels[33]==SVG_BG);
    assert(svg("<svg xmlns='http://www.w3.org/2000/svg' width='10' height='10' viewBox='0 0 10 10' clip-rule='evenodd'>"
        "<defs><clipPath id='cut'><path d='M0 0h8v8h-8z M2 2h4v4h-4z'/></clipPath></defs>"
        "<g clip-rule='nonzero'><rect width='10' height='10' fill='red' clip-path='url(#cut)'/></g></svg>"));
    assert(thumb.pixels[11]==0xffff0000u && thumb.pixels[33]==0xffff0000u);
    assert(svg(SVG_OPEN "<rect class='extra' width='10' height='10'/></svg>") &&
        thumb.pixels[18]==0xff000000u);
    assert(svg(SVG_OPEN "<defs><linearGradient id='ramp' gradientUnits='userSpaceOnUse' x1='0' y1='0' x2='10' y2='0'>"
        "<stop offset='0' class='start'/><stop offset='1' class='end'/>"
        "</linearGradient><style>.start{stop-color:#c00}.end{stop-color:#00c}</style></defs>"
        "<rect width='10' height='10' fill='url(#ramp)'/></svg>"));
    assert(thumb.pixels[0]!=thumb.pixels[9]);
    assert(!svg(SVG_OPEN "<style>.a .b{fill:red}</style></svg>"));
    assert(!svg(SVG_OPEN "<style>.a,.b:hover{fill:red}</style></svg>"));
    assert(!svg(SVG_OPEN "<style>@import url(external.css);</style></svg>"));
    assert(!svg(SVG_OPEN "<style>.a{fill:red!important}</style></svg>"));
    assert(!svg(SVG_OPEN "<style>.a{fill:red;</style></svg>"));
    assert(!svg(SVG_OPEN "<style type='text/plain'>.a{fill:red}</style></svg>"));
    assert(!svg(SVG_OPEN "<style>.a{fill:url(http://host/f.svg#x)}</style>"
        "<rect width='10' height='10' class='a'/></svg>"));
    assert(!svg(SVG_OPEN "<style><script/></style></svg>"));
    assert(!svg(SVG_OPEN "<g style='enable-background:new'/></svg>"));
    assert(!svg("<svg xmlns='http://www.w3.org/2000/svg' style='enable-background:new 0 0 -1 10'/>"));
    char limits[5000];
    char *at=limits+sprintf(limits,"%s<style>",SVG_OPEN);
    for (unsigned i=0;i<32;++i) at+=sprintf(at,".a%u{fill:red}",i);
    strcpy(at,"</style><rect width='10' height='10' class='a31'/></svg>");
    assert(svg(limits) && thumb.pixels[0]==0xffff0000u);
    strcpy(at,".overflow{fill:blue}</style></svg>");
    assert(!svg(limits));
    at=limits+sprintf(limits,"%s<style>",SVG_OPEN);
    for (unsigned i=0;i<24;++i)
        at+=sprintf(at,".a%u{fill:red;stroke:blue;stroke-width:1;fill-opacity:1}",i);
    strcpy(at,"</style></svg>");
    assert(svg(limits));
    strcpy(at,".overflow{fill:blue}</style></svg>");
    assert(!svg(limits));
    at=limits+sprintf(limits,"%s<style>",SVG_OPEN);
    memset(at,' ',4096);
    strcpy(at+4096,"</style></svg>");
    assert(svg(limits));
    strcpy(at+4096," </style></svg>");
    assert(!svg(limits));
    puts("PASS SVG class styles: cascade, inheritance, local use, gradient, workspace reset and bounds");
}
static void svg_image_text(void)
{
    static const char label[]=SVG_OPEN
        "<g font-size='8' fill='red'><text x='2' y='8' font-family='serif'> I </text></g></svg>";
    assert(svg(label) && thumb.w==10 && thumb.h==10);
    uint32_t expected[100];
    memcpy(expected,thumb.pixels,sizeof(expected));
    unsigned ink=0;
    for(unsigned i=0;i<100;++i)ink+=expected[i]!=SVG_BG;
    assert(ink>8 && thumb.pixels[92]==SVG_BG);
    assert(svg(SVG_OPEN "<text x='2' y='8' style='font-size:8px;fill:red'>I</text></svg>") &&
           !memcmp(expected,thumb.pixels,sizeof(expected)));
    assert(svg(SVG_OPEN "<text x='2' y='8' font-size='8' fill='red' text-anchor='end'>I</text></svg>") &&
           memcmp(expected,thumb.pixels,sizeof(expected)));
    assert(svg(SVG_OPEN "<text y='8' font-size='8' letter-spacing='1'>&lt;/&gt;</text></svg>"));
    assert(svg(SVG_OPEN "<text y='8' font-size='8' transform='matrix(-1 0 0 1 10 0)'>&lt;/&gt;</text></svg>"));
    assert(!svg(SVG_OPEN "<text y='8'>&arbitrary;</text></svg>") && !thumb.w && !thumb.h);
    assert(!svg(SVG_OPEN "<text y='8'><tspan>A</tspan></text></svg>"));
    assert(!svg(SVG_OPEN "<text onload='x'>I</text></svg>"));
    assert(!svg(SVG_OPEN "<text font-family='url(font)'>I</text></svg>"));
    assert(!svg(SVG_OPEN "<text>ABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLMNOPQRSTUVWXYZABCDEFGHIJKLM</text></svg>"));
    assert(svg(SVG_OPEN "<path d='M2 2h6v6' fill='none' stroke='red' stroke-width='2'/></svg>"));
    assert(thumb.pixels[24]==0xffff0000u && thumb.pixels[58]==0xffff0000u && thumb.pixels[54]==SVG_BG);
    assert(svg(SVG_OPEN "<circle cx='5' cy='5' r='3' fill='blue' stroke='red' stroke-width='2'/></svg>"));
    assert(thumb.pixels[55]==0xff0000ffu && thumb.pixels[25]==0xffff0000u);
    puts("PASS SVG label glyphs, baseline, anchor, XML references, safe limits and solid outlines");
}
static int dump_image(const char *path,const char *out,int kind,int bench,TbImageFit fit,uint32_t bg,int reject,int stop)
{
    FILE *f=fopen(path,"rb");assert(f);
    size_t n=fread(data,1,sizeof(data),f);assert(feof(f));fclose(f);
    calls=0;
    int valid=tb_image_decode_fit(kind,data,n,bg,&thumb,fit,stop?cancel:NULL,NULL);
    if(reject || stop)return valid || thumb.w || thumb.h || (stop && calls!=4);
    if(!valid){fprintf(stderr,"Image rejected\n");return 1;}
    if(bench){
        enum {count=500};
        clock_t begin=clock();
        for(unsigned i=0;i<count;++i)assert(tb_image_decode_fit(kind,data,n,bg,&thumb,fit,NULL,NULL));
        clock_t end=clock();
        if(begin!=(clock_t)-1 && end>=begin)printf("%u decode-only repetitions: %.3f ms/image\n",count,(end-begin)*1000.0/(count*CLOCKS_PER_SEC));
    }
    f=fopen(out,"wb");assert(f);
    assert(fprintf(f,"P6\n%u %u\n255\n",thumb.w,thumb.h)>0);
    for(unsigned i=0;i<thumb.w*thumb.h;++i){uint32_t c=thumb.pixels[i];fputc((c>>16)&255,f);fputc((c>>8)&255,f);fputc(c&255,f);}
    assert(!fclose(f));printf("%u x %u\n",thumb.w,thumb.h);return 0;
}
int main(int argc,char **argv)
{
    if(argc>=3){
        TbImageFit fit={0};int bench=0,kind=TB_IMG_SVG,reject=0,stop=0;uint32_t bg=SVG_BG;
        for(int i=3;i<argc;++i){
            if(!strcmp(argv[i],"--bench"))bench=1;
            else if(!strcmp(argv[i],"--cover"))fit.mode=TB_IMAGE_FIT_COVER;
            else if(!strcmp(argv[i],"--contain"))fit.mode=TB_IMAGE_FIT_CONTAIN;
            else if(!strncmp(argv[i],"--position=",11)){
                unsigned x,y;char tail;
                if(sscanf(argv[i]+11,"%u,%u%c",&x,&y,&tail)!=2 ||
                   x>TB_IMAGE_POSITION_SCALE || y>TB_IMAGE_POSITION_SCALE)return 2;
                fit.position=(x+1)|((y+1)<<16);
            }
            else if(!strncmp(argv[i],"--position-code=",16)){
                unsigned code;char tail;
                if(strlen(argv[i]+16)!=8 || sscanf(argv[i]+16,"%8x%c",&code,&tail)!=1)return 2;
                fit.position=code;
            }
            else if(!strcmp(argv[i],"--gif"))kind=TB_IMG_GIF;
            else if(!strcmp(argv[i],"--png"))kind=TB_IMG_PNG;
            else if(!strcmp(argv[i],"--jpeg"))kind=TB_IMG_JPEG;
            else if(!strcmp(argv[i],"--reject"))reject=1;
            else if(!strcmp(argv[i],"--cancel"))stop=1;
            else if(!strncmp(argv[i],"--bg=",5)){
                unsigned rgb;char tail;
                if(strlen(argv[i]+5)!=6 || sscanf(argv[i]+5,"%6x%c",&rgb,&tail)!=1 || rgb>0xffffffu)return 2;
                bg=0xff000000u|rgb;
            }
            else if(sscanf(argv[i],"%ux%u",&fit.width,&fit.height)!=2)return 2;
        }
        return dump_image(argv[1],argv[2],kind,bench,fit,bg,reject,stop);
    }
    svg_tests();
    svg_circle_runs();
    svg_class_styles();
    svg_image_text();
    for (unsigned it=0;it<10000;++it) {
        unsigned w=it%98; const uint32_t *r=it%3?b:a;
        for (unsigned x=0;x<w;++x) { a[x]=random_pixel(); b[x]=random_pixel(); }
        out[0]=out[1+(w+1)/2]=0xfeedbeefu;
        tb_image_half_row(a,r,w,out+1);
        assert(out[0]==0xfeedbeefu && out[1+(w+1)/2]==0xfeedbeefu);
        for (unsigned x=0;x<w;x+=2) {
            unsigned y=x+1<w?x+1:x;
            assert(out[1+x/2]==mean4(a[x],a[y],r[x],r[y]));
        }
    }
    codec("demo/folio/sample/local-half.png",TB_IMG_PNG,608,240);
    codec("demo/folio/sample/local-large.jpg",TB_IMG_JPEG,320,240);
    contain_jpeg();
    natural_fit_jpeg();
    positioned_fill_jpeg();
    progressive_jpeg();
#ifdef _WIN32
    progressive_spill();
#endif
    /* Back and forth through the overlaid scratch, including cancellation. */
    svg_tests();
    codec("demo/folio/sample/local-half.png",TB_IMG_PNG,608,240);
    puts("PASS 10000 scalar/SWAR rows; both codecs: intrinsic/author fit, cancel, truncation, byte cap"); return 0;
}
