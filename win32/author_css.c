#include "author_css.h"
#include "../src/image.h"
#include <limits.h>
#include <string.h>

typedef struct {const char *p; size_t n;} Part;
enum { TAG, CLASS_KEY, ID_KEY, ATTR_KEY };
enum { ATTR_PRESENT, ATTR_EQUAL, ATTR_WORD, ATTR_DASH, ATTR_START, ATTR_END, ATTR_SUBSTRING };
enum { DESCENDANT, CHILD, ADJACENT, FOLLOWING };
enum { STEP_OPEN=1, STEP_ROOT=2 };
static unsigned lower(unsigned c){return c>='A' && c<='Z'?c+32:c;}
static int ws(char c){return c==' ' || c=='\t' || c=='\n' || c=='\r' || c=='\f';}
static Part trim(Part x){while(x.n && ws(*x.p)){++x.p;--x.n;}while(x.n && ws(x.p[x.n-1]))--x.n;return x;}
static int same(Part x,const char *s){if(x.n!=strlen(s))return 0;for(size_t i=0;i<x.n;++i)if(lower((unsigned char)x.p[i])!=(unsigned char)s[i])return 0;return 1;}
static int ident(char c){return (c>='A'&&c<='Z') || (c>='a'&&c<='z') || (c>='0'&&c<='9') || c=='-' || c=='_';}
/* Consume one CSS escape, including the whitespace that terminates a hex
 * escape. The caller decides whether the decoded byte is in its dialect. */
static const char *css_escape(const char *p,const char *end,unsigned *code)
{
    unsigned value=0,digits=0;
    for(;p<end && digits<6;++p,++digits){
        unsigned c=lower((unsigned char)*p);
        if(c>='0' && c<='9')c-='0';
        else if(c>='a' && c<='f')c=c-'a'+10;
        else break;
        value=(value<<4)|c;
    }
    if(!digits)value=(unsigned char)*p++;
    if(digits && p<end && ws(*p)){
        if(*p=='\r' && p+1<end && p[1]=='\n')++p;
        ++p;
    }
    if(code)*code=value;
    return p;
}
/* Replace comments with whitespace, never interpret comment markers in strings. */
size_t tb_css_clean(char *out,const char *p,size_t n){size_t j=0;char quote=0;for(size_t i=0;i<n;++i){char c=p[i];
    if(quote){out[j++]=c;if(c=='\\' && i+1<n){char escaped=p[++i];out[j++]=escaped;}else if(c==quote)quote=0;}
    else if(c=='\\' && i+1<n){out[j++]=c;char escaped=p[++i];out[j++]=escaped;}
    else if(c=='/' && i+1<n && p[i+1]=='*'){i+=2;while(i+1<n && !(p[i]=='*'&&p[i+1]=='/'))++i;if(i+1>=n)break;++i;out[j++]=' ';}
    else {out[j++]=c;if(c=='\'' || c=='"')quote=c;}}
    return j;}
/* Stop only at a top-level delimiter: unsupported at-rules, strings and
 * functions cannot leak declarations into the following supported rule. */
static const char *scan(const char *p,const char *e,const char *delims){size_t depth=0;char quote=0;for(;p<e;++p){char c=*p;
    if(c=='\\' && p+1<e){p=css_escape(p+1,e,NULL)-1;continue;}if(quote){if(c==quote)quote=0;continue;}
    if(c=='\''||c=='"'){quote=c;continue;}if(!depth && strchr(delims,c))break;
    if(c=='{'||c=='('||c=='[')++depth;else if(depth && (c=='}'||c==')'||c==']'))--depth;
}return p;}
static const struct {const char *name;unsigned argb;} named_colors[]={
#include "css_named_colors.inc"
};
static unsigned named_color(Part v){char key[21];
    if(!v.n || v.n>=sizeof(key))return 0;
    for(size_t i=0;i<v.n;++i){unsigned c=lower((unsigned char)v.p[i]);if(c<'a'||c>'z')return 0;key[i]=(char)c;}key[v.n]=0;
    size_t lo=0,hi=sizeof(named_colors)/sizeof(named_colors[0]);
    while(lo<hi){size_t mid=lo+(hi-lo)/2;int cmp=strcmp(key,named_colors[mid].name);
        if(!cmp)return named_colors[mid].argb;
        if(cmp<0)hi=mid;else lo=mid+1;}
    return 0;}
/* Absolute decimal OKLCh, with opaque alpha only. Convert during cascade,
 * never while repainting. Q20 leaves headroom in all signed products with
 * L <= 1 and C <= 1. Out-of-gamut linear channels are clipped independently. */
#define OK_BITS 20
#define OK_ONE (1<<OK_BITS)
#define OK_DEC INT64_C(1000000000)
#include "css_oklch.inc"

typedef struct { int64_t value; Part unit; } OkComponent;
static int ok_component(Part *input,OkComponent *out)
{
    const char *p=input->p,*e=p+input->n;
    unsigned whole=0,fraction=0,place=100000000;
    int negative=0,digits=0;
    if(p<e && (*p=='+' || *p=='-'))negative=*p++=='-';
    while(p<e && *p>='0' && *p<='9'){
        whole=whole*10u+(unsigned)(*p++-'0');
        if(whole>1000000)return 0;
        digits=1;
    }
    if(e-p>=2 && *p=='.' && p[1]>='0' && p[1]<='9'){
        ++p;
        do {
            unsigned d=(unsigned)(*p++-'0');
            if(!place && d)return 0;
            fraction+=d*place;place/=10;
        } while(p<e && *p>='0' && *p<='9');
        digits=1;
    }
    if(!digits)return 0;
    const char *unit=p;
    if(p<e && *p=='%')++p;
    else while(p<e && lower((unsigned char)*p)>='a' && lower((unsigned char)*p)<='z')++p;
    out->unit=(Part){unit,(size_t)(p-unit)};
    out->value=(whole*OK_DEC+fraction)*(negative?-1:1);
    *input=(Part){p,(size_t)(e-p)};
    return 1;
}

static int ok_angle(OkComponent h,int32_t *angle)
{
    int64_t turn=360*OK_DEC;
    if(same(h.unit,"turn"))turn=OK_DEC;
    else if(same(h.unit,"grad"))turn=400*OK_DEC;
    else if(same(h.unit,"rad"))turn=INT64_C(6283185307);
    else if(h.unit.n && !same(h.unit,"deg"))return 0;
    int64_t phase=h.value;
    if(phase<0 || phase>=turn)phase%=turn;
    if(phase<0)phase+=turn;
    /* Reduce in the original unit before the multiply (also handles negatives). */
    if(turn==400*OK_DEC)*angle=(int32_t)((phase*9*OK_ONE)/(10*OK_DEC));
    else if(turn==360*OK_DEC)*angle=(int32_t)((phase*OK_ONE)/OK_DEC);
    else *angle=(int32_t)((phase*(360*OK_ONE))/turn);
    return 1;
}

static int32_t ok_sin(int32_t angle)
{
    if(angle>=360*OK_ONE)angle-=360*OK_ONE;
    int negative=angle>=180*OK_ONE;
    if(negative)angle-=180*OK_ONE;
    if(angle>90*OK_ONE)angle=180*OK_ONE-angle;
    unsigned i=(unsigned)angle>>OK_BITS;
    int32_t value=(int32_t)ok_sine[i];
    if(i<90)value+=(int32_t)(((int64_t)(ok_sine[i+1]-ok_sine[i])*(angle&(OK_ONE-1)))>>OK_BITS);
    return negative?-value:value;
}

static int32_t ok_cube(int32_t x)
{
    int64_t square=((int64_t)x*x+(OK_ONE/2))>>OK_BITS;
    return (int32_t)((square*x+(OK_ONE/2))>>OK_BITS);
}

static unsigned ok_srgb(int64_t linear)
{
    if(linear<=0)return 0;
    if(linear>=OK_ONE)return 255;
    unsigned lo=0,hi=255;
    while(lo<hi){unsigned mid=(lo+hi)/2;
        if(linear>=ok_srgb_cut[mid])lo=mid+1;else hi=mid;
    }
    return lo;
}

static int starts_oklch(Part value)
{
    return value.n>=6 && value.p[5]=='(' && same((Part){value.p,6},"oklch(");
}

static unsigned oklch_color(Part v)
{
    if(v.n<7 || v.p[v.n-1]!=')')return 0;
    Part input=trim((Part){v.p+6,v.n-7});
    OkComponent l,c,h,alpha;
    if(!ok_component(&input,&l) || !input.n || !ws(*input.p))return 0;
    input=trim(input);
    if(!ok_component(&input,&c) || !input.n || !ws(*input.p))return 0;
    input=trim(input);
    if(!ok_component(&input,&h))return 0;
    input=trim(input);
    if(input.n){
        if(*input.p!='/')return 0;
        input=trim((Part){input.p+1,input.n-1});
        if(!ok_component(&input,&alpha) || input.n ||
           (alpha.unit.n?(!same(alpha.unit,"%") || alpha.value!=100*OK_DEC):alpha.value!=OK_DEC))return 0;
    }
    if(l.unit.n){if(!same(l.unit,"%"))return 0;l.value/=100;}
    if(c.unit.n){if(!same(c.unit,"%"))return 0;c.value/=250;}
    int32_t angle;
    if(c.value>OK_DEC || !ok_angle(h,&angle))return 0;
    int32_t light=l.value<=0?0:l.value>=OK_DEC?OK_ONE:(int32_t)((l.value*OK_ONE+(OK_DEC/2))/OK_DEC);
    int32_t chroma=c.value<=0?0:(int32_t)((c.value*OK_ONE+(OK_DEC/2))/OK_DEC);
    if(!chroma){unsigned gray=ok_srgb(ok_cube(light));return 0xff000000u|gray*0x010101u;}
    int32_t a=(int32_t)(((int64_t)chroma*ok_sin(angle+90*OK_ONE))>>OK_BITS);
    int32_t b=(int32_t)(((int64_t)chroma*ok_sin(angle))>>OK_BITS);
    /* OKLab to LMS, then cubic LMS to linear sRGB; coefficients rounded to Q20. */
    int32_t x=ok_cube(light+(int32_t)((INT64_C(415590)*a+INT64_C(226287)*b+(OK_ONE/2))>>OK_BITS));
    int32_t y=ok_cube(light+(int32_t)((-INT64_C(110689)*a-INT64_C(66956)*b+(OK_ONE/2))>>OK_BITS));
    int32_t z=ok_cube(light+(int32_t)((-INT64_C(93831)*a-INT64_C(1354221)*b+(OK_ONE/2))>>OK_BITS));
    unsigned red=ok_srgb((INT64_C(4274773)*x-INT64_C(3468387)*y+INT64_C(242190)*z+(OK_ONE/2))>>OK_BITS);
    unsigned green=ok_srgb((-INT64_C(1330054)*x+INT64_C(2736529)*y-INT64_C(357899)*z+(OK_ONE/2))>>OK_BITS);
    unsigned blue=ok_srgb((-INT64_C(4400)*x-INT64_C(737588)*y+INT64_C(1790564)*z+(OK_ONE/2))>>OK_BITS);
    return 0xff000000u|(red<<16)|(green<<8)|blue;
}


static unsigned color(Part v)
{
    unsigned c=0;
    if(!v.n || v.p[0]!='#')
        return v.n && lower((unsigned char)*v.p)=='o' && starts_oklch(v)?oklch_color(v):named_color(v);
    if(v.n!=4 && v.n!=7)return 0;
    for(size_t i=1;i<v.n;++i){unsigned a=lower((unsigned char)v.p[i]);if(a>='a'&&a<='f')a=a-'a'+10;else if(a>='0'&&a<='9')a-='0';else return 0;
        c=v.n==4?(c<<8)+17*a:(c<<4)+a;}return 0xff000000u|c;}
static unsigned length(Part v,int percent,int automatic)
{
    if(automatic && same(v,"auto"))return TB_CSS_AUTO;
    size_t i=0;unsigned n=0;
    while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){n=n*10u+(unsigned)(v.p[i++]-'0');if(n>4096)return 0;}
    if(!i)return 0;
    Part unit={v.p+i,v.n-i};
    if(same(unit,"px") || (!unit.n && !n))return n+1;
    return percent && n<=100 && same(unit,"%")?TB_CSS_PERCENT+n:0;
}
#define GRID_FR 24576u
/* Ordinary templates always occupy both halves; automatic repeats have only
 * a low half, with a biased absolute minimum and a mode in spare bits. */
#define GRID_AUTO_FILL 0x2000u
#define GRID_AUTO_FIT 0x4000u
#define GRID_AUTO_MIN_MASK 0x1fffu
/* Only infer an empty clip from explicit integral edges. Values with an
 * unknown reference box or an unsupported shape keep the readable fallback. */
enum { CLIP_AUTO, CLIP_PIXELS, CLIP_PERCENT };
typedef struct { int number,unit; } ClipEdge;

static int clip_edge(Part token,int path,int inset,ClipEdge *edge)
{
    if(!inset && same(token,"auto")){
        *edge=(ClipEdge){0,CLIP_AUTO};
        return 1;
    }
    int negative=token.n && token.p[0]=='-';
    if(negative || (token.n && token.p[0]=='+')){++token.p;--token.n;}
    unsigned size=length(token,path,0);
    if(!size)return 0;
    int percent=size>=TB_CSS_PERCENT;
    int number=(int)size-(percent?(int)TB_CSS_PERCENT:1);
    *edge=(ClipEdge){negative?-number:number,percent?CLIP_PERCENT:CLIP_PIXELS};
    return 1;
}

static int clip_axis_empty(ClipEdge start,ClipEdge end)
{
    return start.unit && end.unit &&
           (start.unit==end.unit || (!start.number && !end.number)) && end.number<=start.number;
}

static int clip_insets_empty(ClipEdge start,ClipEdge end)
{
    return (start.unit==CLIP_PERCENT || !start.number) &&
           (end.unit==CLIP_PERCENT || !end.number) && start.number+end.number>=100;
}

static int clip_geometry_box(Part value)
{
    return same(value,"margin-box") || same(value,"border-box") ||
           same(value,"padding-box") || same(value,"content-box") ||
           same(value,"fill-box") || same(value,"stroke-box") || same(value,"view-box");
}

static int clip_radius(Part value)
{
    ClipEdge radius;
    return same(value,"closest-side") || same(value,"farthest-side") ||
           (clip_edge(value,1,1,&radius) && radius.number>=0);
}

static unsigned clip_round_shape(Part name,Part arguments)
{
    if(!arguments.n)return CSS_NORMAL;
    const char *end=arguments.p+arguments.n;
    const char *split=scan(arguments.p,end," \t\r\n\f");
    if(!clip_radius((Part){arguments.p,(size_t)(split-arguments.p)}))return 0;
    if(same(name,"circle"))return split==end?CSS_NORMAL:0;
    return clip_radius(trim((Part){split,(size_t)(end-split)}))?CSS_NORMAL:0;
}

static unsigned clip_value(Part value,int path)
{
    if(same(value,path?"none":"auto") || same(value,"initial") || same(value,"unset"))return CSS_NORMAL;
    if(path && clip_geometry_box(value))return CSS_NORMAL;
    const char *open=memchr(value.p,'(',value.n);
    if(!open)return 0;
    Part name={value.p,(size_t)(open-value.p)};
    const char *end=value.p+value.n;
    const char *close=scan(open+1,end,")");
    if(close==end)return 0;
    if(path){
        int box=0;
        const char *split=scan(name.p,open," \t\r\n\f");
        if(split!=open){
            if(!clip_geometry_box((Part){name.p,(size_t)(split-name.p)}))return 0;
            name=(Part){split,(size_t)(open-split)};
            while(name.n && ws(*name.p)){++name.p;--name.n;}
            box=1;
        }
        if(close+1!=end && (box ||
           !clip_geometry_box(trim((Part){close+1,(size_t)(end-close-1)}))))return 0;
    }else if(close+1!=end)return 0;
    Part rest=trim((Part){open+1,(size_t)(close-open-1)});
    if(path && (same(name,"circle") || same(name,"ellipse")))return clip_round_shape(name,rest);
    int inset=path && same(name,"inset");
    if(!inset && !same(name,"rect"))return 0;
    ClipEdge edge[4];
    unsigned count=0;
    int comma=!path && memchr(rest.p,',',rest.n)!=NULL;
    while(rest.n && count<4){
        size_t n=0;
        while(n<rest.n && !(comma?rest.p[n]==',':ws(rest.p[n])))++n;
        if(!clip_edge(trim((Part){rest.p,n}),path,inset,edge+count))return 0;
        ++count;
        if(n==rest.n){rest.n=0;break;}
        rest=trim((Part){rest.p+n+comma,rest.n-n-comma});
        if(comma && !rest.n)return 0;
    }
    if(rest.n || !count || (!inset && count!=4))return 0;
    if(!inset)return clip_axis_empty(edge[0],edge[2]) || clip_axis_empty(edge[3],edge[1])?CSS_NONE:CSS_NORMAL;
    if(count<4)edge[3]=edge[count>1?1:0];
    if(count<3)edge[2]=edge[0];
    if(count==1)edge[1]=edge[0];
    return clip_insets_empty(edge[0],edge[2]) || clip_insets_empty(edge[3],edge[1])?CSS_NONE:CSS_NORMAL;
}

/* Page-local size expressions are owned by the serial article worker. Boxes
 * keep a 16-bit reference until their containing width is known. */
#define CSS_MATH_TAG 32768u
#define GRID_MATH_FONT_TAG 49152u
#define CSS_MATH_FONT_TAG 0x20000000u
#define CSS_MATH_NODES 2048u
#define CSS_MATH_ONE 65536
#define CSS_MATH_LIMIT (4096*CSS_MATH_ONE)
enum { MATH_PX, MATH_PERCENT, MATH_EM, MATH_REM, MATH_NUMBER,
       MATH_ADD, MATH_SUB, MATH_MIN, MATH_MAX, MATH_MUL, MATH_DIV };
enum { MATH_NEEDS_WIDTH=1, MATH_NEEDS_FONT=2 };
typedef struct {
    int32_t value;
    unsigned short left,right,next;
    unsigned char op,needs;
} MathNode;
typedef char MathNodeSize[(sizeof(MathNode)==12)?1:-1];
static MathNode math_nodes[CSS_MATH_NODES];
static unsigned short math_heads[256];
static unsigned math_count,math_viewport;

/* One article worker owns this arena. Both rule compilation and deferred
 * declarations intern exact names and templates in the same navigation. */
#define GRID_NAMES 64u
#define GRID_MAPS 32u
#define GRID_MAP_NAMES 12u
#define GRID_TEMPLATE_TAG 0xf1000000u
#define GRID_TEMPLATE_MASK 0xffffff00u
#define GRID_NAMED_REFERENCE 0x1000u
#define GRID_NAMED_REVERSE 0x0800u
#define GRID_NAMED_ID_MASK 0x7fu
#define GRID_NAMED_SHIFT 7u

typedef struct { unsigned char name,lines; } GridLineName;
typedef struct {
    unsigned tracks;
    unsigned char count,used;
    GridLineName names[GRID_MAP_NAMES];
} GridLineMap;
static char grid_names[GRID_NAMES][32];
static GridLineMap grid_maps[GRID_MAPS];
#define GRID_AREA_MAPS 32u
#define GRID_AREA_UNSUPPORTED 255u
#define GRID_AREA_CELLS 9u
/* Each coordinate packs a one-based row and column line into two nibbles. */
typedef struct { unsigned char name,start,end; } GridArea;
typedef struct { unsigned char rows,cols,used; GridArea area[GRID_AREA_CELLS]; } GridAreaMap;
static GridAreaMap grid_areas[GRID_AREA_MAPS];
static unsigned grid_name_count,grid_map_count,grid_area_count;
/* The regular two-axis code always has a nonzero high half. Small numbers
 * instead index these navigation-local, deduplicated affine positions. */
#define OBJECT_POSITIONS 64u
static struct { uint32_t axes,offset; } object_positions[OBJECT_POSITIONS];
static unsigned object_position_count;

void tb_css_reset_math(unsigned viewport)
{
    math_count=grid_name_count=grid_map_count=grid_area_count=object_position_count=0;
    math_viewport=viewport>4096?4096:viewport;
    memset(math_heads,0,sizeof(math_heads));
}

static unsigned math_node(unsigned op,int32_t value,unsigned left,unsigned right)
{
    unsigned bucket=((unsigned)value ^ ((unsigned)value>>16) ^ (left*31u) ^ (right*37u) ^ op)&255u;
    for(unsigned id=math_heads[bucket];id;id=math_nodes[id-1].next){
        const MathNode *node=&math_nodes[id-1];
        if(node->op==op && node->value==value && node->left==left && node->right==right)return id;
    }
    if(math_count==CSS_MATH_NODES)return 0;
    unsigned needs=op==MATH_PERCENT?MATH_NEEDS_WIDTH:
        op==MATH_EM || op==MATH_REM?MATH_NEEDS_FONT:
        left?math_nodes[left-1].needs|math_nodes[right-1].needs:0;
    math_nodes[math_count++]=(MathNode){value,(unsigned short)left,(unsigned short)right,
        math_heads[bucket],(unsigned char)op,(unsigned char)needs};
    math_heads[bucket]=(unsigned short)math_count;
    return math_count;
}

static int64_t math_combine(unsigned op,int64_t left,int64_t right)
{
    if(left==INT64_MIN || right==INT64_MIN)return INT64_MIN;
    switch(op){
    case MATH_ADD:return left+right;
    case MATH_SUB:return left-right;
    case MATH_MIN:return left<right?left:right;
    case MATH_MUL:case MATH_DIV:{
        /* Restrict scaled operands and results to signed 16.16 so a
         * chain of products cannot overflow the integer intermediate. */
        if(left<INT32_MIN || left>INT32_MAX || right<INT32_MIN || right>INT32_MAX ||
           (op==MATH_DIV && !right))return INT64_MIN;
        int64_t scaled=op==MATH_MUL?left*right/CSS_MATH_ONE:left*CSS_MATH_ONE/right;
        return scaled>=INT32_MIN && scaled<=INT32_MAX?scaled:INT64_MIN;
    }
    default:return left>right?left:right;
    }
}

static unsigned math_binary(unsigned op,unsigned left,unsigned right)
{
    if(!left || !right)return 0;
    const MathNode *a=&math_nodes[left-1],*b=&math_nodes[right-1];
    int an=a->op==MATH_NUMBER,bn=b->op==MATH_NUMBER;
    if(op==MATH_MUL){
        if(!an && !bn)return 0;
        if(!bn){unsigned swap=left;left=right;right=swap;a=b;b=&math_nodes[right-1];an=0;bn=1;}
    }else if(op==MATH_DIV){
        if(!bn || !b->value)return 0;
    }else if(an!=bn)return 0;
    if((an || a->op==MATH_PX) && (bn || b->op==MATH_PX)){
        int64_t value=math_combine(op,a->value,b->value);
        if(value>=INT32_MIN && value<=INT32_MAX)
            return math_node(an && bn?MATH_NUMBER:MATH_PX,(int32_t)value,0,0);
        if(an || bn)return 0;
    }
    return math_node(op,0,left,right);
}

static int64_t math_font_value(const MathNode *node,unsigned computed,unsigned root)
{
    unsigned basis=node->op==MATH_EM?computed:root;
    return (int64_t)node->value*basis/CSS_MATH_ONE;
}

static int64_t math_evaluate(unsigned id,int basis,unsigned computed,unsigned root)
{
    const MathNode *node=&math_nodes[id-1];
    if(node->op==MATH_PX || node->op==MATH_NUMBER)return node->value;
    if(node->op==MATH_PERCENT)return (int64_t)node->value*basis/100;
    if(node->op==MATH_EM || node->op==MATH_REM)return math_font_value(node,computed,root);
    return math_combine(node->op,math_evaluate(node->left,basis,computed,root),
        math_evaluate(node->right,basis,computed,root));
}

static int math_pixels(int64_t value)
{
    if(value<=0)return 0;
    return value>=CSS_MATH_LIMIT?4096:(int)(value>>16);
}

static unsigned math_absolute(int64_t value)
{
    return value==INT64_MIN?0:(unsigned)math_pixels(value)+1;
}

/* Signed 16.16 literals with typed products, sums and comparison functions. */
typedef struct {const char *p,*end; unsigned parts; int allow_percent;} MathInput;

static void math_space(MathInput *input)
{
    while(input->p<input->end && ws(*input->p))++input->p;
}

static int math_take(MathInput *input,char token)
{
    math_space(input);
    if(input->p==input->end || *input->p!=token)return 0;
    ++input->p;
    return 1;
}

static unsigned math_sum(MathInput *input,unsigned depth);

static unsigned math_dimension(MathInput *input)
{
    const char *p=input->p,*end=input->end;
    int negative=0;
    unsigned whole=0,frac=0,scale=1,digits=0;
    if(p<end && (*p=='+' || *p=='-'))negative=*p++=='-';
    while(p<end && *p>='0' && *p<='9'){
        whole=whole*10u+(unsigned)(*p++-'0');
        if(whole>4096)return 0;
        digits=1;
    }
    if(p<end && *p=='.'){
        ++p;
        if(p==end || *p<'0' || *p>'9')return 0;
        do{
            if(scale<10000){frac=frac*10u+(unsigned)(*p-'0');scale*=10u;}
            ++p;
            digits=1;
        }while(p<end && *p>='0' && *p<='9');
    }
    if(!digits)return 0;
    const char *unit=p;
    if(p<end && *p=='%')++p;
    else while(p<end && lower((unsigned char)*p)>='a' && lower((unsigned char)*p)<='z')++p;
    Part suffix={unit,(size_t)(p-unit)};
    int32_t value=(int32_t)(whole*CSS_MATH_ONE+((frac<<16)+scale/2u)/scale);
    if(negative)value=-value;
    unsigned op=MATH_PX;
    if(same(suffix,"vw")){
        int64_t fixed=(int64_t)value*math_viewport/100;
        if(fixed<INT32_MIN || fixed>INT32_MAX)return 0;
        value=(int32_t)fixed;
    }else if(same(suffix,"%") && input->allow_percent){
        op=MATH_PERCENT;
    }else if(!suffix.n)op=MATH_NUMBER;
    else if(same(suffix,"em"))op=MATH_EM;
    else if(same(suffix,"rem"))op=MATH_REM;
    else if(!same(suffix,"px"))return 0;
    input->p=p;
    return math_node(op,value,0,0);
}

static unsigned math_term(MathInput *input,unsigned depth)
{
    math_space(input);
    if(input->p==input->end || input->parts++==32 || depth==8)return 0;
    const char *start=input->p,*open=start;
    while(open<input->end && lower((unsigned char)*open)>='a' && lower((unsigned char)*open)<='z')++open;
    if(open==input->end || *open!='(')return math_dimension(input);
    Part function={start,(size_t)(open-start)};
    int calc=!function.n || same(function,"calc");
    int clamp=same(function,"clamp");
    int minimum=same(function,"min");
    if(!calc && !clamp && !minimum && !same(function,"max"))return 0;
    input->p=open+1;
    unsigned first=math_sum(input,depth+1);
    if(!first)return 0;
    if(calc)return math_take(input,')')?first:0;
    if(clamp){
        if(!math_take(input,','))return 0;
        unsigned ideal=math_sum(input,depth+1);
        if(!ideal || !math_take(input,','))return 0;
        unsigned maximum=math_sum(input,depth+1);
        if(!maximum || !math_take(input,')'))return 0;
        return math_binary(MATH_MAX,first,math_binary(MATH_MIN,ideal,maximum));
    }
    while(math_take(input,',')){
        first=math_binary(minimum?MATH_MIN:MATH_MAX,first,math_sum(input,depth+1));
        if(!first)return 0;
    }
    return math_take(input,')')?first:0;
}

static unsigned math_product(MathInput *input,unsigned depth)
{
    unsigned result=math_term(input,depth);
    while(result){
        const char *after=input->p;
        math_space(input);
        if(input->p==input->end || (*input->p!='*' && *input->p!='/')){
            input->p=after;
            break;
        }
        char op=*input->p++;
        result=math_binary(op=='*'?MATH_MUL:MATH_DIV,result,math_term(input,depth));
    }
    return result;
}

static unsigned math_sum(MathInput *input,unsigned depth)
{
    unsigned result=math_product(input,depth);
    while(result){
        const char *after=input->p;
        math_space(input);
        if(input->p==input->end || (*input->p!='+' && *input->p!='-'))break;
        char op=*input->p++;
        if(after==input->p-1 || input->p==input->end || !ws(*input->p))return 0;
        result=math_binary(op=='+'?MATH_ADD:MATH_SUB,result,math_product(input,depth));
    }
    return result;
}

static int math_function(Part value)
{
    if(value.n<5 || value.p[value.n-1]!=')')return 0;
    return (value.n>5 && same((Part){value.p,5},"calc(")) ||
        same((Part){value.p,4},"min(") || same((Part){value.p,4},"max(") ||
        (value.n>6 && same((Part){value.p,6},"clamp("));
}

static unsigned math_length(unsigned id)
{
    if(!id || math_nodes[id-1].op==MATH_NUMBER)return 0;
    unsigned needs=math_nodes[id-1].needs;
    if(needs&MATH_NEEDS_FONT)return CSS_MATH_FONT_TAG|id;
    if(needs&MATH_NEEDS_WIDTH)return CSS_MATH_TAG+id;
    return math_absolute(math_evaluate(id,0,0,0));
}

static unsigned geometry_length(Part value,int allow_percent,int automatic)
{
    unsigned simple=length(value,allow_percent,automatic);
    if(simple || value.n>127 || !math_function(value))return simple;
    MathInput input={value.p,value.p+value.n,0,allow_percent};
    unsigned id=math_term(&input,0);
    return input.p==input.end?math_length(id):0;
}

static unsigned grid_fraction(Part v)
{
    unsigned n=0;size_t i=0;
    while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){
        n=n*10u+(unsigned)(v.p[i++]-'0');if(n>16)return 0;}
    return n && same((Part){v.p+i,v.n-i},"fr")?GRID_FR+n:0;
}
static unsigned grid_track(Part v)
{
    unsigned track=geometry_length(v,1,0);
    if(track)return track&CSS_MATH_FONT_TAG?GRID_MATH_FONT_TAG|(track&~CSS_MATH_FONT_TAG):track;
    if(v.n>=3 && v.n<=127 && same((Part){v.p+v.n-2,2},"em")){
        MathInput input={v.p,v.p+v.n,0,0};
        unsigned id=math_dimension(&input);
        if(id && input.p==input.end && math_nodes[id-1].value>=0)return GRID_MATH_FONT_TAG|id;
    }
    if(v.n>9 && same((Part){v.p,7},"minmax(") && v.p[v.n-1]==')'){
        Part inner={v.p+7,v.n-8};const char *comma=memchr(inner.p,',',inner.n);
        if(!comma || length(trim((Part){inner.p,(size_t)(comma-inner.p)}),0,0)!=1)return 0;
        return grid_fraction(trim((Part){comma+1,(size_t)(inner.p+inner.n-comma-1)}));
    }
    return grid_fraction(v);
}
static unsigned fixed_column(Part v)
{
    unsigned px=length(v,0,0);
    return px>=33 && px<=TB_CSS_GRID_TRIPLE_PX+1?px-1:0;
}
static unsigned fixed_columns(unsigned a,unsigned b,unsigned c)
{
    return a && b && c?TB_CSS_GRID_TRIPLE|(a<<18)|(b<<9)|c:TB_CSS_GRID_UNSUPPORTED;
}
static unsigned grid_named_template(Part value,int rows);

static unsigned grid_auto_columns(Part value)
{
    if(same(value,"auto") || same(value,"initial") || same(value,"unset"))return 1;
    unsigned pixels=length(value,0,0);
    return pixels>1?pixels:TB_CSS_AUTO;
}
static int grid_repeat_args(Part value,Part *count,Part *track)
{
    if(value.n<=8 || !same((Part){value.p,7},"repeat(") || value.p[value.n-1]!=')')return 0;
    const char *comma=memchr(value.p+7,',',value.n-8);
    if(!comma)return 0;
    *count=trim((Part){value.p+7,(size_t)(comma-value.p-7)});
    *track=trim((Part){comma+1,(size_t)(value.p+value.n-comma-2)});
    return 1;
}

static unsigned grid_repeat_minimum(Part value)
{
    if(value.n<=9 || !same((Part){value.p,7},"minmax(") || value.p[value.n-1]!=')')return 0;
    Part inner={value.p+7,value.n-8};
    const char *split=memchr(inner.p,',',inner.n);
    if(!split || grid_fraction(trim((Part){split+1,(size_t)(inner.p+inner.n-split-1)}))!=GRID_FR+1)
        return 0;
    return length(trim((Part){inner.p,(size_t)(split-inner.p)}),0,0);
}

static unsigned grid_tracks(Part v)
{
    if(memchr(v.p,'[',v.n))return grid_named_template(v,0);
    const char *end = v.p + v.n;
    Part count,value;
    /* The supported pair has a single capped intrinsic column and 1fr.
     * Consume the balanced function as a whole, including inner whitespace. */
    int right=v.n>4 && same((Part){v.p,3},"1fr") && ws(v.p[3]);
    Part fit=right?trim((Part){v.p+4,v.n-4}):v;
    if(fit.n>13 && same((Part){fit.p,12},"fit-content(")){
        const char *close=memchr(fit.p+12,')',fit.n-12);
        if(!close)return TB_CSS_GRID_UNSUPPORTED;
        unsigned px=length(trim((Part){fit.p+12,(size_t)(close-fit.p-12)}),0,0);
        Part rest=trim((Part){close+1,(size_t)(fit.p+fit.n-close-1)});
        if(px>1 && px<=TB_CSS_GRID_PX_MASK+1u &&
           (right?!rest.n:close+1<end && ws(close[1]) && same(rest,"1fr")))
            return TB_CSS_GRID_FIT|(right?TB_CSS_GRID_FIT_RIGHT:0)|(px-1u);
        return TB_CSS_GRID_UNSUPPORTED;
    }
    if(grid_repeat_args(v,&count,&value)){
        if(same(count,"2")){
            unsigned track=grid_track(value);
            return track?(track<<16)|track:TB_CSS_GRID_UNSUPPORTED;
        }
        if(same(count,"3")){
            unsigned px=fixed_column(value);
            return fixed_columns(px,px,px);
        }
        unsigned mode=same(count,"auto-fill")?GRID_AUTO_FILL:same(count,"auto-fit")?GRID_AUTO_FIT:0;
        if(mode){
            unsigned px=length(value,0,0);
            if(px>=33 && px<=TB_CSS_GRID_PX_MASK+1u){
                unsigned fit=mode==GRID_AUTO_FIT?TB_CSS_GRID_FIXED_REPEAT_FIT:0;
                return TB_CSS_GRID_FIXED_REPEAT|fit|(px-1u);
            }
        }
        if(!mode)return TB_CSS_GRID_UNSUPPORTED;
        unsigned minimum=grid_repeat_minimum(value);
        return minimum?mode|minimum:TB_CSS_GRID_UNSUPPORTED;
    }
    const char *split = scan(v.p, end, " \t\r\n\f");
    if(split==end){
        unsigned px=length(v,0,0);
        if(px>1 && px<=TB_CSS_GRID_PX_MASK+1u)return TB_CSS_GRID_PX_COLUMN|(px-1u);
    }
    Part tail=trim((Part){split,(size_t)(end-split)});
    const char *third=scan(tail.p,tail.p+tail.n," \t\r\n\f");
    if(third<tail.p+tail.n){
        Part words[3]={{v.p,(size_t)(split-v.p)},{tail.p,(size_t)(third-tail.p)},
                      trim((Part){third,(size_t)(end-third)})};
        unsigned sizes[3],automatic=0;
        for(unsigned i=0;i<3;++i){
            sizes[i]=fixed_column(words[i]);
            if(!sizes[i] && (!same(words[i],"auto") || ++automatic>1))return TB_CSS_GRID_UNSUPPORTED;
        }
        return TB_CSS_GRID_TRIPLE|(sizes[0]<<18)|(sizes[1]<<9)|sizes[2];
    }
    unsigned first = grid_track((Part){v.p, (size_t)(split - v.p)});
    unsigned second = grid_track(tail);
    return first && second ? (first << 16) | second : TB_CSS_GRID_UNSUPPORTED;
}
#define LEGACY_PADDING_EM_MAX 3200u
static unsigned legacy_padding_length(Part v)
{
    unsigned px=length(v,1,0),n=0,scale=10,digits=0;
    size_t i=0;
    if(px)return px;
    while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){
        n=n*10u+(unsigned)(v.p[i++]-'0');++digits;
        if(n>32)return 0;
    }
    n*=100;
    if(i<v.n && v.p[i]=='.'){
        ++i;if(i==v.n || v.p[i]<'0' || v.p[i]>'9')return 0;
        while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){
            n+=(unsigned)(v.p[i++]-'0')*scale;scale/=10;++digits;
        }
    }
    Part unit={v.p+i,v.n-i};
    if(!digits || n>LEGACY_PADDING_EM_MAX)return 0;
    /* The article worker has no selected author font. Use the CSS fallback
     * x-height of 0.5em for horizontal padding. */
    if(same(unit,"ex"))return TB_CSS_EM+(n+1)/2;
    return same(unit,"em")?TB_CSS_EM+n:0;
}
/* Font declarations use a 16.16 magnitude and two bits for the unit.
 * Bias the magnitude by one to preserve a valid zero in the cascade. */
#define FONT_RELATIVE 0x40000000u
#define FONT_ROOT 0x80000000u
#define FONT_VALUE 0x3fffffffu
#define FONT_LIMIT (4096u<<16)
static unsigned font_size(Part v)
{
    size_t i=0;
    unsigned whole=0,fraction=0,divisor=1,digits=0,nonzero_fraction=0;
    while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){
        whole=whole*10u+(unsigned)(v.p[i++]-'0');
        if(whole>4096)return 0;
        digits=1;
    }
    if(i<v.n && v.p[i]=='.'){
        ++i;
        if(i==v.n || v.p[i]<'0' || v.p[i]>'9')return 0;
        do {
            unsigned digit=(unsigned)(v.p[i]-'0');
            nonzero_fraction|=digit;
            if(divisor<10000u){fraction=fraction*10u+digit;divisor*=10u;}
            digits=1;
            ++i;
        }while(i<v.n && v.p[i]>='0' && v.p[i]<='9');
    }
    if(!digits)return 0;
    unsigned magnitude=(whole<<16)+((fraction<<16)+divisor/2u)/divisor;
    if(magnitude>FONT_LIMIT)return 0;
    Part unit={v.p+i,v.n-i};
    if(same(unit,"px") || (!unit.n && !whole && !nonzero_fraction))return magnitude+1;
    if(same(unit,"em"))return FONT_RELATIVE|(magnitude+1);
    if(same(unit,"rem"))return FONT_ROOT|(magnitude+1);
    if(same(unit,"%"))return FONT_RELATIVE|((magnitude+50u)/100u+1u);
    return 0;
}
unsigned tb_css_font_size(unsigned value,unsigned inherited,unsigned root)
{
    unsigned magnitude=(value&FONT_VALUE)-1;
    if(!(value&(FONT_RELATIVE|FONT_ROOT)))return magnitude;
    unsigned basis=value&FONT_ROOT?root:inherited;
    uint64_t scaled=((uint64_t)basis*magnitude+32768u)>>16;
    return scaled>FONT_LIMIT?FONT_LIMIT:(unsigned)scaled;
}
unsigned tb_css_reader_font(unsigned computed)
{
    unsigned pixels=(computed+32768u)>>16;
    if(pixels<TB_READER_FONT_MIN)return TB_READER_FONT_MIN;
    if(pixels>TB_READER_FONT_MAX)return TB_READER_FONT_MAX;
    return pixels;
}
/* Reuse the font parser's 16.16 tags only in declarations. Materialize
 * these lengths before they can reach the 16-bit box or image records. */
static unsigned sized_length(Part value,int allow_percent,int automatic)
{
    if(value.n>=3 && value.n<=127 && same((Part){value.p+value.n-2,2},"em"))return font_size(value);
    return geometry_length(value,allow_percent,automatic);
}

static unsigned padding_length(Part value)
{
    unsigned legacy=legacy_padding_length(value);
    return legacy?legacy:sized_length(value,1,0);
}

/* Resolve font leaves once per computed box. Only expressions that still
 * depend on the containing width survive into the layout records. */
static unsigned math_resolve_font(unsigned id,unsigned computed,unsigned root)
{
    const MathNode *node=&math_nodes[id-1];
    if(!(node->needs&MATH_NEEDS_FONT))return id;
    if(node->op==MATH_EM || node->op==MATH_REM){
        int64_t value=math_font_value(node,computed,root);
        return value>=INT32_MIN && value<=INT32_MAX?math_node(MATH_PX,(int32_t)value,0,0):0;
    }
    unsigned left=math_resolve_font(node->left,computed,root);
    if(!left)return 0;
    return math_binary(node->op,left,math_resolve_font(node->right,computed,root));
}

static unsigned math_inline_font(unsigned id,unsigned computed,unsigned root)
{
    return math_nodes[id-1].needs&MATH_NEEDS_WIDTH?
        math_length(math_resolve_font(id,computed,root)):
        math_absolute(math_evaluate(id,0,computed,root));
}

static unsigned resolve_grid_track(unsigned value,unsigned computed,unsigned root)
{
    return value>GRID_MATH_FONT_TAG?math_inline_font(value-GRID_MATH_FONT_TAG,computed,root):value;
}

void tb_css_resolve_dimensions(TbDecl *style,unsigned computed,unsigned root)
{
    static const unsigned char props[]={CSS_WIDTH,CSS_HEIGHT,CSS_MAX_WIDTH,CSS_MIN_WIDTH,CSS_FLEX_BASIS,CSS_GAP,CSS_ROW_GAP,
        CSS_PL,CSS_PR,CSS_PT,CSS_PB};
    for(unsigned i=0;i<sizeof(props);++i){
        unsigned *v=style->value+props[i];
        if(*v&CSS_MATH_FONT_TAG){
            *v=math_inline_font(*v&~CSS_MATH_FONT_TAG,computed,root);
            if(!*v && (props[i]==CSS_GAP || props[i]==CSS_ROW_GAP))*v=TB_CSS_AUTO;
        }else if(*v&(FONT_RELATIVE|FONT_ROOT))
            *v=1u+((tb_css_font_size(*v,computed,root)+32768u)>>16);
    }
    unsigned tracks=style->value[CSS_GRID_TRACKS];
    if((tracks>>16) && tracks!=TB_CSS_GRID_UNSUPPORTED && (tracks&TB_CSS_GRID_TRIPLE_MASK)!=TB_CSS_GRID_TRIPLE &&
       (tracks&GRID_TEMPLATE_MASK)!=GRID_TEMPLATE_TAG && (tracks&TB_CSS_GRID_FIT_MASK)!=TB_CSS_GRID_FIT){
        unsigned a=resolve_grid_track(tracks>>16,computed,root),b=resolve_grid_track(tracks&65535u,computed,root);
        style->value[CSS_GRID_TRACKS]=a && b?(a<<16)|b:TB_CSS_GRID_UNSUPPORTED;
    }
}

static unsigned font_weight(Part v)
{
    if(same(v,"normal"))return CSS_NORMAL;
    if(same(v,"bold"))return CSS_BOLD;
    unsigned weight=0;
    for(size_t i=0;i<v.n;++i){
        if(v.p[i]<'0' || v.p[i]>'9')return 0;
        weight=weight*10u+(unsigned)(v.p[i]-'0');
        if(weight>1000)return 0;
    }
    return !weight?0:weight>=600?CSS_BOLD:CSS_NORMAL;
}
/* Static reading needs zero versus visible, not alpha compositing. */
static unsigned opacity(Part v)
{
    size_t i=0;int nonzero=0,negative=0,digits=0;
    if(i<v.n && (v.p[i]=='-' || v.p[i]=='+'))negative=v.p[i++]=='-';
    while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){nonzero|=v.p[i++]!='0';digits=1;}
    if(i<v.n && v.p[i]=='.'){
        ++i;if(i==v.n || v.p[i]<'0' || v.p[i]>'9')return 0;
        while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){nonzero|=v.p[i++]!='0';digits=1;}}
    if(i<v.n && v.p[i]=='%')++i;
    return digits && i==v.n ? (negative || !nonzero ? CSS_NONE : CSS_NORMAL) : 0;
}
static unsigned tab_size(Part value)
{
    if(same(value,"inherit") || same(value,"unset"))return TB_CSS_TAB_INHERIT;
    if(same(value,"initial"))return 801;
    size_t i=0;
    unsigned whole=0,fraction=0,scale=10,digits=0;
    if(i<value.n && value.p[i]=='+')++i;
    while(i<value.n && value.p[i]>='0' && value.p[i]<='9'){
        whole=whole*10u+(unsigned)(value.p[i++]-'0');
        if(whole>256)return 0;
        digits=1;
    }
    if(i<value.n && value.p[i]=='.'){
        ++i;
        if(i==value.n || value.p[i]<'0' || value.p[i]>'9')return 0;
        while(i<value.n && value.p[i]>='0' && value.p[i]<='9'){
            unsigned digit=(unsigned)(value.p[i++]-'0');
            if(!scale && digit)return 0;
            fraction+=digit*scale;
            scale/=10;
            digits=1;
        }
    }
    if(!digits)return 0;
    unsigned amount=whole*100u+fraction;
    if(i==value.n && amount<=6400)return amount+1;
    if(amount<=25600 && same((Part){value.p+i,value.n-i},"px"))return TB_CSS_TAB_PIXELS|(amount+1);
    return 0;
}

static unsigned line_height(Part value)
{
    if(same(value,"normal"))return TB_CSS_AUTO;
    unsigned px=length(value,0,0);
    if(px && px>1 && px-1<=TB_READER_ROW_MAX)return px;
    unsigned ratio=0, digits=0;
    size_t i=0;
    while(i<value.n && value.p[i]>='0' && value.p[i]<='9'){
        ratio=ratio*10+(unsigned)(value.p[i++]-'0');
        if(ratio>8)return 0;
        ++digits;
    }
    ratio*=100;
    if(i<value.n && value.p[i]=='.'){
        ++i;
        if(i==value.n || value.p[i]<'0' || value.p[i]>'9')return 0;
        unsigned scale=10;
        while(i<value.n && value.p[i]>='0' && value.p[i]<='9'){
            ratio+=(unsigned)(value.p[i++]-'0')*scale;
            scale/=10;
            ++digits;
        }
    }
    return i==value.n && digits && ratio && ratio<=800 ? TB_CSS_LINE_RATIO+ratio : 0;
}
static void put_value(TbDecl *d,unsigned prop,unsigned val,unsigned imp,int deferred)
{
    unsigned word=prop/32, bit=1u<<(prop%32);
    if(val && (imp || !(d->important[word]&bit))){
        d->value[prop]=val;
        if(imp)d->important[word]|=bit;
        if(deferred)d->deferred[word]|=bit;
        else d->deferred[word]&=~bit;
    }
}
static void put(TbDecl *d,unsigned prop,unsigned val,unsigned imp)
{
    put_value(d,prop,val,imp,0);
}
/* Factors use zero for absence, one for CSS zero and a sentinel for valid
 * numbers outside the integer range of the reading layout. */
static unsigned flex_number(Part value)
{
    unsigned number=0;
    size_t i=0;
    int digits=0, fractional=0;
    if(value.n && value.p[0]=='+')++i;
    while(i<value.n && value.p[i]>='0' && value.p[i]<='9'){
        if(number<=TB_CSS_FLEX_MAX_FACTOR)number=number*10u+(unsigned)(value.p[i]-'0');
        ++i;
        digits=1;
    }
    if(i+1<value.n && value.p[i]=='.'){
        ++i;
        while(i<value.n && value.p[i]>='0' && value.p[i]<='9'){
            fractional|=value.p[i++]!='0';
            digits=1;
        }
    }
    if(!digits || i!=value.n)return 0;
    return fractional || number>TB_CSS_FLEX_MAX_FACTOR ? TB_CSS_FLEX_UNSUPPORTED : number+1;
}

/* Store signed order as a biased integer for source-order comparisons. */
static unsigned item_order(Part value)
{
    if(math_function(value) || same(value,"inherit") || same(value,"revert") ||
       same(value,"revert-layer"))return TB_CSS_ORDER_UNKNOWN;
    if(same(value,"initial") || same(value,"unset"))return TB_CSS_ORDER_ZERO;
    size_t i=0;
    int sign=1;
    if(i<value.n && (value.p[i]=='+' || value.p[i]=='-')){
        if(value.p[i++]=='-')sign=-1;
    }
    if(i==value.n)return 0;
    unsigned number=0;
    for(;i<value.n;++i){
        unsigned digit=(unsigned char)value.p[i]-'0';
        if(digit>9)return 0;
        if(number<32768)number=number*10+digit;
    }
    if(number>32767 || (number==32767 && sign>0))return TB_CSS_ORDER_UNKNOWN;
    return (unsigned)((int)TB_CSS_ORDER_ZERO+sign*(int)number);
}

static unsigned flex_basis(Part value)
{
    unsigned basis=sized_length(value,1,1);
    if(basis)return basis;
    if(same(value,"content") || same(value,"min-content") || same(value,"max-content") ||
       same(value,"fit-content") || (value.n>5 && same((Part){value.p,5},"calc(")) ||
       (value.n>4 && same((Part){value.p,4},"var(")))return TB_CSS_FLEX_UNSUPPORTED;
    return 0;
}

static unsigned flex_factor(Part value,unsigned initial)
{
    if(same(value,"initial") || same(value,"unset"))return initial;
    if(math_function(value) || same(value,"inherit") || same(value,"revert") || same(value,"revert-layer"))
        return TB_CSS_FLEX_UNSUPPORTED;
    return flex_number(value);
}

/* The viewport filler needs only to know whether height may be capped. */
static unsigned max_height_guard(Part value)
{
    return same(value,"none") || same(value,"initial") || same(value,"unset")?TB_CSS_AUTO:1;
}

static int flex_components(Part value,unsigned parts[3])
{
    unsigned grow=2, shrink=2, basis=TB_CSS_AUTO;
    if(same(value,"none"))grow=shrink=1;
    else if(same(value,"initial"))grow=1;
    else if(!same(value,"auto")){
        unsigned numbers=0;
        int has_basis=0, basis_after_numbers=0;
        const char *end=value.p+value.n;
        while(value.n){
            const char *next=scan(value.p,end," \t\r\n\f");
            Part token={value.p,(size_t)(next-value.p)};
            unsigned number=flex_number(token);
            if(number && numbers<2 && !basis_after_numbers){
                if(numbers++==0)grow=number;
                else shrink=number;
            }else{
                unsigned size=flex_basis(token);
                /* Unitless zero after both factors is a zero basis. */
                if(!size || has_basis)return 0;
                basis=size;
                has_basis=1;
                basis_after_numbers=numbers!=0;
            }
            value=trim((Part){next,(size_t)(end-next)});
        }
        if(!numbers && !has_basis)return 0;
        if(!has_basis)basis=TB_CSS_PERCENT;
    }
    parts[0]=grow;parts[1]=shrink;parts[2]=basis;
    return 1;
}

#define VAR_FLEX_SHORTHAND 0x4000u
#define VAR_EXPR_ID_MASK 0x3fffu
static const char *variable_at(Part value);
static unsigned compile_expression(TbSheet *sheet,Part value,unsigned depth);
static const unsigned char flex_props[]={CSS_GROW,CSS_FLEX_SHRINK,CSS_FLEX_BASIS};

static unsigned flex_axis(Part value,int wrap)
{
    if(same(value,"initial") || same(value,"unset"))return 1;
    if(same(value,"inherit") || same(value,"revert") || same(value,"revert-layer"))return 255;
    if(wrap)return same(value,"nowrap")?1:same(value,"wrap")?2:same(value,"wrap-reverse")?3:0;
    return same(value,"row")?TB_CSS_FLEX_ROW:same(value,"row-reverse")?TB_CSS_FLEX_ROW_REVERSE:
        same(value,"column")?TB_CSS_FLEX_COLUMN:same(value,"column-reverse")?TB_CSS_FLEX_COLUMN_REVERSE:0;
}

static int flex_flow(Part value,unsigned parts[2])
{
    if(flex_axis(value,0)==255){parts[0]=parts[1]=255;return 1;}
    if(same(value,"initial") || same(value,"unset")){parts[0]=parts[1]=1;return 1;}
    unsigned dir=0,wrap=0;
    const char *end=value.p+value.n;
    while(value.n){
        const char *next=scan(value.p,end," \t\r\n\f");
        Part token={value.p,(size_t)(next-value.p)};
        if(same(token,"initial") || same(token,"unset"))return 0;
        unsigned d=flex_axis(token,0),w=flex_axis(token,1);
        if(d && d!=255 && !dir)dir=d;
        else if(w && w!=255 && !wrap)wrap=w;
        else return 0;
        value=trim((Part){next,(size_t)(end-next)});
    }
    if(!dir && !wrap)return 0;
    parts[0]=dir?dir:1;parts[1]=wrap?wrap:1;
    return 1;
}

static void flex_flow_shorthand(TbSheet *sheet,TbDecl *decl,Part value,unsigned important)
{
    if(variable_at(value)){
        unsigned expression=compile_expression(sheet,value,0);
        put_value(decl,CSS_DIRECTION,expression|VAR_FLEX_SHORTHAND,important,1);
        put_value(decl,CSS_WRAP,expression|VAR_FLEX_SHORTHAND,important,1);
    }else{
        unsigned parts[2];
        if(flex_flow(value,parts)){
            put(decl,CSS_DIRECTION,parts[0],important);
            put(decl,CSS_WRAP,parts[1],important);
        }
    }
}

static void flex_shorthand(TbSheet *sheet,TbDecl *decl,Part value,unsigned important)
{
    if(variable_at(value)){
        unsigned expression=compile_expression(sheet,value,0);
        if(expression)for(unsigned i=0;i<3;++i)
            put_value(decl,flex_props[i],expression|VAR_FLEX_SHORTHAND,important,1);
    }else{
        unsigned parts[3];
        if(flex_components(value,parts))for(unsigned i=0;i<3;++i)
            put(decl,flex_props[i],parts[i],important);
    }
}

static void margins(TbDecl *decl, Part value, int block_only, unsigned important)
{
    unsigned side[4];
    unsigned count=0;
    unsigned limit=block_only?2:4;
    while(value.n){
        size_t end=0;
        while(end<value.n && !ws(value.p[end]))++end;
        if(count==limit)return;
        unsigned dimension=length((Part){value.p,end},1,1);
        if(!dimension)return;
        side[count++]=dimension;
        value=trim((Part){value.p+end,value.n-end});
    }
    if(!count)return;
    put(decl,CSS_MT,side[0],important);
    if(block_only){
        put(decl,CSS_MB,side[count==2?1:0],important);
        return;
    }
    put(decl,CSS_MB,side[count>=3?2:0],important);
    put(decl,CSS_ML,side[count==4?3:count>1?1:0],important);
    put(decl,CSS_MR,side[count>1?1:0],important);
}
int tb_css_pixels(unsigned value,int basis)
{
    if(value>CSS_MATH_TAG && value<=CSS_MATH_TAG+math_count)
        return math_pixels(math_evaluate(value-CSS_MATH_TAG,basis,0,0));
    if(!value || value==TB_CSS_AUTO)return 0;
    return value>=TB_CSS_PERCENT?(int)(value-TB_CSS_PERCENT)*basis/100:(int)value-1;
}
unsigned tb_css_grid_auto_minimum(unsigned tracks,int *fit)
{
    unsigned mode=tracks&~GRID_AUTO_MIN_MASK;
    *fit=mode==GRID_AUTO_FIT;
    return (*fit || mode==GRID_AUTO_FILL)?tracks&GRID_AUTO_MIN_MASK:0;
}
unsigned tb_css_grid_repeat(unsigned tracks,int width,int gap,unsigned items,int widths[TB_CSS_FLEX_LINE_ITEMS])
{
    int fit;
    unsigned minimum_px=tb_css_grid_auto_minimum(tracks,&fit);
    if(!minimum_px || !items || width<32 || width>4096 || gap<0 || gap>4096)return 0;
    int minimum=(int)minimum_px-1;
    if(minimum>width)return 0; /* The CSS track would overflow the reading box. */
    if(minimum<1)minimum=1;
    unsigned count=(unsigned)(width+gap)/(unsigned)(minimum+gap);
    if(fit && count>items)count=items;
    if(!count || count>TB_CSS_FLEX_LINE_ITEMS)return 0;
    int available=width-((int)count-1)*gap;
    int each=available/(int)count, extra=available%(int)count;
    if(each<32)return 0;
    for(unsigned i=0;i<count;++i)widths[i]=each+((int)(count-i)<=extra);
    return count;
}
int tb_css_grid_widths(unsigned tracks,int width,int gap,int *left,int *right)
{
    if(!(tracks>>16) || tracks==TB_CSS_GRID_UNSUPPORTED || (tracks&TB_CSS_GRID_TRIPLE_MASK)==TB_CSS_GRID_TRIPLE || width-gap<64)return 0;
    unsigned l=tracks>>16,r=tracks&65535u;
    int lfr=l>GRID_FR && l<=GRID_FR+16?(int)(l-GRID_FR):0;
    int rfr=r>GRID_FR && r<=GRID_FR+16?(int)(r-GRID_FR):0;
    int a=lfr?0:tb_css_pixels(l,width),b=rfr?0:tb_css_pixels(r,width);
    int free=width-gap-a-b;
    if(free<0)return 0;
    if(lfr && rfr){a=free*lfr/(lfr+rfr);b=free-a;}
    else if(lfr)a=free;
    else if(rfr)b=free;
    if(a<32 || b<32)return 0;
    *left=a;*right=b;
    return 1;
}
void tb_css_grid_three_tracks(unsigned tracks,unsigned short widths[3])
{
    widths[0]=(unsigned short)((tracks>>18)&TB_CSS_GRID_TRIPLE_PX);
    widths[1]=(unsigned short)((tracks>>9)&TB_CSS_GRID_TRIPLE_PX);
    widths[2]=(unsigned short)(tracks&TB_CSS_GRID_TRIPLE_PX);
}
static int flex_clamp(int size,int minimum,int maximum)
{
    if(size>maximum)size=maximum;
    return size<minimum?minimum:size;
}

/* Resolve a short line on an integer pixel grid. The older two-item fill
 * path permits one missing basis beside a definite one when growing. */
static int flex_widths(const TbFlexItem *items,unsigned count,int width,int gap,int *result,int fill)
{
    if(count<2 || count>TB_CSS_FLEX_LINE_ITEMS || width<0 || width>4096 || gap<0 || gap>width)return 0;
    int available=width-(int)(count-1)*gap;
    if(available<(int)count*32)return 0;
    int base[TB_CSS_FLEX_LINE_ITEMS], minimum[TB_CSS_FLEX_LINE_ITEMS], maximum[TB_CSS_FLEX_LINE_ITEMS];
    int hypothetical[TB_CSS_FLEX_LINE_ITEMS], size[TB_CSS_FLEX_LINE_ITEMS], weight[TB_CSS_FLEX_LINE_ITEMS];
    unsigned all=(1u<<count)-1, definite=0, explicit_min=0, frozen=0, growing_items=0;
    int estimated=0;
    for(unsigned i=0;i<count;++i){
        const TbFlexItem *item=items+i;
        unsigned basis=item->basis, min=item->min_width, max=item->max_width;
        if(basis>=TB_CSS_FLEX_UNSUPPORTED || min==TB_CSS_FLEX_UNSUPPORTED || max==TB_CSS_FLEX_UNSUPPORTED ||
           item->grow>TB_CSS_FLEX_MAX_FACTOR || item->shrink>TB_CSS_FLEX_MAX_FACTOR)return 0;
        base[i]=tb_css_pixels(basis,width);
        minimum[i]=tb_css_pixels(min,width);
        maximum[i]=max && max!=TB_CSS_AUTO?tb_css_pixels(max,width):INT_MAX;
        hypothetical[i]=flex_clamp(base[i],minimum[i],maximum[i]);
        estimated+=hypothetical[i];
        if(basis)definite|=1u<<i;
        if(min && min!=TB_CSS_AUTO)explicit_min|=1u<<i;
        if(item->grow)++growing_items;
    }
    int shrinking=estimated>available;
    if(!definite || ((shrinking || growing_items>1 || count>2) && definite!=all))return 0;
    for(unsigned i=0;i<count;++i){
        unsigned factor=shrinking?items[i].shrink:items[i].grow;
        weight[i]=shrinking?(int)factor*base[i]:(int)factor;
        size[i]=base[i];
        if(!factor || (shrinking?base[i]<hypothetical[i]:base[i]>hypothetical[i])){
            frozen|=1u<<i;
            size[i]=hypothetical[i];
        }
    }
    /* Every repeated pass fixes at least one item at its min or max. */
    while(frozen!=all){
        int remaining=available, total=0;
        for(unsigned i=0;i<count;++i){
            if(frozen&(1u<<i))remaining-=size[i];
            else{remaining-=base[i];total+=weight[i];}
        }
        int distribute=total && (shrinking?remaining<0:remaining>0);
        unsigned cumulative=0;
        int apportioned=0, violation[TB_CSS_FLEX_LINE_ITEMS]={0}, sum=0;
        for(unsigned i=0;i<count;++i)if(!(frozen&(1u<<i))){
            int adjustment=0;
            if(distribute && weight[i]){
                /* The 4096 px basis and factor limits bound this product
                 * below UINT32_MAX for three lanes. */
                cumulative+=(unsigned)weight[i];
                int share=remaining;
                if(cumulative!=(unsigned)total){
                    unsigned magnitude=(unsigned)(remaining<0?-remaining:remaining);
                    share=(int)(magnitude*cumulative/(unsigned)total);
                    if(remaining<0)share=-share;
                }
                adjustment=share-apportioned;
                apportioned=share;
            }
            int tentative=base[i]+adjustment;
            size[i]=flex_clamp(tentative,minimum[i],maximum[i]);
            violation[i]=size[i]-tentative;
            sum+=violation[i];
        }
        if(!sum)break;
        for(unsigned i=0;i<count;++i)
            if(sum>0?violation[i]>0:violation[i]<0)frozen|=1u<<i;
    }
    int used=0;
    for(unsigned i=0;i<count;++i){
        if(size[i]<32 || (size[i]<base[i] && shrinking && !(explicit_min&(1u<<i))))return 0;
        used+=size[i];
    }
    if(used>available || (fill && used!=available))return 0;
    memcpy(result,size,count*sizeof(*result));
    return 1;
}

int tb_css_flex_widths(const TbFlexItem item[2],int width,int gap,int *left,int *right)
{
    int result[2];
    if(!flex_widths(item,2,width,gap,result,1))return 0;
    *left=result[0];
    *right=result[1];
    return 1;
}

int tb_css_flex_hypothetical(const TbFlexItem *item,int width)
{
    int maximum=item->max_width && item->max_width!=TB_CSS_AUTO?tb_css_pixels(item->max_width,width):INT_MAX;
    return flex_clamp(tb_css_pixels(item->basis,width),tb_css_pixels(item->min_width,width),maximum);
}

int tb_css_flex_wrap_line(const TbFlexItem *items,unsigned count,int width,int gap,int *result)
{
    if(count>=2)return flex_widths(items,count,width,gap,result,0);
    if(count!=1 || width<32)return 0;
    const TbFlexItem *item=items;
    TbFlexItem chosen=*item;
    int hypothetical=tb_css_flex_hypothetical(item,width);
    if((hypothetical<width && item->grow) || (hypothetical>width && item->shrink)){
        /* Apply the same min/max clamp to the candidate main size. */
        chosen.basis=(unsigned short)(width+1);
        hypothetical=tb_css_flex_hypothetical(&chosen,width);
    }
    if(hypothetical<32 || hypothetical>width)return 0;
    result[0]=hypothetical;
    return 1;
}

unsigned tb_css_font_length(unsigned v,unsigned font)
{
    return v>=TB_CSS_EM && v<=TB_CSS_EM+LEGACY_PADDING_EM_MAX?1+((v-TB_CSS_EM)*font+50)/100:v;
}
/* Content-box in a bounded reading column. Widths that cannot be read with
 * native EDIT (<32 px) fall back to the parent, not a clamped invalid RECT. */
void tb_css_column(const TbColumn *b,int *x,int *width)
{
    int parent=*width,ml=tb_css_pixels(b->ml,parent),mr=tb_css_pixels(b->mr,parent),pl=tb_css_pixels(b->pl,parent),pr=tb_css_pixels(b->pr,parent);
    int available=parent-ml-mr-pl-pr;
    int inset=b->border_box?pl+pr:0;
    int w=b->width && b->width!=TB_CSS_AUTO?tb_css_pixels(b->width,parent)-inset:available;
    if(b->max_width && b->max_width!=TB_CSS_AUTO){int max=tb_css_pixels(b->max_width,parent)-inset;if(w>max)w=max;}
    if(w>available)w=available;
    if(w<32)return;
    if(b->ml==TB_CSS_AUTO)ml=b->mr==TB_CSS_AUTO?(available-w)/2:available-w;
    *x+=ml+pl;*width=w;
}
static unsigned gap_length(Part value)
{
    return same(value,"normal")?TB_CSS_GAP_NORMAL:sized_length(value,0,0);
}

/* Do not accept counts as zero-lengths or percentages as column widths. */
static unsigned multi_width(Part value)
{
    if(same(value,"auto"))return TB_CSS_MULTI_AUTO;
    if(value.n<3 || (!same((Part){value.p+value.n-2,2},"px") &&
       !same((Part){value.p+value.n-2,2},"em")))return 0;
    unsigned n=font_size(value);
    return n && (n&FONT_VALUE)>1?n:0;
}
static unsigned multi_count(Part value)
{
    if(same(value,"auto"))return TB_CSS_MULTI_AUTO;
    size_t i=value.n && value.p[0]=='+';unsigned n=0;
    if(i==value.n)return 0;
    for(;i<value.n;++i){unsigned c=(unsigned char)value.p[i];if(c<'0' || c>'9')return 0;
        if(n<=255)n=n*10u+c-'0';}
    return n>255?256:n;
}
static void multi_shorthand(TbDecl *decl,Part value,unsigned imp)
{
    const char *end=value.p+value.n,*sep=scan(value.p,end," \t\r\n\f");
    Part a={value.p,(size_t)(sep-value.p)},b=trim((Part){sep,(size_t)(end-sep)});
    unsigned w=multi_width(a),n=multi_count(a);
    if(!w && !n)return;
    if(b.n){
        unsigned bw=multi_width(b),bn=multi_count(b);
        if(w && bn){n=bn;}else if(n && bw){w=bw;}else return;
    }
    put(decl,CSS_MULTI_COUNT,n?n:TB_CSS_MULTI_AUTO,imp);
    put(decl,CSS_MULTI_WIDTH,w?w:TB_CSS_MULTI_AUTO,imp);
}

static int variable_hash(Part key,unsigned *hash)
{
    if(key.n<3 || key.n>sizeof(((TbCssVarName *)0)->text) || key.p[0]!='-' || key.p[1]!='-')return 0;
    unsigned h=0;
    for(size_t i=2;i<key.n;++i){
        if(!ident(key.p[i]))return 0;
        h=h*33u+(unsigned char)key.p[i];
    }
    *hash=h;
    return 1;
}

static unsigned variable_name(TbSheet *sheet,Part key)
{
    unsigned hash;
    if(!variable_hash(key,&hash))return 0;
    hash%=sizeof(sheet->var_buckets)/sizeof(sheet->var_buckets[0]);
    for(unsigned i=sheet->var_buckets[hash];i;i=sheet->var_name[i-1].next){
        const TbCssVarName *name=&sheet->var_name[i-1];
        if(name->length==key.n && !memcmp(name->text,key.p,key.n))return i;
    }
    if(sheet->var_names==TB_CSS_VARIABLES)return 0;
    TbCssVarName *name=&sheet->var_name[sheet->var_names++];
    name->next=sheet->var_buckets[hash];
    name->length=(unsigned char)key.n;
    memcpy(name->text,key.p,key.n);
    sheet->var_buckets[hash]=(unsigned short)sheet->var_names;
    return sheet->var_names;
}

static int starts_variable(Part value)
{
    return value.n>=4 && value.p[3]=='(' && same((Part){value.p,4},"var(");
}

/* Author declarations are staged by name, not interned into live element
 * scopes. One worker owns this index; neither network refetch nor DOM is needed. */
#define RAW_VAR_BYTES (256u*1024u)
#define RAW_VAR_ITEMS 8192u
#define RAW_VAR_BUCKETS 1024u
#define VAR_JOIN 0xfffeu
static struct {
    unsigned count,used;
    unsigned short bucket[RAW_VAR_BUCKETS];
    struct RawVariable {
        unsigned offset;
        unsigned short next_name,next_rule,name,expr;
        unsigned char key_bytes,value_bytes,important;
    } item[RAW_VAR_ITEMS];
    char bytes[RAW_VAR_BYTES];
} raw_vars;

void tb_css_begin_variables(void)
{
    raw_vars.count=raw_vars.used=0;
    memset(raw_vars.bucket,0,sizeof(raw_vars.bucket));
}

static void stage_variable(TbDecl *decl,Part key,Part value,unsigned important)
{
    unsigned hash;
    if(value.n>127 || !variable_hash(key,&hash) || raw_vars.count==RAW_VAR_ITEMS ||
       key.n+value.n>RAW_VAR_BYTES-raw_vars.used)return;
    unsigned bucket=hash%RAW_VAR_BUCKETS,off=raw_vars.used;
    memcpy(raw_vars.bytes+off,key.p,key.n);
    memcpy(raw_vars.bytes+off+key.n,value.p,value.n);
    raw_vars.used+=(unsigned)(key.n+value.n);
    raw_vars.item[raw_vars.count++]=(struct RawVariable){off,raw_vars.bucket[bucket],decl->custom,0,0,
        (unsigned char)key.n,(unsigned char)value.n,(unsigned char)important};
    decl->custom=raw_vars.bucket[bucket]=(unsigned short)raw_vars.count;
}

static const char *variable_at(Part value)
{
    char quote=0;
    for(size_t i=0;i<value.n;++i){
        char c=value.p[i];
        if(c=='\\' && i+1<value.n){++i;continue;}
        if(quote){if(c==quote)quote=0;continue;}
        if(c=='"' || c=='\''){quote=c;continue;}
        if(lower((unsigned char)c)=='v' && (!i || !ident(value.p[i-1])) &&
           starts_variable((Part){value.p+i,value.n-i}))return value.p+i;
    }
    return NULL;
}

static unsigned save_expression(TbSheet *sheet,TbCssExpr expression)
{
    if(sheet->expressions==TB_CSS_EXPRESSIONS)return 0;
    sheet->expression[sheet->expressions++]=expression;
    return sheet->expressions;
}

static unsigned join_expressions(TbSheet *sheet,unsigned left,unsigned right)
{
    if(!left || !right)return 0;
    /* Common repeated class matches reuse the same resolved token sequences. */
    for(unsigned i=sheet->expressions;i;--i){
        const TbCssExpr *known=&sheet->expression[i-1];
        if(known->length==VAR_JOIN && known->offset==left && known->fallback==right)return i;
    }
    return save_expression(sheet,(TbCssExpr){(unsigned short)left,VAR_JOIN,(unsigned short)right,0});
}

static unsigned compile_expression(TbSheet *sheet,Part value,unsigned depth)
{
    if(sheet->expressions==TB_CSS_EXPRESSIONS || depth==8 || value.n>127)return 0;
    const char *variable=variable_at(value);
    if(variable){
        const char *begin=variable+4,*end=value.p+value.n;
        const char *close=scan(begin,end,")");
        if(close==end)return 0;
        const char *comma=scan(begin,close,",");
        unsigned name=variable_name(sheet,trim((Part){begin,(size_t)(comma-begin)}));
        if(!name)return 0;
        unsigned fallback=0;
        if(comma<close){
            fallback=compile_expression(sheet,trim((Part){comma+1,(size_t)(close-comma-1)}),depth+1);
            if(!fallback)return 0;
        }
        unsigned id=save_expression(sheet,(TbCssExpr){0,0,(unsigned short)fallback,(unsigned short)name});
        if(variable!=value.p){
            unsigned prefix=compile_expression(sheet,(Part){value.p,(size_t)(variable-value.p)},depth+1);
            id=join_expressions(sheet,prefix,id);
        }
        if(close+1!=end){
            unsigned suffix=compile_expression(sheet,(Part){close+1,(size_t)(end-close-1)},depth+1);
            id=join_expressions(sheet,id,suffix);
        }
        return id;
    }
    if(value.n>TB_CSS_VALUE_BYTES-sheet->value_bytes)return 0;
    unsigned offset=sheet->value_bytes;
    if(value.n)memcpy(sheet->values+offset,value.p,value.n);
    sheet->value_bytes+=(unsigned)value.n;
    return save_expression(sheet,(TbCssExpr){(unsigned short)offset,(unsigned short)value.n,0,0});
}

static void custom_declaration(TbSheet *sheet,TbDecl *decl,Part key,Part value,unsigned important)
{
    if(sheet->customs==TB_CSS_CUSTOM_DECLS)return;
    unsigned name=variable_name(sheet,key);
    unsigned expression=name?compile_expression(sheet,value,0):0;
    if(!expression)return;
    sheet->custom[sheet->customs++]=(TbCssCustom){decl->custom,(unsigned short)name,
        (unsigned short)expression,(unsigned short)important};
    decl->custom=(unsigned short)sheet->customs;
}

#define VAR_GAP_SHORTHAND 0x8000u
#define VAR_PADDING_SHORTHAND (VAR_GAP_SHORTHAND|VAR_FLEX_SHORTHAND)
static const unsigned char padding_props[]={CSS_PT,CSS_PR,CSS_PB,CSS_PL};

static int padding_components(Part value,unsigned side[4])
{
    unsigned count=0;
    while(value.n){
        const char *end=value.p+value.n,*split=scan(value.p,end," \t\r\n\f");
        if(count==4 || !(side[count]=padding_length((Part){value.p,(size_t)(split-value.p)})))return 0;
        ++count;
        value=trim((Part){split,(size_t)(end-split)});
    }
    if(!count)return 0;
    if(count<2)side[1]=side[0];
    if(count<3)side[2]=side[0];
    if(count<4)side[3]=side[1];
    return 1;
}

static void padding_shorthand(TbSheet *sheet,TbDecl *decl,Part value,unsigned important)
{
    if(variable_at(value)){
        unsigned expression=compile_expression(sheet,value,0);
        if(expression)for(unsigned i=0;i<4;++i)
            put_value(decl,padding_props[i],expression|VAR_PADDING_SHORTHAND,important,1);
    }else{
        unsigned side[4];
        if(padding_components(value,side))for(unsigned i=0;i<4;++i)
            put(decl,padding_props[i],side[i],important);
    }
}
static unsigned float_side(Part value,int clear)
{
    if(same(value,"left"))return TB_FLOAT_LEFT;
    if(same(value,"right"))return TB_FLOAT_RIGHT;
    if(same(value,"none"))return TB_FLOAT_NONE;
    if((clear && same(value,"both")) || same(value,"inline-start") || same(value,"inline-end") ||
       same(value,"inherit") || same(value,"revert") || same(value,"revert-layer"))return TB_FLOAT_OTHER;
    return same(value,"initial") || same(value,"unset")?TB_FLOAT_NONE:0;
}
/* Only a matching pair of containing overflow axes opts into the list path. */
static unsigned menu_overflow(Part value)
{
    return same(value,"hidden") || same(value,"auto") || same(value,"scroll")?CSS_NONE:CSS_NORMAL;
}
static int grid_tail_rows(Part value)
{
    const char *end=value.p+value.n,*p=scan(value.p,end," \t\r\n\f");
    if(!same((Part){value.p,(size_t)(p-value.p)},"1fr"))return 0;
    return same(trim((Part){p,(size_t)(end-p)}),"auto");
}

/* Unrecognized vertical templates disable the horizontal Grid path. */
static unsigned grid_rows(Part value)
{
    Part count,track;
    if(grid_repeat_args(value,&count,&track)){
        int fit=same(count,"auto-fit");
        if(!fit && !same(count,"auto-fill"))return TB_CSS_AUTO;
        unsigned px=length(track,0,0);
        if(px>1 && px<=TB_CSS_GRID_PX_MASK+1u)
            return TB_CSS_GRID_FIXED_REPEAT|(fit?TB_CSS_GRID_FIXED_REPEAT_FIT:0)|(px-1u);
        unsigned minimum=grid_repeat_minimum(track);
        if(minimum>1 && minimum<=TB_CSS_GRID_PX_MASK+1u)
            return (fit?GRID_AUTO_FIT:GRID_AUTO_FILL)|minimum;
        return TB_CSS_AUTO;
    }
    const char *end=value.p+value.n,*p=scan(value.p,end," \t\r\n\f");
    Part first={value.p,(size_t)(p-value.p)};
    while(p<end && ws(*p))++p;
    if(same(first,"1fr") && same(trim((Part){p,(size_t)(end-p)}),"auto"))return TB_CSS_GRID_INTRINSIC_ROWS;
    if(same(first,"auto") && grid_tail_rows((Part){p,(size_t)(end-p)}))return TB_CSS_GRID_VIEWPORT_ROWS;
    if(same(first,"auto") || memchr(value.p,'[',value.n))return grid_named_template(value,1);
    if(!same(first,"max-content")){
        unsigned tracks=TB_CSS_GRID_PX_ROWS;
        for(unsigned i=0;i<3;++i){
            unsigned h=length(first,0,0);
            if(h<=1 || h>TB_CSS_GRID_PX_MASK+1u)return TB_CSS_AUTO;
            tracks|=(h-1u)<<(10*i);
            if(p==end)return tracks;
            const char *q=scan(p,end," \t\r\n\f");
            first=(Part){p,(size_t)(q-p)};
            p=q;
            while(p<end && ws(*p))++p;
        }
        return TB_CSS_AUTO;
    }
    const char *q=scan(p,end," \t\r\n\f");
    unsigned fixed=length((Part){p,(size_t)(q-p)},0,0);
    return fixed>1 && same(trim((Part){q,(size_t)(end-q)}),"1fr")?fixed:TB_CSS_AUTO;
}
enum { GRID_LINE_AUTO=5, GRID_LINE_NAMED, GRID_LINE_GLOBAL, GRID_LINE_SPAN=8, GRID_LINE_EXTENDED=12, GRID_SPAN_EXTENDED=16, GRID_LINE_HIGH=20, GRID_LINE_NEGATIVE=46 };

static int grid_ident(Part value)
{
    const char *p=value.p,*end=p+value.n;
    if(p<end && *p=='-')++p;
    if(p==end || (*p>='0' && *p<='9'))return 0;
    while(p<end){
        if(*p=='\\'){
            ++p;
            if(p==end || *p=='\r' || *p=='\n' || *p=='\f')return 0;
            p=css_escape(p,end,NULL);
        }else if(ident(*p) || (unsigned char)*p>=128)++p;
        else return 0;
    }
    return 1;
}

static int grid_reserved(Part value)
{
    return same(value,"auto") || same(value,"initial") || same(value,"unset") ||
        same(value,"inherit") || same(value,"revert") || same(value,"revert-layer") || same(value,"default");
}

static unsigned grid_name(Part value)
{
    char key[sizeof(grid_names[0])];
    const char *p=value.p,*end=p+value.n;
    unsigned n=0;
    while(p<end){
        unsigned c=(unsigned char)*p++;
        if(c=='\\')p=css_escape(p,end,&c);
        if(!c || c>127 || n==sizeof(key)-1)return 0;
        key[n++]=(char)c;
    }
    key[n]=0;
    if(grid_reserved((Part){key,n}) || same((Part){key,n},"span"))return 0;
    for(unsigned i=0;i<grid_name_count;++i)if(!strcmp(grid_names[i],key))return i+1u;
    if(grid_name_count==GRID_NAMES)return 0;
    memcpy(grid_names[grid_name_count],key,n+1u);
    return ++grid_name_count;
}

static int grid_add_line(GridLineMap *axis,Part token)
{
    if(!grid_ident(token))return 0;
    unsigned name=grid_name(token);
    if(!name)return 0;
    unsigned i=0;
    while(i<axis->used && axis->names[i].name!=name)++i;
    if(i==axis->used){
        if(i==GRID_MAP_NAMES)return 0;
        axis->names[axis->used++]=(GridLineName){(unsigned char)name,0};
    }
    axis->names[i].lines|=(unsigned char)(1u<<axis->count);
    return 1;
}

static unsigned grid_named_template(Part value,int rows)
{
    const char *p=value.p,*end=p+value.n;
    unsigned fixed[3]={0},automatic=0;
    unsigned unsupported=rows?TB_CSS_AUTO:TB_CSS_GRID_UNSUPPORTED;
    GridLineMap axis={0};
    unsigned prior_names=grid_name_count;
    while(p<end){
        if(*p=='['){
            const char *close=scan(++p,end,"]");
            if(close==end)goto fallback;
            while(p<close){
                if(ws(*p)){++p;continue;}
                const char *q=scan(p,close," \t\r\n\f");
                if(!grid_add_line(&axis,(Part){p,(size_t)(q-p)}))goto fallback;
                p=q;
            }
            p=close+1;
        }else if(ws(*p))++p;
        else{
            if(axis.count==3)goto fallback;
            const char *q=scan(p,end,"[ \t\r\n\f");
            Part track={p,(size_t)(q-p)};
            unsigned px=length(track,0,0);
            if(rows && same(track,"auto"))++automatic;
            else if(px<=1 || px>TB_CSS_GRID_PX_MASK+1u)goto fallback;
            fixed[axis.count++]=px?px-1u:0;
            p=q;
        }
    }
    if(!axis.count)goto fallback;
    if(rows){
        if(automatic && automatic!=axis.count)goto fallback;
        if(!automatic)axis.tracks=TB_CSS_GRID_PX_ROWS|fixed[0]|(fixed[1]<<10)|(fixed[2]<<20);
    }else if(axis.count==1)axis.tracks=TB_CSS_GRID_PX_COLUMN|fixed[0];
    else if(axis.count==3 && fixed[0]>=32 && fixed[1]>=32 && fixed[2]>=32 &&
            fixed[0]<=TB_CSS_GRID_TRIPLE_PX && fixed[1]<=TB_CSS_GRID_TRIPLE_PX && fixed[2]<=TB_CSS_GRID_TRIPLE_PX)
        axis.tracks=fixed_columns(fixed[0],fixed[1],fixed[2]);
    else goto fallback;
    for(unsigned i=0;i<grid_map_count;++i){
        const GridLineMap *old=grid_maps+i;
        if(old->tracks==axis.tracks && old->count==axis.count && old->used==axis.used &&
           !memcmp(old->names,axis.names,axis.used*sizeof(axis.names[0])))return GRID_TEMPLATE_TAG|(i+1u);
    }
    if(grid_map_count<GRID_MAPS){
        grid_maps[grid_map_count]=axis;
        return GRID_TEMPLATE_TAG|++grid_map_count;
    }
fallback:
    grid_name_count=prior_names;
    return unsupported;
}

unsigned tb_css_grid_template(unsigned *tracks)
{
    unsigned value=*tracks;
    if((value&GRID_TEMPLATE_MASK)!=GRID_TEMPLATE_TAG)return 0;
    unsigned id=value&255u;
    if(!id || id>grid_map_count){*tracks=TB_CSS_GRID_UNSUPPORTED;return 0;}
    *tracks=grid_maps[id-1u].tracks;
    return id;
}

unsigned tb_css_grid_axis_size(unsigned map)
{
    return map && map<=grid_map_count?grid_maps[map-1u].count:0;
}

unsigned tb_css_grid_area_size(unsigned areas,int column)
{
    if(!areas || areas==TB_CSS_GRID_AREAS_NONE)return 0;
    if(areas>grid_area_count)return GRID_AREA_UNSUPPORTED;
    const GridAreaMap *map=grid_areas+areas-1u;
    return column?map->cols:map->rows;
}

static unsigned grid_template_areas(Part value)
{
    if(same(value,"none") || same(value,"initial") || same(value,"unset"))return TB_CSS_GRID_AREAS_NONE;
    if(same(value,"inherit") || same(value,"revert") || same(value,"revert-layer"))return GRID_AREA_UNSUPPORTED;
    const char *p=value.p,*end=p+value.n;
    unsigned prior_names=grid_name_count,result=0;
    GridAreaMap map={0};
    unsigned char cells[GRID_AREA_CELLS]={0};
    while(p<end){
        char quote=*p++;
        if(quote!='\'' && quote!='"')goto discard;
        if(map.rows==3)goto unsupported;
        unsigned cols=0;
        while(p<end && *p!=quote){
            if(ws(*p)){++p;continue;}
            if(cols==3)goto unsupported;
            if(*p=='.'){do{++p;}while(p<end && *p=='.');}
            else{
                const char *start=p;
                while(p<end && ident(*p))++p;
                if(p==start){
                    if(*p=='\\' || (unsigned char)*p>=128)goto unsupported;
                    goto discard;
                }
                unsigned name=grid_name((Part){start,(size_t)(p-start)});
                if(!name)goto unsupported;
                cells[map.rows*3u+cols]=(unsigned char)name;
                unsigned i=0;
                while(i<map.used && map.area[i].name!=name)++i;
                unsigned row=map.rows+1u,col=cols+1u;
                if(i==map.used){
                    map.area[map.used++]=(GridArea){(unsigned char)name,(unsigned char)((row<<4)|col),0};
                }else if(col<(map.area[i].start&15u)){
                    map.area[i].start=(unsigned char)((map.area[i].start&0xf0u)|col);
                }
                unsigned old_col=map.area[i].end&15u;
                map.area[i].end=(unsigned char)(((row+1u)<<4)|(old_col>col?old_col:col+1u));
            }
            ++cols;
        }
        if(p==end || !cols || (map.rows && cols!=map.cols))goto discard;
        ++p;
        map.cols=(unsigned char)cols;
        ++map.rows;
        while(p<end && ws(*p))++p;
    }
    if(!map.rows)goto discard;
    for(unsigned i=0;i<map.used;++i){
        const GridArea *area=map.area+i;
        for(unsigned row=(area->start>>4);row<(area->end>>4);++row){
            for(unsigned col=(area->start&15u);col<(area->end&15u);++col)
                if(cells[(row-1u)*3u+col-1u]!=area->name)goto discard;
        }
    }
    for(unsigned i=0;i<grid_area_count;++i){
        const GridAreaMap *old=grid_areas+i;
        if(old->rows==map.rows && old->cols==map.cols && old->used==map.used &&
           !memcmp(old->area,map.area,map.used*sizeof(map.area[0])))return i+1u;
    }
    if(grid_area_count<GRID_AREA_MAPS){grid_areas[grid_area_count]=map;return ++grid_area_count;}
unsupported:
    result=GRID_AREA_UNSUPPORTED;
discard:
    grid_name_count=prior_names;
    return result;
}

static unsigned grid_matching_lines(const GridLineMap *axis,const GridAreaMap *areas,const char *name,int column)
{
    unsigned matches=0;
    if(axis)for(unsigned i=0;i<axis->used;++i){
        const GridLineName *entry=axis->names+i;
        if(!strcmp(grid_names[entry->name-1u],name)){matches=entry->lines;break;}
    }
    if(areas){
        const char *suffix=strrchr(name,'-');
        if(!suffix)return matches;
        int end=!strcmp(suffix,"-end");
        if(!end && strcmp(suffix,"-start"))return matches;
        size_t n=(size_t)(suffix-name);
        for(unsigned i=0;i<areas->used;++i){
            const GridArea *area=areas->area+i;
            const char *key=grid_names[area->name-1u];
            if(strncmp(key,name,n) || key[n])continue;
            unsigned edges=end?area->end:area->start;
            unsigned pos=column?edges&15u:edges>>4;
            return matches|(1u<<(pos-1u));
        }
    }
    return matches;
}

static unsigned grid_named_line(unsigned map,unsigned area_map,unsigned line,int column,int end)
{
    if(!(line&GRID_NAMED_REFERENCE))return line;
    unsigned name=line&GRID_NAMED_ID_MASK;
    if(!name || name>grid_name_count)return TB_CSS_GRID_LINE_OTHER;
    const GridLineMap *axis=map && map<=grid_map_count?grid_maps+map-1u:NULL;
    const GridAreaMap *areas=area_map && area_map<=grid_area_count?grid_areas+area_map-1u:NULL;
    if(!axis && !areas)return TB_CSS_GRID_LINE_OTHER;
    const char *key=grid_names[name-1u];
    unsigned index=(line>>GRID_NAMED_SHIFT)&7u,matches=0;
    if(!index){
        char edge[sizeof(grid_names[0])+6];
        size_t n=strlen(key);
        memcpy(edge,key,n);
        strcpy(edge+n,end?"-end":"-start");
        matches=grid_matching_lines(axis,areas,edge,column);
        index=1;
    }
    if(!matches)matches=grid_matching_lines(axis,areas,key,column);
    int reverse=(line&GRID_NAMED_REVERSE)!=0;
    for(unsigned i=0;i<4;++i){
        unsigned pos=reverse?3u-i:i;
        if((matches&(1u<<pos)) && !--index)return pos+1u;
    }
    return TB_CSS_GRID_LINE_OTHER;
}

/* Zero rejects invalid syntax without erasing an earlier declaration. Valid
 * but unimplemented line names, spans and indices must still win cascade. */
static unsigned grid_line(Part value)
{
    if(same(value,"auto") || same(value,"initial") || same(value,"unset"))return GRID_LINE_AUTO;
    if(same(value,"inherit") || same(value,"revert") || same(value,"revert-layer"))return GRID_LINE_GLOBAL;
    const char *p=value.p,*end=p+value.n;
    unsigned span=0,index=0,negative=0;
    Part name={0};
    while(p<end){
        const char *q=scan(p,end," \t\r\n\f");
        Part token={p,(size_t)(q-p)};
        if(same(token,"span")){if(span++)return 0;}
        else{
            const char *number=p+(*p=='-' || *p=='+');
            const char *digits=number;
            unsigned n=0;
            while(digits<q && *digits>='0' && *digits<='9'){
                if(n<=TB_REPEAT_LINE_LIMIT)n=n*10u+(unsigned)(*digits-'0');
                ++digits;
            }
            if(digits==q && digits!=number){
                if(!n || index)return 0;
                negative=*p=='-';index=n;
            }else{
                if(name.n || !grid_ident(token) || grid_reserved(token))return 0;
                name=token;
            }
        }
        p=q;while(p<end && ws(*p))++p;
    }
    if(span){
        if(negative || (!index && !name.n))return 0;
        if(name.n || index>6)return TB_CSS_GRID_LINE_OTHER;
        return index>3?GRID_SPAN_EXTENDED+index-4:GRID_LINE_SPAN+index;
    }
    if(name.n){
        if(index>4)return TB_CSS_GRID_LINE_OTHER;
        unsigned id=grid_name(name);
        if(!id)return index?TB_CSS_GRID_LINE_OTHER:GRID_LINE_NAMED;
        return GRID_NAMED_REFERENCE|(negative?GRID_NAMED_REVERSE:0)|(index<<GRID_NAMED_SHIFT)|id;
    }
    if(index>TB_REPEAT_LINE_LIMIT)return TB_CSS_GRID_LINE_OTHER;
    if(negative)return GRID_LINE_NEGATIVE+index-1u;
    if(index>=8)return GRID_LINE_HIGH+index-8u;
    return index>4?GRID_LINE_EXTENDED+index-5:index;
}

static int grid_lines(Part value,unsigned lines[4],unsigned count)
{
    const char *end=value.p+value.n,*p=value.p;
    unsigned n=0,prior_names=grid_name_count;
    do{
        const char *slash=scan(p,end,"/");
        Part component=trim((Part){p,(size_t)(slash-p)});
        unsigned line=grid_line(component);
        if(!line || (slash!=end && n+1==count))goto invalid;
        if((line==GRID_LINE_GLOBAL || same(component,"initial") || same(component,"unset")) && (n || slash!=end))goto invalid;
        lines[n++]=line;
        if(slash==end)break;
        p=slash+1;
    }while(1);
    for(unsigned i=n;i<count;++i){
        unsigned from=lines[i<2?0:i-2];
        lines[i]=from==GRID_LINE_NAMED || from==GRID_LINE_GLOBAL ||
                 ((from&GRID_NAMED_REFERENCE) && !(from>>GRID_NAMED_SHIFT&7u))?from:GRID_LINE_AUTO;
    }
    return 1;
invalid:
    grid_name_count=prior_names;
    return 0;
}

unsigned tb_css_grid_range(unsigned start,unsigned end)
{
    if(start==GRID_LINE_AUTO)start=0;
    if(end==GRID_LINE_AUTO)end=0;
    if(start>GRID_LINE_SPAN+3 || end>GRID_LINE_SPAN+3 ||
       (start>=GRID_LINE_NAMED && start<=GRID_LINE_SPAN) ||
       (end>=GRID_LINE_NAMED && end<=GRID_LINE_SPAN))return TB_CSS_GRID_LINE_OTHER;
    if(start>GRID_LINE_SPAN && end>GRID_LINE_SPAN)end=0;
    if(start>GRID_LINE_SPAN || end>GRID_LINE_SPAN){
        unsigned span;
        if(end>GRID_LINE_SPAN){
            span=end-GRID_LINE_SPAN;
            if(start && start+span>4)return TB_CSS_GRID_LINE_OTHER;
        }else{
            span=start-GRID_LINE_SPAN;
            if(end && end<=span)return TB_CSS_GRID_LINE_OTHER;
            start=end?end-span:0;
        }
        return start|((span-1u)<<2);
    }
    if(!end || start==end)return start<4?start:TB_CSS_GRID_LINE_OTHER;
    if(!start)return end>1?end-1:TB_CSS_GRID_LINE_OTHER;
    if(end<start){unsigned swap=start;start=end;end=swap;}
    return start|((end-start-1u)<<2);
}

static unsigned grid_single_line(unsigned value)
{
    if(value==GRID_LINE_AUTO || value==GRID_LINE_SPAN+1)return 0;
    if(value>=GRID_LINE_EXTENDED && value<=GRID_LINE_EXTENDED+2)
        return value-GRID_LINE_EXTENDED+5;
    return value<5?value:TB_CSS_GRID_LINE_OTHER;
}

static unsigned fixed_repeat_span(unsigned value)
{
    if(value>GRID_LINE_SPAN && value<=GRID_LINE_SPAN+3)return value-GRID_LINE_SPAN;
    if(value>=GRID_SPAN_EXTENDED && value<=GRID_SPAN_EXTENDED+2)return value-GRID_SPAN_EXTENDED+4;
    return 0;
}

static unsigned repeat_line(unsigned value)
{
    unsigned span=fixed_repeat_span(value);
    if(span)return TB_REPEAT_LINE_SPAN+span-1u;
    if(value>=GRID_LINE_NEGATIVE && value<GRID_LINE_NEGATIVE+TB_REPEAT_LINE_LIMIT)
        return TB_REPEAT_LINE_NEGATIVE+value-GRID_LINE_NEGATIVE;
    if(value>=GRID_LINE_HIGH && value<GRID_LINE_NEGATIVE)
        return 8u+value-GRID_LINE_HIGH;
    return grid_single_line(value);
}

/* Relative line positions stay unresolved until the repetition count is known. */
unsigned tb_css_grid_repeat_lines(unsigned start,unsigned end)
{
    start=repeat_line(start);
    end=repeat_line(end);
    if(start==TB_CSS_GRID_LINE_OTHER || end==TB_CSS_GRID_LINE_OTHER)return TB_REPEAT_LINE_INVALID;
    return start|(end<<7);
}

unsigned tb_css_grid_single_row(unsigned start,unsigned end)
{
    start=grid_single_line(start);
    end=grid_single_line(end);
    if(start==TB_CSS_GRID_LINE_OTHER || end==TB_CSS_GRID_LINE_OTHER)return TB_CSS_GRID_LINE_OTHER;
    if(start && end && start!=end){
        if(end<start){unsigned swap=start;start=end;end=swap;}
        if(end!=start+1)return TB_CSS_GRID_LINE_OTHER;
    }else if(!start && end){
        if(end==1)return TB_CSS_GRID_LINE_OTHER;
        start=end-1;
    }
    return start<=6?start:TB_CSS_GRID_LINE_OTHER;
}

unsigned tb_css_grid_cell(unsigned start,unsigned end)
{
    /* The fixed-row path intentionally retains its single-cell grammar. */
    if(start>=GRID_LINE_NAMED || end>=GRID_LINE_NAMED)return TB_CSS_GRID_LINE_OTHER;
    unsigned range=tb_css_grid_range(start,end);
    return range<4?range:TB_CSS_GRID_LINE_OTHER;
}

unsigned tb_css_grid_position(unsigned map,unsigned areas,unsigned start,unsigned end,int column,int fixed)
{
    if((start|end)&GRID_NAMED_REFERENCE){
        start=grid_named_line(map,areas,start,column,0);
        end=grid_named_line(map,areas,end,column,1);
    }
    return fixed?tb_css_grid_cell(start,end):tb_css_grid_range(start,end);
}

static void grid_placement(TbSheet *s,TbDecl *d,Part value,unsigned imp,unsigned first,unsigned count,unsigned step)
{
    unsigned lines[4];
    if(variable_at(value)){
        unsigned expression=compile_expression(s,value,0);
        if(expression){
            /* The flags are local to these four properties in resolve_style. */
            unsigned flag=count==4?VAR_GAP_SHORTHAND:count==2?VAR_FLEX_SHORTHAND:0;
            for(unsigned i=0;i<count;++i)put_value(d,first+i*step,expression|flag,imp,1);
            return;
        }
        for(unsigned i=0;i<count;++i)lines[i]=TB_CSS_GRID_LINE_OTHER;
    }else if(!grid_lines(value,lines,count))return;
    for(unsigned i=0;i<count;++i)put(d,first+i*step,lines[i],imp);
}
static unsigned object_fit(Part value)
{
    if(same(value,"cover"))return TB_CSS_FIT_COVER;
    if(same(value,"contain"))return TB_CSS_FIT_CONTAIN;
    if(same(value,"none"))return TB_CSS_FIT_NONE;
    if(same(value,"scale-down"))return TB_CSS_FIT_SCALE_DOWN;
    return same(value,"fill") ||
           same(value,"initial") || same(value,"unset")?1u:0u;
}
enum { POS_CENTER, POS_X, POS_Y, POS_PERCENT, POS_LENGTH, POS_MATH };
#define POS_HALF (TB_IMAGE_POSITION_SCALE/2)
/* Collapse an expression to (percentage, pixels) in 16.16. Reach only
 * affine operators: min/max with a relative operand depends on the box. */
static int position_affine(unsigned id,int32_t *percent,int32_t *pixels)
{
    const MathNode *node=math_nodes+id-1;
    switch(node->op){
    case MATH_PX:*percent=0;*pixels=node->value;return 1;
    case MATH_PERCENT:*percent=node->value;*pixels=0;return 1;
    case MATH_ADD:case MATH_SUB:case MATH_MUL:case MATH_DIV:break;
    default:return 0;
    }
    int32_t p,x,q,y;
    if(!position_affine(node->left,&p,&x))return 0;
    if(node->op==MATH_MUL || node->op==MATH_DIV)q=y=math_nodes[node->right-1].value;
    else if(!position_affine(node->right,&q,&y))return 0;
    int64_t a=math_combine(node->op,p,q), b=math_combine(node->op,x,y);
    if(a<INT32_MIN || a>INT32_MAX || b<INT32_MIN || b>INT32_MAX)return 0;
    *percent=(int32_t)a;*pixels=(int32_t)b;return 1;
}
static int position_decimal(Part v,int *value,int *offset)
{
    if(v.n>127)return -1;
    MathInput input={v.p,v.p+v.n,0,1};
    unsigned id=math_term(&input,0);
    int32_t p,x;
    if(!id || input.p!=input.end || !position_affine(id,&p,&x) ||
       p<=-(int32_t)(TB_IMAGE_POSITION_BIAS*(CSS_MATH_ONE/10u)) ||
       p>=(int32_t)((TB_IMAGE_POSITION_BIAS+TB_IMAGE_POSITION_SCALE)*(CSS_MATH_ONE/10u)))return -1;
    int scaled=(int)(p*10+(p<0?-(int)(CSS_MATH_ONE/2):(int)(CSS_MATH_ONE/2)))/(int)CSS_MATH_ONE;
    /* Keep a symmetric 16-bit pixel range so right/bottom can negate it. */
    int step=(int)(CSS_MATH_ONE/TB_IMAGE_POSITION_SUBPIXEL);
    if(x<=-32768L*step+step/2 || x>=32768L*step-step/2)return -1;
    *offset=(x+(x<0?-step/2:step/2))/step;
    *value=scaled;
    return POS_MATH;
}
static int position_token(Part v,int *value,int *offset)
{
    if(same(v,"center")){*value=POS_HALF;return POS_CENTER;}
    if(same(v,"left")){*value=0;return POS_X;}
    if(same(v,"right")){*value=TB_IMAGE_POSITION_SCALE;return POS_X;}
    if(same(v,"top")){*value=0;return POS_Y;}
    if(same(v,"bottom")){*value=TB_IMAGE_POSITION_SCALE;return POS_Y;}
    if(v.n>6 && same((Part){v.p,5},"calc(") && v.p[v.n-1]==')')return position_decimal(v,value,offset);
    int negative=v.n && v.p[0]=='-';
    size_t i=v.n && (negative || v.p[0]=='+')?1:0;
    unsigned whole=0,fraction=0,nonzero=0;
    int digits=0;
    while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){
        whole=whole*10u+(unsigned)(v.p[i++]-'0');
        if(whole>=TB_IMAGE_POSITION_BIAS)return -1;
        digits=1;
    }
    if(i+1<v.n && v.p[i]=='.' && v.p[i+1]>='0' && v.p[i+1]<='9'){
        fraction=(unsigned)(v.p[++i]-'0');
        do{nonzero|=(unsigned)(v.p[i++]-'0');}while(i<v.n && v.p[i]>='0' && v.p[i]<='9');
        digits=1;
    }
    Part unit={v.p+i,v.n-i};
    if(!digits)return -1;
    if(same(unit,"%")){
        unsigned tenths=whole*(TB_IMAGE_POSITION_SCALE/100)+fraction;
        /* Leave room for end-edge normalization without aliasing a length. */
        if(tenths>=TB_IMAGE_POSITION_SCALE+TB_IMAGE_POSITION_BIAS)return -1;
        *value=negative?-(int)tenths:(int)tenths;
        return POS_PERCENT;
    }
    if(nonzero)return same(unit,"px")?position_decimal(v,value,offset):-1;
    if((unit.n && !same(unit,"px")) || (whole && !unit.n))return -1;
    if(!whole){*value=0;return POS_PERCENT;}
    *value=TB_IMAGE_POSITION_LENGTH|(negative?TB_IMAGE_POSITION_BIAS-whole:TB_IMAGE_POSITION_BIAS+whole);
    return POS_LENGTH;
}
static unsigned pack_position_axis(int position)
{
    if(position>=(int)TB_IMAGE_POSITION_LENGTH)return (unsigned)position;
    if(position>=0 && position<=(int)TB_IMAGE_POSITION_SCALE)return (unsigned)position+1;
    if(position<=-(int)TB_IMAGE_POSITION_BIAS || position>=(int)TB_IMAGE_POSITION_BIAS)return 0;
    return TB_IMAGE_POSITION_EXTENDED|(unsigned)(position+(int)TB_IMAGE_POSITION_BIAS);
}
static unsigned object_position(Part v)
{
    if(same(v,"initial") || same(v,"unset"))return TB_IMAGE_POSITION_CENTER;
    int axis[4],amount[4],offset[4]={0};unsigned count=0;
    const char *p=v.p,*end=v.p+v.n;
    while(p<end){
        if(count==4)return 0;
        const char *next=scan(p,end," \t\r\n\f");
        axis[count]=position_token((Part){p,(size_t)(next-p)},amount+count,offset+count);
        if(axis[count++]<0)return 0;
        p=next;while(p<end && ws(*p))++p;
    }
    if(!count)return 0;
    int value[2]={POS_HALF,POS_HALF},subpixel[2]={0};
    unsigned math=0;
    if(count<=2){
        int swap=axis[0]==POS_Y || (count==2 && axis[1]==POS_X);
        if(count==2 && swap && ((axis[0]!=POS_Y && axis[0]!=POS_CENTER) ||
                               (axis[1]!=POS_X && axis[1]!=POS_CENTER)))return 0;
        for(unsigned i=0;i<count;++i){
            unsigned slot=i^(unsigned)swap;
            value[slot]=amount[i];subpixel[slot]=offset[i];
            if(axis[i]==POS_MATH)math|=1u<<slot;
        }
    }else{
        /* Normalize right/bottom: slack - (slack * fraction + pixels). */
        unsigned seen=0,groups=0;
        for(unsigned i=0;i<count;){
            if(++groups>2)return 0;
            int side=axis[i],at=amount[i++];
            if(side==POS_CENTER)continue;
            if(side<POS_X || side>POS_Y)return 0;
            unsigned slot=side==POS_Y,bit=1u<<slot;
            if(seen&bit)return 0;
            seen|=bit;
            if(i<count && axis[i]>=POS_PERCENT){
                int p=amount[i];
                if(axis[i]==POS_LENGTH)at=p|(at?TB_IMAGE_POSITION_END:0);
                else{
                    if(axis[i]==POS_MATH){math|=bit;subpixel[slot]=at?-offset[i]:offset[i];}
                    at=at?(int)TB_IMAGE_POSITION_SCALE-p:p;
                }
                ++i;
            }
            value[slot]=at;
        }
        if(groups!=2)return 0;
    }
    unsigned packed[2];
    for(unsigned i=0;i<2;++i){
        if(math&(1u<<i)){
            if(value[i]<=-(int)TB_IMAGE_POSITION_BIAS || value[i]>=(int)TB_IMAGE_POSITION_BIAS)return 0;
            packed[i]=TB_IMAGE_POSITION_EXTENDED|(unsigned)(value[i]+(int)TB_IMAGE_POSITION_BIAS);
        }else packed[i]=pack_position_axis(value[i]);
        if(!packed[i])return 0;
    }
    uint32_t axes=packed[0]|(packed[1]<<16);
    uint32_t pixels=(uint16_t)subpixel[0]|((uint32_t)(uint16_t)subpixel[1]<<16);
    if(!pixels)return axes;
    for(unsigned i=0;i<object_position_count;++i)
        if(object_positions[i].axes==axes && object_positions[i].offset==pixels)return i+1;
    if(object_position_count==OBJECT_POSITIONS)return 0;
    object_positions[object_position_count].axes=axes;
    object_positions[object_position_count].offset=pixels;
    return ++object_position_count;
}

uint32_t tb_css_object_position(uint32_t axes,uint32_t *offset)
{
    *offset=0;
    if(!axes || axes>>16)return axes;
    if(axes>object_position_count)return 0;
    *offset=object_positions[axes-1].offset;
    return object_positions[axes-1].axes;
}
#undef POS_HALF
static unsigned align_content(Part value)
{
    if(same(value,"space-between"))return TB_ALIGN_CONTENT_BETWEEN;
    if(same(value,"space-around"))return TB_ALIGN_CONTENT_AROUND;
    if(same(value,"space-evenly"))return TB_ALIGN_CONTENT_EVENLY;
    if(same(value,"normal") || same(value,"stretch") || same(value,"initial") || same(value,"unset"))
        return TB_ALIGN_CONTENT_NORMAL;
    static const char *const positions[]={"center","start","end","flex-start","flex-end"};
    static const char *const other[]={"baseline","first baseline","last baseline","inherit","revert","revert-layer"};
    const char *space=scan(value.p,value.p+value.n," \t\r\n\f");
    Part modifier={value.p,(size_t)(space-value.p)};
    int unsafe=same(modifier,"unsafe"),qualified=unsafe || same(modifier,"safe");
    Part position=qualified?trim((Part){space,(size_t)(value.p+value.n-space)}):value;
    for(unsigned i=0;i<sizeof(positions)/sizeof(*positions);++i)
        if(same(position,positions[i]))return unsafe?TB_ALIGN_CONTENT_OTHER:TB_ALIGN_CONTENT_CENTER+i;
    if(qualified)return 0;
    for(unsigned i=0;i<sizeof(other)/sizeof(*other);++i)if(same(value,other[i]))return TB_ALIGN_CONTENT_OTHER;
    return 0;
}

static unsigned position_value(Part value)
{
    if(same(value,"absolute"))return TB_POSITION_ABSOLUTE;
    if(same(value,"fixed"))return TB_POSITION_FIXED;
    if(same(value,"relative"))return TB_POSITION_RELATIVE;
    if(same(value,"sticky"))return TB_POSITION_STICKY;
    if(same(value,"static") || same(value,"initial") || same(value,"unset"))return TB_POSITION_STATIC;
    return 0;
}

/* Only the all-zero physical shorthand participates in paint positioning. */
static unsigned zero_inset(Part value)
{
    const char *p=value.p,*end=p+value.n;
    unsigned count=0;
    while(p<end){
        const char *next=scan(p,end," \t\r\n\f");
        if(++count>4 || length((Part){p,(size_t)(next-p)},0,0)!=1)return 2;
        p=next;
        while(p<end && ws(*p))++p;
    }
    return count?1:2;
}

static int deferred_declaration(TbSheet *sheet,TbDecl *decl,Part key,Part value,unsigned important)
{
    static const struct { const char *name; unsigned prop; } properties[]={
        {"width",CSS_WIDTH},{"min-width",CSS_MIN_WIDTH},{"max-width",CSS_MAX_WIDTH},{"height",CSS_HEIGHT},{"min-height",CSS_MIN_HEIGHT},{"max-height",CSS_MAX_HEIGHT},
        {"flex-basis",CSS_FLEX_BASIS},{"flex-grow",CSS_GROW},{"flex-shrink",CSS_FLEX_SHRINK},{"row-gap",CSS_ROW_GAP},{"column-gap",CSS_GAP},{"order",CSS_ORDER},
        {"flex-direction",CSS_DIRECTION},{"flex-wrap",CSS_WRAP},{"align-content",CSS_ALIGN_CONTENT},
        {"grid-template-columns",CSS_GRID_TRACKS},{"grid-template-rows",CSS_GRID_ROWS},{"grid-template-areas",CSS_GRID_AREAS},
        {"grid-auto-columns",CSS_GRID_AUTO_COLUMNS},{"position",CSS_POSITION},{"inset",CSS_INSET},
        {"padding-left",CSS_PL},{"padding-right",CSS_PR},{"padding-top",CSS_PT},{"padding-bottom",CSS_PB},
        {"margin-left",CSS_ML},{"margin-right",CSS_MR},{"margin-top",CSS_MT},{"margin-bottom",CSS_MB},
        {"margin-block-start",CSS_MT},{"margin-block-end",CSS_MB},
        {"font-size",CSS_FONT_SIZE},{"line-height",CSS_LINE_HEIGHT},{"tab-size",CSS_TAB_SIZE},{"color",CSS_COLOR},
        {"background-color",CSS_BACKGROUND},{"border-color",CSS_BORDER_COLOR},
        {"clip",CSS_CLIP},{"clip-path",CSS_CLIP_PATH},{"float",CSS_FLOAT},{"clear",CSS_CLEAR},
        {"overflow-x",CSS_OVERFLOW_X},{"overflow-y",CSS_OVERFLOW_Y},{"list-style-type",CSS_LIST_TYPE},
        {"column-width",CSS_MULTI_WIDTH},{"column-count",CSS_MULTI_COUNT},{"column-span",CSS_MULTI_SPAN},
        {"object-fit",CSS_OBJECT_FIT},{"object-position",CSS_OBJECT_POSITION}
    };
    for(size_t i=0;i<sizeof(properties)/sizeof(properties[0]);++i){
        if(same(key,properties[i].name)){
            unsigned expression=compile_expression(sheet,value,0);
            put_value(decl,properties[i].prop,expression,important,1);
            return 1;
        }
    }
    return 0;
}

#define VAR_GAP_PAIR 0xffffu
static int deferred_gap(TbSheet *sheet,TbDecl *decl,Part value,unsigned important)
{
    const char *end=value.p+value.n,*split=scan(value.p,end," \t\r\n\f");
    Part row={value.p,(size_t)(split-value.p)};
    Part column=trim((Part){split,(size_t)(end-split)});
    if(!variable_at(row) && !variable_at(column))return 0;
    unsigned expression=compile_expression(sheet,row,0);
    if(expression && column.n){
        unsigned other=compile_expression(sheet,column,0);
        if(!other || sheet->expressions==TB_CSS_EXPRESSIONS)return 1;
        sheet->expression[sheet->expressions++]=(TbCssExpr){(unsigned short)expression,VAR_GAP_PAIR,(unsigned short)other,0};
        expression=sheet->expressions;
    }
    if(expression){
        put_value(decl,CSS_GAP,expression|VAR_GAP_SHORTHAND,important,1);
        put_value(decl,CSS_ROW_GAP,expression|VAR_GAP_SHORTHAND,important,1);
    }
    return 1;
}

static TbDecl declarations(TbSheet *s,const char *p,const char *e,int stage){TbDecl d={0};while(p<e){const char *q=scan(p,e,";"),*colon=memchr(p,':',(size_t)(q-p));
    if(colon){Part k=trim((Part){p,(size_t)(colon-p)}),v=trim((Part){colon+1,(size_t)(q-colon-1)});unsigned prop=0,val=0,imp=0;
        if(k.n>=8 && same((Part){k.p,5},"grid-")){
            Part alias={k.p+5,k.n-5};
            if(same(alias,"gap") || same(alias,"row-gap") || same(alias,"column-gap"))k=alias;
        }
        const char *bang=memchr(v.p,'!',v.n)?scan(v.p,v.p+v.n,"!"):v.p+v.n;
        if(bang<v.p+v.n && same(trim((Part){bang+1,(size_t)(v.p+v.n-bang-1)}),"important")){imp=1;v=trim((Part){v.p,(size_t)(bang-v.p)});}
        if(k.n>2 && k.p[0]=='-' && k.p[1]=='-'){
            if(stage)stage_variable(&d,k,v,imp);
            else custom_declaration(s,&d,k,v,imp);
        }
        else if((starts_variable(v) || ((math_function(v) || (starts_oklch(v) &&
                 (same(k,"color") || same(k,"background-color") || same(k,"border-color")))) && variable_at(v))) && deferred_declaration(s,&d,k,v,imp)){}
        else if(same(k,"color")){prop=CSS_COLOR;val=color(v);}
        else if(same(k,"background-color") || same(k,"background")){prop=CSS_BACKGROUND;val=color(v);}
        else if(same(k,"border-color")){prop=CSS_BORDER_COLOR;val=color(v);}
        else if(same(k,"border-radius")){
            /* One circular px radius. Saturate large pill values, not the input cursor. */
            size_t i=0;unsigned r=0;
            while(i<v.n && v.p[i]>='0' && v.p[i]<='9'){if(r<4096)r=r*10u+(unsigned)(v.p[i]-'0');++i;}
            prop=CSS_RADIUS;if(i && (same((Part){v.p+i,v.n-i},"px") || (!r && i==v.n)))val=r+1;
        }
        else if(same(k,"border-width")){prop=CSS_BORDER_WIDTH;val=length(v,0,0);}
        else if(same(k,"padding-top")){prop=CSS_PT;val=padding_length(v);}
        else if(same(k,"padding-bottom")){prop=CSS_PB;val=padding_length(v);}
        else if(same(k,"object-fit")){prop=CSS_OBJECT_FIT;val=object_fit(v);}
        else if(same(k,"object-position")){
            if(!variable_at(v) || !deferred_declaration(s,&d,k,v,imp)){
                prop=CSS_OBJECT_POSITION;val=object_position(v);
            }
        }
        else if(same(k,"font-size")){prop=CSS_FONT_SIZE;val=font_size(v);}
        else if(same(k,"line-height")){prop=CSS_LINE_HEIGHT;val=line_height(v);}
        else if(same(k,"tab-size")){prop=CSS_TAB_SIZE;val=tab_size(v);}
        else if(same(k,"font-weight")){prop=CSS_WEIGHT;val=font_weight(v);}
        else if(same(k,"white-space")){prop=CSS_SPACE;val=same(v,"pre-wrap")?CSS_PRE:same(v,"normal")?CSS_NORMAL:0;}
        else if(same(k,"display")){prop=CSS_DISPLAY;val=same(v,"none")?CSS_NONE:same(v,"block")?CSS_BLOCK:same(v,"inline")?CSS_INLINE:same(v,"flex")?CSS_FLEX:same(v,"grid")?CSS_GRID:0;}
        else if(same(k,"visibility")){prop=CSS_VISIBILITY;val=same(v,"hidden")?CSS_HIDDEN:same(v,"visible")?CSS_VISIBLE:0;}
        else if(same(k,"float") || same(k,"clear")){prop=same(k,"float")?CSS_FLOAT:CSS_CLEAR;val=float_side(v,prop==CSS_CLEAR);}
        else if(same(k,"overflow")){
            const char *end=v.p+v.n,*split=v.p;
            while(split<end && !ws(*split))++split;
            unsigned x=menu_overflow((Part){v.p,(size_t)(split-v.p)});
            put(&d,CSS_OVERFLOW_X,x,imp);prop=CSS_OVERFLOW_Y;
            val=split==end?x:menu_overflow(trim((Part){split,(size_t)(end-split)}));
        }
        else if(same(k,"overflow-x") || same(k,"overflow-y")){
            prop=same(k,"overflow-x")?CSS_OVERFLOW_X:CSS_OVERFLOW_Y; val=menu_overflow(v);
        }
        else if(same(k,"list-style") || same(k,"list-style-type")){
            prop=CSS_LIST_TYPE;val=same(v,"none")?CSS_NONE:CSS_NORMAL;
        }
        else if(same(k,"grid-template-columns")){
            if(!variable_at(v) || !deferred_declaration(s,&d,k,v,imp)){
                prop=CSS_GRID_TRACKS;val=grid_tracks(v);
            }
        }
        else if(same(k,"grid-template-rows")){
            if(!variable_at(v) || !deferred_declaration(s,&d,k,v,imp)){prop=CSS_GRID_ROWS;val=grid_rows(v);}
        }
        else if(same(k,"grid-template-areas")){
            if(!variable_at(v) || !deferred_declaration(s,&d,k,v,imp)){prop=CSS_GRID_AREAS;val=grid_template_areas(v);}
        }
        else if(same(k,"grid") || same(k,"grid-template")){
            if(same(k,"grid"))put(&d,CSS_GRID_AUTO_COLUMNS,1,imp);
            put(&d,CSS_GRID_AREAS,TB_CSS_GRID_AREAS_NONE,imp);
            put(&d,CSS_GRID_ROWS,TB_CSS_AUTO,imp);prop=CSS_GRID_TRACKS;val=TB_CSS_GRID_UNSUPPORTED;
        }
        else if(same(k,"align-items")){
            prop=CSS_ALIGN_ITEMS;
            val=same(v,"center") || same(v,"safe center")?TB_ALIGN_CENTER:
                same(v,"start")?TB_ALIGN_GRID_START:
                same(v,"normal") || same(v,"stretch") || same(v,"initial") || same(v,"unset")?TB_ALIGN_LEFT:TB_ALIGN_RIGHT;
        }
        else if(same(k,"align-content")){prop=CSS_ALIGN_CONTENT;val=align_content(v);}
        else if(same(k,"grid-auto-columns")){prop=CSS_GRID_AUTO_COLUMNS;val=grid_auto_columns(v);}
        else if(same(k,"grid-auto-flow") ||
                same(k,"grid-auto-rows") || same(k,"place-items") ||
                same(k,"justify-items") || same(k,"place-content")){
            prop=CSS_GRID_CONFIG;val=1;}
        else if(same(k,"grid-area"))grid_placement(s,&d,v,imp,CSS_GRID_ROW_START,4,1);
        else if(same(k,"grid-row"))grid_placement(s,&d,v,imp,CSS_GRID_ROW_START,2,2);
        else if(same(k,"grid-column"))grid_placement(s,&d,v,imp,CSS_GRID_COLUMN_START,2,2);
        else if(same(k,"grid-row-start"))grid_placement(s,&d,v,imp,CSS_GRID_ROW_START,1,1);
        else if(same(k,"grid-column-start"))grid_placement(s,&d,v,imp,CSS_GRID_COLUMN_START,1,1);
        else if(same(k,"grid-row-end"))grid_placement(s,&d,v,imp,CSS_GRID_ROW_END,1,1);
        else if(same(k,"grid-column-end"))grid_placement(s,&d,v,imp,CSS_GRID_COLUMN_END,1,1);
        else if(same(k,"place-self") || same(k,"justify-self") || same(k,"align-self")){
            prop=CSS_GRID_ITEM;val=1;}
        else if(same(k,"order")){prop=CSS_ORDER;val=item_order(v);}
        else if(same(k,"opacity")){prop=CSS_OPACITY;val=opacity(v);}
        else if(same(k,"clip")){prop=CSS_CLIP;val=clip_value(v,0);}
        else if(same(k,"clip-path")){prop=CSS_CLIP_PATH;val=clip_value(v,1);}
        else if(same(k,"position")){prop=CSS_POSITION;val=position_value(v);}
        else if(same(k,"inset")){prop=CSS_INSET;val=zero_inset(v);}
        else if(same(k,"top") || same(k,"right") || same(k,"bottom") || same(k,"left") ||
                (k.n>6 && same((Part){k.p,6},"inset-")) || same(k,"z-index") ||
                same(k,"transform") || same(k,"translate") || same(k,"rotate") || same(k,"scale") ||
                same(k,"filter") || same(k,"backdrop-filter") || same(k,"perspective") ||
                same(k,"contain") || same(k,"content-visibility") || same(k,"container-type") ||
                same(k,"will-change")){
            prop=CSS_POSITION_COMPLEX;val=1;
        }
        else if(same(k,"gap")){
            if(!deferred_gap(s,&d,v,imp)){
                const char *end=v.p+v.n,*split=scan(v.p,end," \t\r\n\f");
                unsigned row=gap_length((Part){v.p,(size_t)(split-v.p)});
                unsigned column=split==end?row:gap_length(trim((Part){split,(size_t)(end-split)}));
                put(&d,CSS_ROW_GAP,row && column?row:TB_CSS_AUTO,imp);
                prop=CSS_GAP;val=row && column?column:TB_CSS_AUTO;
            }
        }
        else if(same(k,"column-gap") || same(k,"row-gap")){
            prop=same(k,"row-gap")?CSS_ROW_GAP:CSS_GAP;
            val=gap_length(v);
            if(!val)val=TB_CSS_AUTO;
        }
        else if(same(k,"columns"))multi_shorthand(&d,v,imp);
        else if(same(k,"column-count")){prop=CSS_MULTI_COUNT;val=multi_count(v);}
        else if(same(k,"column-width")){prop=CSS_MULTI_WIDTH;val=multi_width(v);}
        else if(same(k,"column-span")){prop=CSS_MULTI_SPAN;val=same(v,"all")?2:same(v,"none")?1:0;}
        else if(same(k,"flex"))flex_shorthand(s,&d,v,imp);
        else if(same(k,"flex-flow"))flex_flow_shorthand(s,&d,v,imp);
        else if(same(k,"flex-grow")){prop=CSS_GROW;val=flex_factor(v,1);}
        else if(same(k,"flex-basis")){prop=CSS_FLEX_BASIS;val=flex_basis(v);}
        else if(same(k,"flex-shrink")){prop=CSS_FLEX_SHRINK;val=flex_factor(v,2);}
        else if(same(k,"min-width")){prop=CSS_MIN_WIDTH;val=flex_basis(v);}
        else if(same(k,"text-align")){prop=CSS_ALIGN;val=same(v,"left")?TB_ALIGN_LEFT:same(v,"center")?TB_ALIGN_CENTER:same(v,"right")?TB_ALIGN_RIGHT:0;}
        else if(same(k,"justify-content")){prop=CSS_JUSTIFY;val=same(v,"space-between")?TB_JUSTIFY_BETWEEN:
            same(v,"center")?TB_ALIGN_CENTER:
            same(v,"normal") || same(v,"stretch") || same(v,"start") || same(v,"left") || same(v,"flex-start")?TB_ALIGN_LEFT:TB_ALIGN_RIGHT;}
        else if(same(k,"flex-direction")){prop=CSS_DIRECTION;val=flex_axis(v,0);}
        else if(same(k,"flex-wrap")){prop=CSS_WRAP;val=flex_axis(v,1);}
        else if(same(k,"width")){prop=CSS_WIDTH;val=sized_length(v,1,1);}
        else if(same(k,"height")){prop=CSS_HEIGHT;val=sized_length(v,1,1);}
        else if(same(k,"min-height")){prop=CSS_MIN_HEIGHT;val=sized_length(v,1,1);}
        else if(same(k,"max-height")){prop=CSS_MAX_HEIGHT;val=max_height_guard(v);}
        else if(same(k,"box-sizing")){prop=CSS_SIZING;val=same(v,"border-box")?2:same(v,"content-box")?1:0;}
        else if(same(k,"max-width")){prop=CSS_MAX_WIDTH;val=same(v,"none")?TB_CSS_AUTO:sized_length(v,1,0);}
        else if(same(k,"margin-left") || same(k,"margin-right")){prop=same(k,"margin-left")?CSS_ML:CSS_MR;val=length(v,1,1);}
        else if(same(k,"margin-top") || same(k,"margin-block-start")){prop=CSS_MT;val=length(v,1,1);}
        else if(same(k,"margin-bottom") || same(k,"margin-block-end")){prop=CSS_MB;val=length(v,1,1);}
        else if(same(k,"padding-left") || same(k,"padding-right")){prop=same(k,"padding-left")?CSS_PL:CSS_PR;val=padding_length(v);}
        else if(same(k,"padding"))padding_shorthand(s,&d,v,imp);
        else if(same(k,"margin"))margins(&d,v,0,imp);
        else if(same(k,"margin-block"))margins(&d,v,1,imp);
        put(&d,prop,val,imp);}
    p=q<e?q+1:e;}return d;}
static unsigned bucket(unsigned kind,Part s){unsigned h=kind+1;for(size_t i=0;i<s.n;++i)h=h*33u+(unsigned char)s.p[i];return h%64;}
static int name(Part *value,char *out,size_t capacity,int fold)
{
    size_t length=0,at=0;
    while(at<value->n){
        if(!ident(value->p[at]))break;
        if(length+1==capacity)return 0;
        out[length++]=fold?(char)lower((unsigned char)value->p[at]):value->p[at];
        ++at;
    }
    out[length]=0;
    value->p+=at;
    value->n-=at;
    return (int)length;
}

static int key_start(char c)
{
    return (c>='a' && c<='z') || (c>='A' && c<='Z') || c=='_' || c=='\\';
}

static int selector_key(TbSheet *sheet,Part *value,unsigned short *key,unsigned char *length)
{
    char buffer[TB_CSS_KEY_MAX];
    const char *p=value->p,*end=p+value->n;
    if(p==end || (!key_start(*p) && !(*p=='-' && end-p>=2 && (p[1]=='-' || key_start(p[1])))))return 0;
    unsigned n=0;
    while(p<end){
        unsigned c=(unsigned char)*p;
        if(ident(*p))++p;
        else if(c=='\\'){
            if(p+1==end)return 0;
            p=css_escape(p+1,end,&c);
            /* Class/ID keys are exact ASCII bytes here, not CSS source. */
            if(c<0x21 || c>0x7e)return 0;
        }else break;
        if(n==sizeof(buffer))return 0;
        buffer[n++]=(char)c;
    }
    if(!n || n>TB_CSS_KEY_BYTES-sheet->key_bytes)return 0;
    *value=(Part){p,(size_t)(end-p)};
    *key=(unsigned short)sheet->key_bytes;
    *length=(unsigned char)n;
    memcpy(sheet->keys+sheet->key_bytes,buffer,n);
    sheet->key_bytes+=n;
    return 1;
}

static Part step_key(const TbSheet *sheet,const TbCssStep *step)
{
    if(step->kind==TAG)return (Part){step->tag,strlen(step->tag)};
    return (Part){sheet->keys+step->key,step->key_length};
}

/* One fixed per-document filter; collisions keep a rule for normal matching.
 * Only selector atoms with positive requirements enter the rejection test. */
static uint32_t presence_hash(unsigned kind,Part key)
{
    uint32_t h=2166136261u ^ kind;
    for(size_t i=0;i<key.n;++i)h=(h^(unsigned char)key.p[i])*16777619u;
    return h;
}
static unsigned presence_slot(uint32_t hash)
{
    return hash & (TB_CSS_PRESENCE_BYTES*8u-1u);
}
static void presence_mark(TbCssPresence *presence,unsigned kind,Part key)
{
    uint32_t hash=presence_hash(kind,key);
    unsigned a=presence_slot(hash),b=presence_slot((hash>>16)^(hash>>7));
    presence->bits[a>>3]|=(unsigned char)(1u<<(a&7));
    presence->bits[b>>3]|=(unsigned char)(1u<<(b&7));
}
static int presence_has(const TbCssPresence *presence,unsigned kind,Part key)
{
    uint32_t hash=presence_hash(kind,key);
    unsigned a=presence_slot(hash),b=presence_slot((hash>>16)^(hash>>7));
    return (presence->bits[a>>3] & (1u<<(a&7))) && (presence->bits[b>>3] & (1u<<(b&7)));
}
void tb_css_presence_add(TbCssPresence *presence,const char *tag,const char *id,size_t ni,
                         const char *classes,size_t nc)
{
    presence_mark(presence,TAG,(Part){tag,strlen(tag)});
    if(ni && ni<=TB_CSS_KEY_MAX)presence_mark(presence,ID_KEY,(Part){id,ni});
    for(size_t i=0;i<nc;){
        while(i<nc && ws(classes[i]))++i;
        size_t start=i;
        while(i<nc && !ws(classes[i]))++i;
        if(i>start && i-start<=TB_CSS_KEY_MAX)presence_mark(presence,CLASS_KEY,(Part){classes+start,i-start});
    }
}
static int selector_possible(const TbSheet *s,const TbCssStep *steps,unsigned count)
{
    if(!s->presence)return 1;
    for(unsigned i=0;i<count;++i){
        const TbCssStep *step=steps+i;
        if(step->tag[0] && !presence_has(s->presence,TAG,(Part){step->tag,strlen(step->tag)}))return 0;
        if(step->kind!=TAG && !presence_has(s->presence,step->kind,step_key(s,step)))return 0;
        if(step->extra_length && !presence_has(s->presence,CLASS_KEY,
           (Part){s->keys+step->extra_class,step->extra_length}))return 0;
    }
    return 1;
}

/* Four compounds can have at most four type and twenty-four class/attribute/state
 * components. Keep those in separate fields so neither can carry into the
 * next specificity component, and all ranks still fit below inline. */
enum { SPEC_CLASS=8, SPEC_ID=256 };
static int compound_key(TbSheet *sheet,Part text,TbCssStep *step,unsigned short *specificity)
{
    step->tag[0]=0;
    step->extra_length=0;
    step->kind=TAG;
    if(!text.n)return 1;
    if(*text.p=='*'){++text.p;--text.n;}
    else if(*text.p!='.' && *text.p!='#'){
        if(!name(&text,step->tag,sizeof(step->tag),1))return 0;
        ++*specificity;
    }
    if(!text.n)return 1;
    char prefix=*text.p++;--text.n;
    if(prefix!='.' && prefix!='#')return 0;
    step->kind=prefix=='.'?CLASS_KEY:ID_KEY;
    *specificity+=prefix=='.'?SPEC_CLASS:SPEC_ID;
    if(!selector_key(sheet,&text,&step->key,&step->key_length))return 0;
    if(!text.n)return 1;
    prefix=*text.p++;--text.n;
    if(prefix=='.'){
        *specificity+=SPEC_CLASS;
        return selector_key(sheet,&text,&step->extra_class,&step->extra_length) && !text.n;
    }
    if(prefix!='#' || step->kind!=CLASS_KEY)return 0;
    step->extra_class=step->key;
    step->extra_length=step->key_length;
    step->kind=ID_KEY;
    *specificity+=SPEC_ID;
    return selector_key(sheet,&text,&step->key,&step->key_length) && !text.n;
}
static int compile_attribute(Part text,TbCssAttrRule *rule)
{
    text=trim(text);
    if(!text.n || (text.p[0]>='0' && text.p[0]<='9') ||
       (text.p[0]=='-' && text.n>1 && text.p[1]>='0' && text.p[1]<='9'))return 0;
    if(!name(&text,rule->name,sizeof(rule->name),1) || !strcmp(rule->name,"-"))return 0;
    rule->name_len=(unsigned char)strlen(rule->name);
    text=trim(text);
    rule->length=rule->fold=0;
    rule->op=ATTR_PRESENT;
    if(!text.n)return 1;
    unsigned op=ATTR_EQUAL;
    if(*text.p!='='){
        const char *ops="~|^$*";
        const char *pos=strchr(ops,*text.p);
        if(!pos || !*pos || text.n<2 || text.p[1]!='=')return 0;
        op=ATTR_WORD+(unsigned)(pos-ops);
        ++text.p;--text.n;
    }
    text=trim((Part){text.p+1,text.n-1});
    if(!text.n)return 0;
    const char *start=text.p;
    size_t length=0;
    if(*start=='\'' || *start=='"'){
        const char *end;
        char quote=*start++;
        for(end=start;end<text.p+text.n && *end!=quote;++end){
            if(*end=='\\' || *end=='\r' || *end=='\n' || *end=='\f')return 0;
        }
        if(end==text.p+text.n)return 0;
        length=(size_t)(end-start);
        text=(Part){end+1,(size_t)(text.p+text.n-end-1)};
    }else{
        while(length<text.n && ident(start[length]))++length;
        if(!length || (start[0]>='0' && start[0]<='9') ||
           (start[0]=='-' && (length==1 || (start[1]>='0' && start[1]<='9'))))return 0;
        text=(Part){text.p+length,text.n-length};
    }
    if(length>=sizeof(rule->value))return 0;
    /* Common HTML enumerated attributes use ASCII-insensitive values. */
    rule->fold=(unsigned char)(!strcmp(rule->name,"type") || !strcmp(rule->name,"rel") ||
        !strcmp(rule->name,"dir") || !strcmp(rule->name,"lang") || !strcmp(rule->name,"method"));
    text=trim(text);
    if(text.n){
        if(same(text,"i"))rule->fold=1;
        else if(same(text,"s"))rule->fold=0;
        else return 0;
    }
    rule->op=(unsigned char)op;
    rule->length=(unsigned char)length;
    memcpy(rule->value,start,length);
    return 1;
}

static const char *append_attribute(TbSheet *sheet,TbCssStep *step,const char *open,const char *end)
{
    const char *close=scan(open+1,end,"]");
    if(close==end || sheet->attributes==TB_CSS_ATTR_RULES || step->attribute_count==TB_CSS_ATTR_PER_STEP ||
       !compile_attribute((Part){open+1,(size_t)(close-open-1)},&sheet->attribute[sheet->attributes]))return NULL;
    ++sheet->attributes;
    ++step->attribute_count;
    return close+1;
}

/* A root test or a single attribute conjunction; no specificity for either. */
static const char *where_condition(TbSheet *sheet,TbCssStep *step,const char *open,const char *end)
{
    if(end-open<7 || !same((Part){open,7},":where("))return NULL;
    const char *close=scan(open+7,end,")");
    if(close==end)return NULL;
    Part test=trim((Part){open+7,(size_t)(close-open-7)});
    if(same(test,":root")){
        if(step->required_state&STEP_ROOT)return NULL;
        step->required_state|=STEP_ROOT;
        return close+1;
    }
    if(!test.n)return NULL;
    const char *p=test.p,*limit=p+test.n;
    while(p<limit){
        if(*p!='[')return NULL;
        p=append_attribute(sheet,step,p,limit);
        if(!p)return NULL;
    }
    return close+1;
}

static int compound(TbSheet *sheet,Part text,TbCssStep *step,unsigned short *specificity)
{
    step->attribute=0;
    step->attribute_count=0;
    const char *end=text.p+text.n;
    const char *open=scan(text.p,end,"[:");
    if(open==end)return compound_key(sheet,text,step,specificity);
    char key[32+2*(TB_CSS_KEY_MAX+2)];
    size_t used=0;
    unsigned short attr_start=(unsigned short)(sheet->attributes+1);
    for(;;){
        size_t n=(size_t)(open-text.p);
        if(n>sizeof(key)-used)return 0;
        memcpy(key+used,text.p,n);
        used+=n;
        if(open==end)break;
        if(*open=='['){
            text.p=append_attribute(sheet,step,open,end);
            *specificity+=SPEC_CLASS;
        }else if(end-open>=5 && same((Part){open,5},":open")){
            if(step->required_state&STEP_OPEN)return 0;
            step->required_state|=STEP_OPEN;
            *specificity+=SPEC_CLASS;
            text.p=open+5;
        }else if(end-open>=5 && same((Part){open,5},":root")){
            if(step->required_state&STEP_ROOT)return 0;
            step->required_state|=STEP_ROOT;
            *specificity+=SPEC_CLASS;
            text.p=open+5;
        }else text.p=where_condition(sheet,step,open,end);
        if(!text.p)return 0;
        if(text.p<end && !strchr("[:.#",*text.p))return 0;
        open=scan(text.p,end,"[:");
    }
    if(step->attribute_count)step->attribute=attr_start;
    if(!compound_key(sheet,(Part){key,used},step,specificity))return 0;
    /* Only native details currently supplies :open. When no type was
     * written, index by details instead of visiting a bare :open on every
     * element. The inferred type does not change selector specificity. */
    if(!step->tag[0]){
        if(step->required_state&STEP_ROOT)memcpy(step->tag,"html",sizeof("html"));
        else if(step->required_state&STEP_OPEN)memcpy(step->tag,"details",sizeof("details"));
    }
    return 1;
}
static int selector(TbSheet *sheet,Part x,TbCssRule *r,TbCssStep steps[TB_CSS_STEPS])
{
    x=trim(x);r->count=r->specificity=0;
    while(x.n){size_t n=(size_t)(scan(x.p,x.p+x.n," \t\r\n\f>+~")-x.p);
        if(!n || r->count==TB_CSS_STEPS || !compound(sheet,(Part){x.p,n},steps+r->count,&r->specificity))return 0;
        TbCssStep *step=steps+r->count++;x=trim((Part){x.p+n,x.n-n});
        step->relation=!x.n?DESCENDANT:*x.p=='>'?CHILD:*x.p=='+'?ADJACENT:*x.p=='~'?FOLLOWING:DESCENDANT;
        if(step->relation!=DESCENDANT){x=trim((Part){x.p+1,x.n-1});if(!x.n)return 0;}}
    return r->count!=0;
}
static Part media_word(Part *query)
{
    size_t n=0;
    while(n<query->n && ident(query->p[n]))++n;
    Part word={query->p,n};
    *query=trim((Part){query->p+n,query->n-n});
    return word;
}

/* Layout uses an integer viewport. A fractional threshold needs only its
 * integral part and whether the fraction is nonzero for an exact comparison. */
static int media_px_compare(Part value, unsigned width, int *comparison)
{
    size_t i = 0;
    unsigned whole = 0;
    int digits = 0, fraction = 0, negative = 0;
    if (i < value.n && (value.p[i] == '-' || value.p[i] == '+'))
        negative = value.p[i++] == '-';
    while (i < value.n && value.p[i] >= '0' && value.p[i] <= '9') {
        unsigned digit = (unsigned)(value.p[i++] - '0');
        if (whole > (UINT_MAX - digit) / 10u) return 0;
        whole = whole * 10u + digit;
        digits = 1;
    }
    if (i + 1 < value.n && value.p[i] == '.' &&
        value.p[i+1] >= '0' && value.p[i+1] <= '9') {
        ++i;
        while (i < value.n && value.p[i] >= '0' && value.p[i] <= '9') {
            fraction |= value.p[i++] != '0';
            digits = 1;
        }
    }
    Part unit = {value.p + i, value.n - i};
    if (!digits || (!same(unit,"px") && (unit.n || whole || fraction))) return 0;
    if (negative && (whole || fraction)) *comparison = 1;
    else if (width < whole || (width == whole && fraction)) *comparison = -1;
    else *comparison = width > whole;
    return 1;
}

/* Media queries use the initial font size for em and rem. The reader's
 * document typography does not participate in breakpoint evaluation. */
#define MEDIA_INITIAL_FONT 16u
#define MEDIA_SCALE INT64_C(1000000000)
#define MEDIA_CALC_DEPTH 4u
#define MEDIA_CALC_TERMS 16u

static int media_length_atom(const char **cursor,const char *end,int64_t *out)
{
    const char *p=*cursor;
    unsigned whole=0;
    unsigned fraction=0,place=(unsigned)MEDIA_SCALE/10u;
    int negative=0,digits=0;
    if(p<end && (*p=='-' || *p=='+'))negative=*p++=='-';
    while(p<end && *p>='0' && *p<='9'){
        unsigned digit=(unsigned)(*p++-'0');
        if(whole>(UINT_MAX-digit)/10u)return 0;
        whole=whole*10u+digit;
        digits=1;
    }
    if(end-p>=2 && *p=='.' && p[1]>='0' && p[1]<='9'){
        ++p;
        while(p<end && *p>='0' && *p<='9'){
            unsigned digit=(unsigned)(*p++-'0');
            if(!place && digit)return 0;
            fraction+=digit*place;
            place/=10u;
        }
        digits=1;
    }
    if(!digits)return 0;
    const char *unit=p;
    while(p<end && lower((unsigned char)*p)>='a' && lower((unsigned char)*p)<='z')++p;
    Part suffix={unit,(size_t)(p-unit)};
    unsigned factor;
    if(same(suffix,"px"))factor=1;
    else if(same(suffix,"rem") || same(suffix,"em"))factor=MEDIA_INITIAL_FONT;
    else return 0;
    int64_t value=(int64_t)whole*MEDIA_SCALE+fraction;
    if(value>INT64_MAX/(int64_t)factor)return 0;
    value*=factor;
    *out=negative?-value:value;
    *cursor=p;
    return 1;
}

static int media_calc_term(const char **cursor,const char *end,unsigned depth,unsigned *terms,int64_t *out)
{
    const char *p=*cursor;
    int function=end-p>=5 && same((Part){p,5},"calc(");
    if(function || (depth && p<end && *p=='(')){
        if(depth==MEDIA_CALC_DEPTH)return 0;
        p+=function?5:1;
        while(p<end && ws(*p))++p;
        int64_t total;
        if(!media_calc_term(&p,end,depth+1,terms,&total))return 0;
        for(;;){
            const char *after_term=p;
            while(p<end && ws(*p))++p;
            if(p==end)return 0;
            if(*p==')'){
                *cursor=p+1;
                *out=total;
                return 1;
            }
            if(p==after_term || end-p<2 || (*p!='+' && *p!='-') || !ws(p[1]))return 0;
            int subtract=*p++=='-';
            while(p<end && ws(*p))++p;
            int64_t next;
            if(!media_calc_term(&p,end,depth+1,terms,&next))return 0;
            if(subtract){
                if(next==INT64_MIN)return 0;
                next=-next;
            }
            if((next>0 && total>INT64_MAX-next) || (next<0 && total<INT64_MIN-next))return 0;
            total+=next;
        }
    }
    if(!*terms)return 0;
    --*terms;
    return media_length_atom(cursor,end,out);
}

static int media_length_compare(Part value,unsigned width,int *comparison)
{
    if(media_px_compare(value,width,comparison))return 1;
    const char *cursor=value.p,*end=value.p+value.n;
    unsigned terms=MEDIA_CALC_TERMS;
    int64_t threshold;
    if(!media_calc_term(&cursor,end,0,&terms,&threshold) || cursor!=end)return 0;
    int64_t viewport=(int64_t)width*MEDIA_SCALE;
    *comparison=viewport>threshold?1:viewport<threshold?-1:0;
    return 1;
}

enum { MEDIA_LT = 1, MEDIA_LE, MEDIA_EQ, MEDIA_GE, MEDIA_GT };
static const char *media_operator(const char *p, const char *end, unsigned *op)
{
    const char *at = scan(p,end,"<>=");
    if (at == end) { *op = 0; return at; }
    if (*at == '=') { *op = MEDIA_EQ; return at + 1; }
    int inclusive = at + 1 < end && at[1] == '=';
    *op = *at == '<' ? (inclusive ? MEDIA_LE : MEDIA_LT) : (inclusive ? MEDIA_GE : MEDIA_GT);
    return at + 1 + inclusive;
}

static int media_compare(int order, unsigned op, int reverse)
{
    if (reverse) order = -order;
    switch (op) {
    case MEDIA_LT: return order < 0;
    case MEDIA_LE: return order <= 0;
    case MEDIA_EQ: return order == 0;
    case MEDIA_GE: return order >= 0;
    case MEDIA_GT: return order > 0;
    default: return 0;
    }
}

/* TimeBridge's two native themes are light. Online layout uses the normal
 * Win98 desktop mouse profile, not the host DPI or the guest's color depth. */
static const char *media_desktop_value(Part key)
{
    if(same(key,"prefers-color-scheme"))return "light";
    if(same(key,"hover") || same(key,"any-hover"))return "hover";
    if(same(key,"pointer") || same(key,"any-pointer"))return "fine";
    return NULL;
}

static int media_feature(Part feature, unsigned width)
{
    const char *end = feature.p + feature.n;
    const char *colon = scan(feature.p,end,":");
    int comparison;
    if (colon != end) {
        Part key = trim((Part){feature.p,(size_t)(colon-feature.p)});
        Part value = trim((Part){colon+1,(size_t)(end-colon-1)});
        if (same(key,"min-width")) return media_length_compare(value,width,&comparison) && comparison >= 0;
        if (same(key,"max-width")) return media_length_compare(value,width,&comparison) && comparison <= 0;
        if (same(key,"width")) return media_length_compare(value,width,&comparison) && comparison == 0;
        const char *value_name=media_desktop_value(key);
        return value_name && same(value,value_name);
    }
    unsigned first, second;
    const char *middle = media_operator(feature.p,end,&first);
    if (!first) return media_desktop_value(trim(feature))!=NULL;
    const char *right = media_operator(middle,end,&second);
    size_t op_size = first == MEDIA_LE || first == MEDIA_GE ? 2u : 1u;
    Part left = trim((Part){feature.p,(size_t)(middle-op_size-feature.p)});
    if (!second) {
        Part other = trim((Part){middle,(size_t)(end-middle)});
        if (same(left,"width"))
            return media_length_compare(other,width,&comparison) && media_compare(comparison,first,0);
        return same(other,"width") && media_length_compare(left,width,&comparison) &&
               media_compare(comparison,first,1);
    }
    if (first == MEDIA_EQ || second == MEDIA_EQ || (first < MEDIA_EQ) != (second < MEDIA_EQ))
        return 0;
    op_size = second == MEDIA_LE || second == MEDIA_GE ? 2u : 1u;
    Part name = trim((Part){middle,(size_t)(right-op_size-middle)});
    Part upper = trim((Part){right,(size_t)(end-right)});
    return same(name,"width") && media_length_compare(left,width,&comparison) &&
           media_compare(comparison,first,1) && media_length_compare(upper,width,&comparison) &&
           media_compare(comparison,second,0);
}

static int media_query(Part query,unsigned width)
{
    if(!query.n)return 0;
    if(*query.p!='('){
        Part type=media_word(&query);
        int only=same(type,"only");
        if(only){
            if(!query.n || !ws(type.p[type.n]))return 0;
            type=media_word(&query);
        }
        if(!same(type,"screen") && !same(type,"all"))return 0;
        if(!query.n)return 1;
        if(!ws(type.p[type.n]))return 0;
        Part join=media_word(&query);
        if(!same(join,"and") || !query.n || !ws(join.p[join.n]))return 0;
    }
    for(;;){
        if(!query.n || *query.p!='(')return 0;
        const char *end=query.p+query.n;
        const char *close=scan(query.p+1,end,")");
        if(close==end)return 0;
        Part feature={query.p+1,(size_t)(close-query.p-1)};
        if (!media_feature(feature,width)) return 0;
        query=trim((Part){close+1,(size_t)(query.p+query.n-close-1)});
        if(!query.n)return 1;
        Part join=media_word(&query);
        if(!same(join,"and") || !query.n || !ws(join.p[join.n]))return 0;
    }
}

int tb_css_media_matches(const char *source,size_t n,unsigned width)
{
    const char *end=source+n;
    for(const char *p=source;p<end;){
        const char *comma=scan(p,end,",");
        if(media_query(trim((Part){p,(size_t)(comma-p)}),width))return 1;
        p=comma==end?end:comma+1;
    }
    return 0;
}

static void index_rule(TbSheet *s,unsigned i)
{
    TbCssRule *r=s->rules+i;
    for(unsigned k=0;k<r->count;++k){
        TbCssStep *step=s->steps+r->first+k;
        Part key=step_key(s,step);
        if(step->attribute){
            const TbCssAttrRule *attr=s->attribute+step->attribute-1;
            key=(Part){attr->name,attr->name_len};
        }
        unsigned h=bucket(step->attribute?ATTR_KEY:step->kind,key);
        for(unsigned a=0;a<step->attribute_count;++a){
            unsigned at=step->attribute+a;
            TbCssAttrRule *attr=&s->attribute[at-1];
            unsigned h_attr=bucket(ATTR_KEY,(Part){attr->name,attr->name_len});
            attr->next=s->attribute_heads[h_attr];s->attribute_heads[h_attr]=(unsigned short)at;
        }
        if(k+1<r->count){
            unsigned bit=r->prefix+k;uint32_t mask=1u<<(bit%32);
            if(step->relation==DESCENDANT)s->propagate.bits[bit/32]|=mask;
            else if(step->relation>=ADJACENT){
                if(s->siblings<bit/32+1)s->siblings=bit/32+1;
                s->sibling_mask.bits[bit/32]|=mask;
                if(step->relation==FOLLOWING)s->following.bits[bit/32]|=mask;
            }
        }
        step->next=s->buckets[h];s->buckets[h]=(unsigned short)(1+i*TB_CSS_STEPS+k);
    }
}
static void sheet_rule(TbSheet *s,const char *head,const char *open,const char *close,unsigned layer)
{
    unsigned first=s->count,first_step=s->step_count,first_prefix=s->prefixes;
    unsigned first_attribute=s->attributes,first_key=s->key_bytes;
    /* Validate the whole group, including arms that are absent on this page.
     * Dropping a valid arm is safe; salvaging an unsupported group is not. */
    const char *a=head;
    for(;;){
        const char *b=scan(a,open,",");
        Part arm=trim((Part){a,(size_t)(b-a)});
        /* A bare :host is valid but cannot match in this document tree.
         * Do not discard :root or other valid arms that share its declarations. */
        if(same(arm,":host")){
            if(b==open)break;
            a=b+1;
            continue;
        }
        unsigned attributes=s->attributes,keys=s->key_bytes;
        TbCssRule candidate={.layer=(unsigned char)layer};
        TbCssStep steps[TB_CSS_STEPS]={0};
        if(!selector(s,arm,&candidate,steps))goto discard;
        if(selector_possible(s,steps,candidate.count)){
            if(s->count==TB_CSS_RULES || candidate.count>TB_CSS_STEP_CAP-s->step_count ||
               candidate.count-1u>TB_CSS_PREFIX_CAP-s->prefixes)goto discard;
            candidate.first=(unsigned short)s->step_count;
            memcpy(s->steps+s->step_count,steps,candidate.count*sizeof(*steps));
            s->step_count+=candidate.count;s->prefixes+=candidate.count-1u;
            s->rules[s->count++]=candidate;
        }else{
            s->attributes=attributes;
            s->key_bytes=keys;
        }
        if(b==open)break;
        a=b+1;
    }
    if(s->count==first)return;
    unsigned customs=s->customs,expressions=s->expressions,values=s->value_bytes;
    TbDecl d=declarations(s,open+1,close,1);
    unsigned prop=0;while(prop<CSS_PROPS && !d.value[prop])++prop;
    if(prop<CSS_PROPS || d.custom){
        for(unsigned i=first;i<s->count;++i)s->rules[i].decl=d;
        return;
    }
    s->customs=customs;s->expressions=expressions;s->value_bytes=values;
 discard:
    s->count=first;s->step_count=first_step;s->prefixes=first_prefix;
    s->attributes=first_attribute;s->key_bytes=first_key;
}
/* Flat author layers: first occurrence sets order across all inputs.
 * Never treat an unsupported layer as unlayered. */
static unsigned sheet_layer(TbSheet *s,Part name)
{
    if(name.n){
        if(name.n>sizeof(s->layer[0].name) || !ident(*name.p) ||
           (*name.p>='0' && *name.p<='9') || (*name.p=='-' &&
           (name.n==1 || (name.p[1]>='0' && name.p[1]<='9'))))return 0;
        for(size_t i=1;i<name.n;++i)if(!ident(name.p[i]))return 0;
        if(same(name,"initial") || same(name,"inherit") || same(name,"unset") ||
           same(name,"revert") || same(name,"revert-layer") || same(name,"default"))return 0;
        for(unsigned i=0;i<s->layer_count;++i)
            if(name.n==s->layer[i].length && !memcmp(name.p,s->layer[i].name,name.n))return i+1;
    }
    if(s->layer_count==TB_CSS_LAYERS)return 0;
    TbCssLayer *layer=s->layer+s->layer_count++;
    layer->length=(unsigned char)name.n;
    if(name.n)memcpy(layer->name,name.p,name.n);
    return s->layer_count;
}

static void sheet_layer_order(TbSheet *s,Part list)
{
    unsigned before=s->layer_count;
    const char *p=list.p,*end=p+list.n;
    for(;;){
        const char *comma=scan(p,end,",");
        Part name=trim((Part){p,(size_t)(comma-p)});
        if(!name.n || !sheet_layer(s,name)){s->layer_count=before;return;}
        if(comma==end)return;
        p=comma+1;
    }
}

static int at_word(Part head,const char *name,size_t n)
{
    return head.n>=n && same((Part){head.p,n},name) &&
           (head.n==n || (!ident(head.p[n]) && head.p[n]!='\\' && (unsigned char)head.p[n]<0x80));
}

/* Only literal, transport-safe URLs. Escaped CSS URLs and import modifiers
 * (layer/supports) are not silently treated as ordinary imports. */
static Part import_ref(Part tail,unsigned width)
{
    tail=trim(tail);
    const char *p=tail.p,*end=p+tail.n,*start,*finish;
    int function=tail.n>=4 && same((Part){p,3},"url") && p[3]=='(';
    if(function){p+=4;while(p<end && ws(*p))++p;}
    char quote=p<end && (*p=='\'' || *p=='"')?*p++:0;
    if(!quote && !function)return (Part){0};
    start=p;
    while(p<end){
        unsigned char c=(unsigned char)*p;
        if(quote?c==(unsigned char)quote:(c==')' || ws(*p)))break;
        if(c<=0x20 || c>=0x7f || c=='\\' || c=='"' || c=='\'' || (!quote && c=='('))return (Part){0};
        ++p;
    }
    finish=p;
    if(start==finish || p==end)return (Part){0};
    if(quote)++p;
    if(function){
        while(p<end && ws(*p))++p;
        if(p==end || *p++!=')')return (Part){0};
    }
    if(p<end && !ws(*p))return (Part){0};
    Part media=trim((Part){p,(size_t)(end-p)});
    if(media.n && (at_word(media,"layer",5) || at_word(media,"supports",8) ||
                   !tb_css_media_matches(media.p,media.n,width)))return (Part){0};
    return (Part){start,(size_t)(finish-start)};
}

static void sheet_rules(TbSheet *s,const char *p,const char *e,unsigned width,unsigned depth,unsigned layer,
                        TbCssImport import_sheet,void *ctx)
{
    int first=1;
    while(p<e && s->count<TB_CSS_RULES){
        const char *open=scan(p,e,"{;");if(open==e)break;
        Part head=trim((Part){p,(size_t)(open-p)});
        int at_layer=head.n>=6 && same((Part){head.p,6},"@layer") &&
            (head.n==6 || ws(head.p[6]));
        if(*open==';'){
            if(at_layer && !layer)sheet_layer_order(s,(Part){head.p+6,head.n-6});
            else if(import_sheet){
                if(at_word(head,"@import",7)){
                    Part ref=import_ref((Part){head.p+7,head.n-7},width);
                    if(ref.n){
                        const char *after=open+1;
                        while(after<e && ws(*after))++after;
                        Part rest={after,(size_t)(e-after)};
                        import_sheet(ctx,ref.p,ref.n,at_word(rest,"@import",7) || at_word(rest,"@layer",6));
                    }
                }else if(head.n && !(first && at_word(head,"@charset",8)))import_sheet=NULL;
            }
            first=0;p=open+1;continue;
        }
        import_sheet=NULL;
        const char *close=scan(open+1,e,"}");if(close==e)break;
        if(depth<4 && at_layer && !layer){
            unsigned id=sheet_layer(s,trim((Part){head.p+6,head.n-6}));
            if(id)sheet_rules(s,open+1,close,width,depth+1,id,NULL,NULL);
        }else if(depth<4 && head.n>6 && same((Part){head.p,6},"@media") &&
           (ws(head.p[6]) || head.p[6]=='(') && tb_css_media_matches(head.p+6,head.n-6,width))
            sheet_rules(s,open+1,close,width,depth+1,layer,NULL,NULL);
        else if(head.n && head.p[0]!='@')sheet_rule(s,head.p,open,close,layer);
        p=close+1;
    }
}
void tb_css_sheet_clean(TbSheet *s,const char *source,size_t length,unsigned width,
                       TbCssImport import_sheet,void *ctx)
{
    if(length>TB_CSS_BYTES-s->bytes)return;
    s->bytes+=(unsigned)length;
    sheet_rules(s,source,source+length,width,0,0,import_sheet,ctx);
}

void tb_css_sheet(TbSheet *s,const char *source,size_t n,unsigned width)
{
    static char scratch[TB_CSS_INLINE_BYTES];
    if(n>sizeof(scratch) || n>TB_CSS_BYTES-s->bytes)return;
    size_t length=tb_css_clean(scratch,source,n);
    s->bytes+=(unsigned)(n-length);
    tb_css_sheet_clean(s,scratch,length,width,NULL,NULL);
}
/* Inline uses have to participate in the demand set before external definitions
 * are linked. Limit inspection and cleaning to what inline matching accepts. */
void tb_css_note_inline_vars(TbSheet *s,const char *source,size_t n)
{
    char clean[512];
    if(n<4 || n>sizeof(clean) || !memchr(source,'(',n))return;
    const char *end=clean+tb_css_clean(clean,source,n);
    const char *p=clean,*variable;
    while((variable=variable_at((Part){p,(size_t)(end-p)}))!=NULL){
        const char *name=variable+4,*separator=scan(name,end,",)");
        if(separator<end)variable_name(s,trim((Part){name,(size_t)(separator-name)}));
        p=name;
    }
}

/* Existing names are roots from supported properties or inline uses. Compile
 * every possible declaration for one name; references extend this same queue.
 * Link in original cascade order only after the dependency closure is known. */
void tb_css_finish_variables(TbSheet *s)
{
    for(unsigned i=0;i<s->var_names && raw_vars.count;++i){
        const TbCssVarName *name=&s->var_name[i];
        unsigned hash;
        if(!variable_hash((Part){name->text,name->length},&hash))continue;
        for(unsigned at=raw_vars.bucket[hash%RAW_VAR_BUCKETS];at;at=raw_vars.item[at-1].next_name){
            struct RawVariable *v=&raw_vars.item[at-1];
            const char *key=raw_vars.bytes+v->offset;
            if(v->key_bytes!=name->length || memcmp(key,name->text,name->length))continue;
            unsigned expr=compile_expression(s,(Part){key+v->key_bytes,v->value_bytes},0);
            v->name=(unsigned short)(i+1);
            v->expr=(unsigned short)expr;
        }
    }
    unsigned previous=0,linked=0,kept=0,steps=0,prefixes=0;
    for(unsigned i=0;i<s->count;++i){
        TbDecl *d=&s->rules[i].decl;
        unsigned raw=d->custom;
        if(raw!=previous){
            previous=raw;linked=0;
            unsigned short *tail=NULL;
            for(unsigned at=raw;at && s->customs<TB_CSS_CUSTOM_DECLS;at=raw_vars.item[at-1].next_rule){
                const struct RawVariable *v=&raw_vars.item[at-1];
                if(!v->expr)continue;
                TbCssCustom *out=&s->custom[s->customs++];
                *out=(TbCssCustom){0,v->name,v->expr,v->important};
                if(tail)*tail=(unsigned short)s->customs;
                else linked=s->customs;
                tail=&out->next;
            }
        }
        d->custom=(unsigned short)linked;
        unsigned property=0;
        if(!linked){
            while(property<CSS_PROPS && !d->value[property])++property;
            if(property==CSS_PROPS)continue;
        }
        TbCssRule *rule=s->rules+i;
        if(rule->first!=steps)memmove(s->steps+steps,s->steps+rule->first,rule->count*sizeof(s->steps[0]));
        rule->first=(unsigned short)steps;rule->prefix=(unsigned short)prefixes;
        steps+=rule->count;prefixes+=rule->count-1u;
        if(kept!=i)s->rules[kept]=*rule;
        index_rule(s,kept++);
    }
    s->count=kept;s->step_count=steps;s->prefixes=prefixes;
}

/* One band per layer, with room for every 16-bit specificity and
 * source index. Normal layers run forward, important layers backward. */
#define LAYER_RANK (65536u*TB_CSS_RULES)
#define INLINE_RANK (TB_CSS_LAYERS+1u)
#define IMPORTANT_RANK (TB_CSS_LAYERS+2u)
typedef struct {
    unsigned rank[TB_CSS_VARIABLES];
    unsigned short selected[TB_CSS_VARIABLES];
    unsigned char names[TB_CSS_VARIABLES];
    unsigned count;
} CustomCascade;

static void apply(const TbSheet *sheet,TbDecl *out,unsigned rank[],CustomCascade *custom,
                  const TbDecl *declaration,unsigned priority,unsigned layer)
{
    unsigned normal=layer==INLINE_RANK?INLINE_RANK:layer?layer-1:TB_CSS_LAYERS;
    unsigned important=IMPORTANT_RANK+(layer==INLINE_RANK?INLINE_RANK:layer?TB_CSS_LAYERS+1u-layer:0);
    normal=normal*LAYER_RANK+priority;
    important=important*LAYER_RANK+priority;
    for(unsigned i=0;i<CSS_PROPS;++i)if(declaration->value[i]){
        unsigned word=i/32,bit=1u<<(i%32);
        unsigned candidate=(declaration->important[word]&bit)?important:normal;
        if(candidate>rank[i]){
            out->value[i]=declaration->value[i];
            out->deferred[word]=(out->deferred[word]&~bit)|(declaration->deferred[word]&bit);
            rank[i]=candidate;
        }
    }
    if(!custom || !declaration->custom)return;
    if(!custom->count)memset(custom->rank,0,sizeof(custom->rank));
    for(unsigned i=declaration->custom;i;){
        const TbCssCustom *variable=&sheet->custom[i-1];
        unsigned name=variable->name-1;
        unsigned candidate=variable->important?important:normal;
        if(candidate>custom->rank[name]){
            if(!custom->rank[name])custom->names[custom->count++]=(unsigned char)name;
            custom->rank[name]=candidate;
            custom->selected[name]=variable->expr;
        }
        i=variable->next;
    }
}

typedef struct {
    TbSheet *sheet;
    const CustomCascade *cascade;
    TbCssScope *scope;
    unsigned short discovery[TB_CSS_VARIABLES], component[TB_CSS_VARIABLES];
    unsigned char active[TB_CSS_VARIABLES], cyclic[TB_CSS_VARIABLES], done[TB_CSS_VARIABLES];
    unsigned char path[TB_CSS_VARIABLES];
    unsigned serial,depth;
} CustomResolver;

static void find_cycles(CustomResolver *resolver,unsigned name);

static void dependencies(CustomResolver *resolver,unsigned id,unsigned name,unsigned *minimum,int *self_cycle)
{
    while(id){
        const TbCssExpr *expression=&resolver->sheet->expression[id-1];
        if(expression->length==VAR_JOIN)dependencies(resolver,expression->offset,name,minimum,self_cycle);
        else if(expression->name){
            unsigned dependency=expression->name-1;
            if(resolver->cascade->rank[dependency]){
                if(dependency==name)*self_cycle=1;
                if(!resolver->discovery[dependency]){
                    find_cycles(resolver,dependency);
                    if(resolver->component[dependency]<*minimum)*minimum=resolver->component[dependency];
                }else if(resolver->active[dependency] && resolver->discovery[dependency]<*minimum)
                    *minimum=resolver->discovery[dependency];
            }
        }else return;
        id=expression->fallback;
    }
}

/* Include both branches of each var() in the dependency graph. */
static void find_cycles(CustomResolver *resolver,unsigned name)
{
    unsigned order=++resolver->serial;
    unsigned minimum=order;
    resolver->discovery[name]=(unsigned short)order;
    resolver->path[resolver->depth++]=(unsigned char)name;
    resolver->active[name]=1;
    int self_cycle=0;
    dependencies(resolver,resolver->cascade->selected[name],name,&minimum,&self_cycle);
    resolver->component[name]=(unsigned short)minimum;
    if(minimum!=order)return;
    int cyclic=self_cycle || resolver->path[resolver->depth-1]!=name;
    for(;;){
        unsigned member=resolver->path[--resolver->depth];
        resolver->active[member]=0;
        resolver->cyclic[member]=(unsigned char)cyclic;
        if(member==name)break;
    }
}

static Part expression_text(const TbSheet *sheet,unsigned id)
{
    const TbCssExpr *expression=&sheet->expression[id-1];
    return (Part){sheet->values+expression->offset,expression->length};
}

static unsigned compute_variable(CustomResolver *resolver,unsigned name);

static unsigned compute_expression(CustomResolver *resolver,unsigned id)
{
    if(!id)return 0;
    const TbCssExpr *expression=&resolver->sheet->expression[id-1];
    if(expression->length==VAR_JOIN){
        unsigned left=compute_expression(resolver,expression->offset);
        unsigned right=compute_expression(resolver,expression->fallback);
        if(left==expression->offset && right==expression->fallback)return id;
        return join_expressions(resolver->sheet,left,right);
    }
    if(!expression->name)return id;
    unsigned value=compute_variable(resolver,expression->name-1);
    return value?value:compute_expression(resolver,expression->fallback);
}

static unsigned compute_variable(CustomResolver *resolver,unsigned name)
{
    if(!resolver->cascade->rank[name] || resolver->done[name])return resolver->scope->value[name];
    if(resolver->cyclic[name]){
        resolver->scope->value[name]=0;
        resolver->done[name]=1;
        return 0;
    }
    unsigned id=resolver->cascade->selected[name];
    unsigned value;
    if(!resolver->sheet->expression[id-1].name && resolver->sheet->expression[id-1].length!=VAR_JOIN){
        Part literal=expression_text(resolver->sheet,id);
        value=same(literal,"inherit") || same(literal,"unset")?resolver->scope->value[name]:
            same(literal,"initial")?0:id;
    }else value=compute_expression(resolver,id);
    resolver->scope->value[name]=(unsigned short)value;
    resolver->done[name]=1;
    return value;
}

static int append_resolved(const TbSheet *sheet,const TbCssScope *scope,unsigned id,
                           char output[128],size_t *used,unsigned depth)
{
    if(!id || depth>32)return 0;
    const TbCssExpr *expression=&sheet->expression[id-1];
    if(expression->length==VAR_JOIN){
        if(!append_resolved(sheet,scope,expression->offset,output,used,depth+1) || *used==127)return 0;
        output[(*used)++]=' ';
        return append_resolved(sheet,scope,expression->fallback,output,used,depth+1);
    }
    if(expression->name){
        unsigned value=scope?scope->value[expression->name-1]:0;
        return append_resolved(sheet,scope,value?value:expression->fallback,output,used,depth+1);
    }
    Part literal=expression_text(sheet,id);
    if(literal.n>127-*used)return 0;
    memcpy(output+*used,literal.p,literal.n);
    *used+=literal.n;
    return 1;
}

static int resolved_text(const TbSheet *sheet,const TbCssScope *scope,unsigned id,char output[128],Part *value)
{
    while(id){
        const TbCssExpr *expression=&sheet->expression[id-1];
        if(expression->length==VAR_JOIN){
            size_t used=0;
            if(!append_resolved(sheet,scope,id,output,&used,0))return 0;
            *value=trim((Part){output,used});
            return 1;
        }
        if(!expression->name){
            *value=expression_text(sheet,id);
            return 1;
        }
        unsigned resolved=scope?scope->value[expression->name-1]:0;
        id=resolved?resolved:expression->fallback;
    }
    return 0;
}

static unsigned resolved_property(unsigned prop,unsigned flags,Part value)
{
    switch(prop){
    case CSS_WIDTH:return sized_length(value,1,1);
    case CSS_GRID_TRACKS:return grid_tracks(value);
    case CSS_HEIGHT:return sized_length(value,1,1);
    case CSS_MIN_HEIGHT:return sized_length(value,1,1);
    case CSS_MAX_HEIGHT:return max_height_guard(value);
    case CSS_OBJECT_FIT:return object_fit(value);
    case CSS_OBJECT_POSITION:return object_position(value);
    case CSS_GRID_ROWS:return grid_rows(value);
    case CSS_GRID_AUTO_COLUMNS:return grid_auto_columns(value);
    case CSS_POSITION:return position_value(value);
    case CSS_INSET:return zero_inset(value);
    case CSS_GRID_AREAS:return grid_template_areas(value);
    case CSS_MAX_WIDTH:return same(value,"none")?TB_CSS_AUTO:sized_length(value,1,0);
    case CSS_MIN_WIDTH:case CSS_FLEX_BASIS:return flex_basis(value);
    case CSS_GROW:case CSS_FLEX_SHRINK:return flex_factor(value,prop==CSS_GROW?1:2);
    case CSS_DIRECTION:case CSS_WRAP:return flex_axis(value,prop==CSS_WRAP);
    case CSS_ALIGN_CONTENT:return align_content(value);
    case CSS_ORDER:return item_order(value);
    case CSS_PL:case CSS_PR:case CSS_PT:case CSS_PB:return padding_length(value);
    case CSS_ML:case CSS_MR:case CSS_MT:case CSS_MB:return length(value,1,1);
    case CSS_FLOAT:case CSS_CLEAR:return float_side(value,prop==CSS_CLEAR);
    case CSS_OVERFLOW_X:case CSS_OVERFLOW_Y:return menu_overflow(value);
    case CSS_LIST_TYPE:return same(value,"none")?CSS_NONE:CSS_NORMAL;
    case CSS_CLIP:case CSS_CLIP_PATH:return clip_value(value,prop==CSS_CLIP_PATH);
    case CSS_MULTI_WIDTH:return multi_width(value);
    case CSS_MULTI_COUNT:return multi_count(value);
    case CSS_MULTI_SPAN:return same(value,"all")?2:same(value,"none")?1:0;
    case CSS_FONT_SIZE:return font_size(value);
    case CSS_LINE_HEIGHT:return line_height(value);
    case CSS_TAB_SIZE:return tab_size(value);
    case CSS_COLOR:case CSS_BACKGROUND:case CSS_BORDER_COLOR:return color(value);
    case CSS_GAP:case CSS_ROW_GAP:{
        unsigned size;
        if(flags&VAR_GAP_SHORTHAND){
            const char *end=value.p+value.n,*split=scan(value.p,end," \t\r\n\f");
            unsigned row=gap_length((Part){value.p,(size_t)(split-value.p)});
            unsigned column=split==end?row:gap_length(trim((Part){split,(size_t)(end-split)}));
            size=row && column?(prop==CSS_ROW_GAP?row:column):0;
        }else size=gap_length(value);
        return size?size:TB_CSS_AUTO;
    }
    default:return 0;
    }
}

static void resolve_style(const TbSheet *sheet,TbDecl *style,const TbCssScope *scope)
{
    unsigned flex_id=0,parts[3]={0},padding_id=0,padding[4],flow_id=0,flow[2]={1,1};
    unsigned grid_id=0,grid[4];
    for(unsigned word=0;word<sizeof(style->deferred)/sizeof(style->deferred[0]);++word){
        unsigned pending=style->deferred[word];
        for(unsigned i=word*32;pending;++i,pending>>=1)if(pending&1){
            unsigned flags=style->value[i];
            unsigned expression=flags&VAR_EXPR_ID_MASK;
            if(i>=CSS_GRID_ROW_START && i<=CSS_GRID_COLUMN_END){
                unsigned n=flags&VAR_GAP_SHORTHAND?4:flags&VAR_FLEX_SHORTHAND?2:1;
                unsigned key=n==4?flags:0;
                if(!key || key!=grid_id){
                    char expanded[128];Part value;
                    if(!resolved_text(sheet,scope,expression,expanded,&value) || !grid_lines(value,grid,n))
                        for(unsigned k=0;k<n;++k)grid[k]=GRID_LINE_AUTO;
                    grid_id=key;
                }
                style->value[i]=grid[n==4?i-CSS_GRID_ROW_START:n==2?i>=CSS_GRID_ROW_END:0];
                continue;
            }
            if((flags&VAR_PADDING_SHORTHAND)==VAR_PADDING_SHORTHAND){
                if(padding_id!=expression){
                    char expanded[128];Part value;
                    padding_id=expression;
                    if(!resolved_text(sheet,scope,expression,expanded,&value) || !padding_components(value,padding))
                        for(unsigned side=0;side<4;++side)padding[side]=1;
                }
                style->value[i]=padding[i==CSS_PL?3:i==CSS_PR?1:i==CSS_PB?2:0];
                continue;
            }
            if(flags&VAR_FLEX_SHORTHAND){
                if(i==CSS_DIRECTION || i==CSS_WRAP){
                    if(flow_id!=expression){
                        char expanded[128];Part value;
                        flow_id=expression;
                        if(!resolved_text(sheet,scope,expression,expanded,&value) || !flex_flow(value,flow))
                            flow[0]=flow[1]=1;
                    }
                    style->value[i]=flow[i==CSS_WRAP];
                    continue;
                }
                if(flex_id!=expression){
                    char expanded[128];Part value;
                    flex_id=expression;
                    if(!resolved_text(sheet,scope,expression,expanded,&value) || !flex_components(value,parts)){
                        /* Invalid after substitution does not restore an earlier declaration. */
                        parts[0]=1;parts[1]=2;parts[2]=TB_CSS_AUTO;
                    }
                }
                style->value[i]=parts[i==CSS_GROW?0:i==CSS_FLEX_SHRINK?1:2];
                continue;
            }
            const TbCssExpr *node=&sheet->expression[expression-1];
            char expanded[128];
            Part value;
            if((flags&VAR_GAP_SHORTHAND) && node->length==VAR_GAP_PAIR){
                unsigned row=resolved_text(sheet,scope,node->offset,expanded,&value)?gap_length(value):0;
                unsigned column=resolved_text(sheet,scope,node->fallback,expanded,&value)?gap_length(value):0;
                style->value[i]=row && column?(i==CSS_ROW_GAP?row:column):0;
            }else style->value[i]=resolved_text(sheet,scope,expression,expanded,&value)?resolved_property(i,flags,value):0;
        }
        style->deferred[word]=0;
    }
}

typedef struct {Part classes,id;uint32_t checked[(TB_CSS_STEP_CAP+31)/32];} ElementKeys;
static int has_class(Part classes,Part key){
    for(size_t i=0;i<classes.n;){while(i<classes.n && ws(classes.p[i]))++i;
        size_t start=i;while(i<classes.n && !ws(classes.p[i]))++i;
        if(i-start==key.n && !memcmp(classes.p+start,key.p,key.n))return 1;}
    return 0;}
static int attr_name_equal(const char *a,const char *b,size_t length)
{
    for(size_t i=0;i<length;++i)
        if(lower((unsigned char)a[i])!=lower((unsigned char)b[i]))return 0;
    return 1;
}

void tb_css_note_attr(const TbSheet *s,TbCssAttrs *attrs,const char *name,size_t name_len,const char *value,size_t value_len)
{
    if(!name_len || name_len>=32 || attrs->count==TB_CSS_ATTR_INPUTS)return;
    unsigned h=ATTR_KEY+1;
    for(size_t i=0;i<name_len;++i)h=h*33u+lower((unsigned char)name[i]);
    h%=64;
    unsigned at=s->attribute_heads[h];
    if(!at)return;
    for(unsigned i=0;i<attrs->count;++i){
        const TbCssAttrInput *old=&attrs->item[i];
        if(old->bucket==h && old->name_len==name_len && attr_name_equal(name,old->name,name_len))return;
    }
    for(;at;at=s->attribute[at-1].next){
        const TbCssAttrRule *rule=&s->attribute[at-1];
        if(rule->name_len==name_len && attr_name_equal(name,rule->name,name_len)){
            attrs->item[attrs->count++]=(TbCssAttrInput){name,value,name_len,value_len,h};
            return;
        }
    }
}

static int attr_value_equal(const TbCssAttrRule *rule,const char *value)
{
    return rule->fold?attr_name_equal(value,rule->value,rule->length):!memcmp(value,rule->value,rule->length);
}
static int matches_attribute(const TbCssAttrRule *rule,const TbCssAttrInput *input)
{
    if(rule->name_len!=input->name_len || !attr_name_equal(input->name,rule->name,input->name_len))return 0;
    if(rule->op==ATTR_PRESENT)return 1;
    size_t n=rule->length,len=input->value_len;
    const char *p=input->value;
    if(len>TB_CSS_ATTR_VALUE_SCAN || n>len || (rule->op==ATTR_EQUAL && n!=len) || (rule->op>=ATTR_WORD && rule->op!=ATTR_DASH && !n))return 0;
    /* Do not match a raw span when HTML normalization might change it. */
    if(len && (memchr(p,'&',len) || memchr(p,'\r',len)))return 0;
    switch(rule->op){
    case ATTR_EQUAL:case ATTR_START:return !n || attr_value_equal(rule,p);
    case ATTR_END:return attr_value_equal(rule,p+len-n);
    case ATTR_DASH:return (n==len || p[n]=='-') && (!n || attr_value_equal(rule,p));
    case ATTR_WORD:
        for(size_t i=0;i<n;++i)if(ws(rule->value[i]))return 0;
        for(size_t i=0;i<len;){
            while(i<len && ws(p[i]))++i;
            size_t start=i;
            while(i<len && !ws(p[i]))++i;
            if(i-start==n && attr_value_equal(rule,p+start))return 1;
        }
        return 0;
    case ATTR_SUBSTRING:
        for(size_t i=0;i<=len-n;++i)
            if((rule->fold?lower((unsigned char)p[i]):(unsigned char)p[i])==
               (rule->fold?lower((unsigned char)rule->value[0]):(unsigned char)rule->value[0]) && attr_value_equal(rule,p+i))return 1;
        return 0;
    default:return 0;
    }
}

static int matches_attributes(const TbSheet *s,const TbCssStep *step,const TbCssAttrInput *first,
                              const TbCssAttrs *attrs)
{
    const TbCssAttrRule *rule=s->attribute+step->attribute-1;
    if(!matches_attribute(rule,first))return 0;
    for(unsigned a=1;a<step->attribute_count;++a){
        unsigned i=0;
        while(i<attrs->count && !matches_attribute(rule+a,&attrs->item[i]))++i;
        if(i==attrs->count)return 0;
    }
    return 1;
}

static void hits(const TbSheet *s,TbDecl *out,unsigned ranks[],CustomCascade *custom,unsigned kind,Part key,const char *tag,ElementKeys *element,
                 const TbCssAttrs *attrs,const TbCssAttrInput *attribute,const TbCssTrail *parent,TbCssTrail *child,const TbCssTrail *siblings)
{
    if(key.n>TB_CSS_KEY_MAX)return;
    unsigned j=s->buckets[attribute?attribute->bucket:bucket(kind,key)];
    while(j){unsigned i=(j-1)/TB_CSS_STEPS,k=(j-1)%TB_CSS_STEPS;
        const TbCssRule *r=s->rules+i;unsigned idx=r->first+k;
        const TbCssStep *step=s->steps+idx;j=step->next;
        if((step->attribute!=0)!=(attribute!=NULL) || (step->tag[0] && strcmp(tag,step->tag)))continue;
        if(!attribute && step->kind!=kind)continue;
        if(step->required_state && (((step->required_state&STEP_OPEN) && !attrs->details_open) ||
            ((step->required_state&STEP_ROOT) && strcmp(tag,"html"))))continue;
        Part stored=step_key(s,step);
        if(!attribute && (stored.n!=key.n || memcmp(stored.p,key.p,key.n)))continue;
        unsigned bit=r->prefix+k;
        if(k){
            const TbCssTrail *axis=step[-1].relation>=ADJACENT?siblings:parent;
            if(!(axis->bits[(bit-1)/32] & (1u<<((bit-1)%32))))continue;
        }
        if(attribute){
            if(!matches_attributes(s,step,attribute,attrs))continue;
            if(step->kind==CLASS_KEY && !has_class(element->classes,stored))continue;
            if(step->kind==ID_KEY && (element->id.n!=stored.n || memcmp(element->id.p,stored.p,stored.n)))continue;
        }
        if(step->extra_length){
            /* Repeated primary class tokens must not rescan a long attribute. */
            uint32_t mask=1u<<(idx%32);
            if(element->checked[idx/32]&mask)continue;
            element->checked[idx/32]|=mask;
            if(!has_class(element->classes,(Part){s->keys+step->extra_class,step->extra_length}))continue;
        }
        if(k+1==r->count)apply(s,out,ranks,custom,&r->decl,TB_CSS_RULES*r->specificity+i+1,r->layer);
        else child->bits[bit/32]|=1u<<(bit%32);
    }
}
TbDecl tb_css_match(TbSheet *s,const char *tag,const char *id,size_t ni,const char *cls,size_t nc,const char *attr,size_t na,
                    const TbCssAttrs *attrs,const TbCssTrail *parent,TbCssTrail *child,TbCssTrail *siblings,
                    const TbCssScope **scope,TbCssScope *local_scope)
{
    TbDecl out={0};
    unsigned ranks[CSS_PROPS]={0};
    CustomCascade cascade;
    cascade.count=0;
    CustomCascade *custom=scope?&cascade:NULL;
    /* Direct prefixes are eligible here, but must expire before grandchildren. */
    unsigned words=(s->prefixes+31u)/32u;
    for(unsigned i=0;i<words;++i)child->bits[i]=parent->bits[i]&s->propagate.bits[i];
    if(s->count){ElementKeys element={{cls,nc},{id,ni},{0}};
        hits(s,&out,ranks,custom,TAG,(Part){"",0},tag,&element,attrs,NULL,parent,child,siblings);hits(s,&out,ranks,custom,TAG,(Part){tag,strlen(tag)},tag,&element,attrs,NULL,parent,child,siblings);
        if(ni)hits(s,&out,ranks,custom,ID_KEY,(Part){id,ni},tag,&element,attrs,NULL,parent,child,siblings);
        for(size_t i=0;i<nc;){while(i<nc && ws(cls[i]))++i;size_t j=i;while(i<nc&&!ws(cls[i]))++i;if(i>j)hits(s,&out,ranks,custom,CLASS_KEY,(Part){cls+j,i-j},tag,&element,attrs,NULL,parent,child,siblings);}
        for(unsigned i=0;i<attrs->count;++i)
            hits(s,&out,ranks,custom,ATTR_KEY,(Part){"",0},tag,&element,attrs,&attrs->item[i],parent,child,siblings);
    }
    if(s->siblings){
        /* '+' expires on every element; '~' survives until leaving its parent.
         * Do not publish newly matched bits until all current tests finish. */
        for(unsigned i=0;i<s->siblings;++i){
            uint32_t mask=s->sibling_mask.bits[i];
            siblings->bits[i]=(siblings->bits[i]&s->following.bits[i])|(child->bits[i]&mask);
            child->bits[i]&=~mask;
        }
    }
    unsigned prior_customs=s->customs,prior_expr=s->expressions,prior_bytes=s->value_bytes;
    int inline_keeps_values=0;
    if(na && na<=512){
        char tmp[512];
        size_t n=tb_css_clean(tmp,attr,na);
        TbDecl d=declarations(s,tmp,tmp+n,0);
        inline_keeps_values=d.custom!=0;
        apply(s,&out,ranks,custom,&d,1,INLINE_RANK);
    }
    if(scope){
        if(cascade.count){
            if(*scope)*local_scope=**scope;
            else memset(local_scope,0,sizeof(*local_scope));
            CustomResolver resolver={.sheet=s,.cascade=&cascade,.scope=local_scope};
            for(unsigned i=0;i<cascade.count;++i){
                unsigned name=cascade.names[i];
                if(!resolver.discovery[name])find_cycles(&resolver,name);
            }
            unsigned before_resolution=s->expressions;
            for(unsigned i=0;i<cascade.count;++i)(void)compute_variable(&resolver,cascade.names[i]);
            if(s->expressions!=before_resolution)inline_keeps_values=1;
            *scope=local_scope;
        }
        if(s->expressions)resolve_style(s,&out,*scope);
    }
    s->customs=prior_customs;
    if(!inline_keeps_values){s->expressions=prior_expr;s->value_bytes=prior_bytes;}
    return out;
}
