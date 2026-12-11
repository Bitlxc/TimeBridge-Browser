#include "svg_image.h"
#include <math.h>
#include <string.h>

/* Keep i686 SVG functions aligned together. The scan converter and geometry
 * run in the same hot path, where aligning single entry points did not help. */
#if defined(__GNUC__) && defined(__i386__)
#pragma GCC optimize ("align-functions=64")
#endif

/* SVG temporary state overlays the serial bitmap worker scratch.
 * Coordinates are quantized to 1/16 pixel AFTER mapping to the target. With
 * |coordinate| <= 1440 px, two signed coordinate differences multiply in i32. */
enum { NODES=TB_SVG_NODES, DEPTH=12, EDGES=TB_SVG_EDGES, CROSSINGS=TB_SVG_CROSSINGS, STOPS=16,
       CURVE_DEPTH=10, RENDER_DEPTH=16, TEXT_CHARS=64, COORD=1440*16, WORK=6*1024*1024 };
enum { SVG=1,G,DEFS,PATH,RECT,CIRCLE,ELLIPSE,POLYGON,CLIP,GRAD,STOP,TITLE,DESC,LINE,EDITOR_VIEW,USE,MASK,TEXT,STYLESHEET,CIRCLE_RUN };
enum { ID,NS,NS_SVG,VERSION,WIDTH,HEIGHT,VIEW,ASPECT,TRANSFORM,FILL,FILL_RULE,
       FILL_OPACITY,STROKE,STROKE_WIDTH,STROKE_JOIN,STROKE_CAP,STYLE,CLIP_PATH,
       D,X,Y,RX,RY,CX,CY,R,POINTS,CLIP_UNITS,CLIP_RULE,G_UNITS,G_MATRIX,
       SPREAD,X1,Y1,X2,Y2,OFFSET,STOP_COLOR,STOP_OPACITY,NS_XLINK,XML_SPACE,ENABLE_BG,ARIA_LABEL,STROKE_OPACITY,HREF,XHREF,MASK_REF,MASK_CONTENT,MASK_TYPE,DASH_ARRAY,DASH_OFFSET,MITER_LIMIT,DISPLAY,OPACITY,FONT_SIZE,FONT_FAMILY,LETTER_SPACING,TEXT_ANCHOR,CLASS,TYPE,ATTRS };
static const char *const tag_name[]={"svg","g","defs","path","rect","circle","ellipse",
    "polygon","clipPath","linearGradient","stop","title","desc","line","sodipodi:namedview","use","mask","text","style"};
static const char *const attr_name[]={"id","xmlns","xmlns:svg","version","width","height",
    "viewBox","preserveAspectRatio","transform","fill","fill-rule","fill-opacity","stroke",
    "stroke-width","stroke-linejoin","stroke-linecap","style","clip-path","d","x","y","rx",
    "ry","cx","cy","r","points","clipPathUnits","clip-rule","gradientUnits","gradientTransform",
    "spreadMethod","x1","y1","x2","y2","offset","stop-color","stop-opacity",
    "xmlns:xlink","xml:space","enable-background","aria-label","stroke-opacity","href","xlink:href","mask","maskContentUnits","mask-type","stroke-dasharray","stroke-dashoffset","stroke-miterlimit","display","opacity","font-size","font-family","letter-spacing","text-anchor","class","type"};
typedef TbSvgSpan Span;
typedef TbSvgNode Node;
typedef TbSvgEdge Edge;
typedef TbSvgCrossing Crossing;
typedef TbSvgRun Run;
typedef TbSvgWorkspace Svg;
typedef struct {double x,y;} Pt;
typedef struct {double a,b,c,d,e,f;} Matrix;
typedef struct {Span fill,stroke,join,cap,dash,offset; double sw,opacity,stroke_opacity,miter; int odd;} Paint;
typedef struct {double size,spacing; unsigned anchor;} Font;
typedef struct {Matrix m; Paint p; unsigned clip; int empty_clip,clip_rule_odd;} State;
/* Only a dashed leaf needs the pattern and streaming pen. No arena or
 * per-curve storage: strips, join wedges and caps enter the old edge table. */
enum { DASH_VALUES=8, DASH_BUTT, DASH_ROUND, DASH_SQUARE, DASH_MITER, DASH_BEVEL };
typedef struct {
    double length[DASH_VALUES],left,initial_left,radius,miter_dot;
    Pt head,head_dir,tail,tail_dir;
    unsigned count,period,index,initial_index;
    int cap,join,started,head_on,tail_on,continuous;
} Dash;
static const Matrix ident={1,0,0,1,0,0};
static int ws(char c){return c==' ' || c=='\t' || c=='\n' || c=='\r';}
static int digit(char c){return c>='0' && c<='9';}
static int aletter(char c){return (c>='a' && c<='z') || (c>='A' && c<='Z');}
static int namechar(char c){return aletter(c) || digit(c) || c=='_' || c=='-' || c==':' || c=='.';}
static void space(Span *s){while(s->p<s->end && ws(*s->p))++s->p;}
static Span trim(Span s){if(s.p){space(&s);while(s.end>s.p && ws(s.end[-1]))--s.end;}return s;}
static int same(Span a,Span b){return a.p && b.p && a.end-a.p==b.end-b.p && !memcmp(a.p,b.p,(size_t)(a.end-a.p));}
static int eq(Span a,const char *str){size_t n=strlen(str);return a.p && (size_t)(a.end-a.p)==n && !memcmp(a.p,str,n);}
static int prefix(Span a,const char *str,size_t n){return a.p && (size_t)(a.end-a.p)>=n && !memcmp(a.p,str,n);}
static int spend(Svg *s,unsigned n){if(n>s->work)return 0;s->work-=n;return 1;}
static int stopped(Svg *s){return s->cancel && s->cancel(s->ctx);}
static Span name(Span *s){const char *a=s->p;while(s->p<s->end && namechar(*s->p))++s->p;return (Span){a,s->p};}
static int fragment(Span a)
{
    if(!a.p || a.end-a.p<2 || a.end-a.p>65 || *a.p++!='#')return 0;
    while(a.p<a.end)if(!namechar(*a.p++))return 0;
    return 1;
}
static int table(Span a,const char *const *names,unsigned count)
{
    if(!a.p || a.p==a.end)return -1;
    char first=*a.p;
    for(unsigned i=0;i<count;++i)
        if(first==names[i][0] && eq(a,names[i]))return (int)i;
    return -1;
}
static int take(Span *s,char c){if(s->p==s->end || *s->p!=c)return 0;++s->p;return 1;}
/* The first two private-key bits must match the two namespace flags.
 * These are editor annotations, not arbitrary foreign SVG extensions. */
enum { ED_INK_NS, ED_SOD_NS, ED_DOC, ED_VERSION, ED_MODE, ED_LABEL, ED_PAGE, ED_BORDER,
       ED_OPACITY, ED_SHADOW, ED_SHOW_SHADOW, ED_PAGE_CHECKER, ED_DESK, ED_UNITS,
       ED_ZOOM, ED_CX, ED_CY, ED_WINDOW_W, ED_WINDOW_H, ED_WINDOW_X, ED_WINDOW_Y,
       ED_MAXIMIZED, ED_CURRENT_LAYER, ED_SHOW_GRID };
enum { INK=1u<<ED_INK_NS, SOD=1u<<ED_SOD_NS, EDITOR_NAMES=INK|SOD };
static const char *const editor_key[]={"xmlns:inkscape","xmlns:sodipodi","sodipodi:docname",
    "inkscape:version","inkscape:groupmode","inkscape:label","pagecolor","bordercolor","borderopacity",
    "inkscape:pageshadow","inkscape:pageopacity","inkscape:pagecheckerboard",
    "inkscape:showpageshadow","inkscape:deskcolor","inkscape:document-units","inkscape:zoom",
    "inkscape:cx","inkscape:cy","inkscape:window-width","inkscape:window-height",
    "inkscape:window-x","inkscape:window-y","inkscape:window-maximized",
    "inkscape:current-layer","showgrid"};
static int attrs(Span raw,Span *a,unsigned kind,unsigned editors)
{
    unsigned metadata=0;int export_name=0;
    memset(a,0,sizeof(*a)*ATTRS);
    while(raw.p<raw.end){
        if(!ws(*raw.p))return 0;
        space(&raw);if(raw.p==raw.end)break;
        Span n=name(&raw);int id=table(n,attr_name,ATTRS);
        if(id>=0 && (a[id].p || (kind==EDITOR_VIEW && id!=ID)))return 0;
        space(&raw);if(!take(&raw,'='))return 0;space(&raw);
        if(raw.p==raw.end || (*raw.p!='\'' && *raw.p!='"'))return 0;
        char q=*raw.p++;const char *v=raw.p;
        while(raw.p<raw.end && *raw.p!=q){if(*raw.p=='<' || *raw.p=='&')return 0;++raw.p;}
        Span val=trim((Span){v,raw.p});if(!take(&raw,q))return 0;
        if(id>=0){a[id]=val;continue;}
        /* Vector exporters put a display label on otherwise standard nodes.
         * It is inert metadata, not a name for URL/fragment lookup. */
        if(eq(n,"data-name")){
            if(export_name || kind==EDITOR_VIEW || (size_t)(raw.p-v)>129)return 0;
            export_name=1;continue;
        }
        int key=table(n,editor_key,sizeof(editor_key)/sizeof(editor_key[0]));
        if(key<0 || (metadata&(1u<<key)))return 0;
        if(key==ED_INK_NS){if(kind!=SVG || !eq(val,"http://www.inkscape.org/namespaces/inkscape"))return 0;}
        else if(key==ED_SOD_NS){if(kind!=SVG || !eq(val,"http://sodipodi.sourceforge.net/DTD/sodipodi-0.dtd"))return 0;}
        else if(key==ED_DOC){if(kind!=SVG)return 0;}
        else if(key==ED_VERSION){if(kind!=SVG)return 0;}
        else if(key==ED_MODE || key==ED_LABEL){if(kind!=G || !(editors&INK))return 0;}
        else if(kind!=EDITOR_VIEW || !(editors&SOD) ||
                ((key==ED_SHADOW || key>=ED_SHOW_SHADOW) && !(editors&INK)))return 0;
        metadata|=1u<<key;
    }
    if((metadata&(1u<<ED_DOC)) && !(metadata&SOD))return 0;
    if((metadata&(1u<<ED_VERSION)) && !(metadata&INK))return 0;
    /* One plus the root namespace bits; 0 is always failure. */
    return 1+(int)(metadata&EDITOR_NAMES);
}
static int close_sequence(Span *in,const char *end,size_t n)
{
    while(in->end-in->p>=(ptrdiff_t)n){if(prefix(*in,end,n)){in->p+=n;return 1;}++in->p;}return 0;
}
static int literal(Span *in,const char *value,size_t n)
{
    if(in->p==in->end || (*in->p!='\'' && *in->p!='"'))return 0;
    char q=*in->p++;
    if(!prefix(*in,value,n))return 0;
    in->p+=n;return take(in,q);
}
static int gap(Span *in)
{
    const char *p=in->p;space(in);return p!=in->p;
}
/* Accept only the legacy SVG 1.1 public identifier as an inert preamble.
 * Never open a DTD, resolve an entity, or accept an internal subset. */
static int svg_doctype(Span *in)
{
    static const char pub[]="-//W3C//DTD SVG 1.1//EN";
    static const char sys[]="http://www.w3.org/Graphics/SVG/1.1/DTD/svg11.dtd";
    in->p+=9;
    if(!gap(in) || !prefix(*in,"svg",3))return 0;
    in->p+=3;
    if(!gap(in) || !prefix(*in,"PUBLIC",6))return 0;
    in->p+=6;
    if(!gap(in) || !literal(in,pub,sizeof(pub)-1) || !gap(in) ||
       !literal(in,sys,sizeof(sys)-1))return 0;
    space(in);return take(in,'>');
}
/* Read a self-closing circle with exactly three geometry attributes. Other
 * attributes and forms go through the normal XML and style path. */
static int plain_circle(Span *input,Span *geometry)
{
    Span in=*input,values[3];
    unsigned seen=0;
    space(&in);
    if(!prefix(in,"<circle",7))return 0;
    in.p+=7;
    for(unsigned i=0;i<3;++i){
        if(!gap(&in))return 0;
        Span key=name(&in);
        int index=eq(key,"cx")?0:eq(key,"cy")?1:eq(key,"r")?2:-1;
        if(index<0 || (seen&(1u<<index)))return 0;
        seen|=1u<<index;
        space(&in);
        if(!take(&in,'='))return 0;
        space(&in);
        if(in.p==in.end || (*in.p!='\'' && *in.p!='"'))return 0;
        char quote=*in.p++;
        const char *start=in.p;
        while(in.p<in.end && *in.p!=quote){
            if(*in.p=='<' || *in.p=='&')return 0;
            ++in.p;
        }
        values[index]=trim((Span){start,in.p});
        if(!take(&in,quote))return 0;
    }
    space(&in);
    if(!take(&in,'/') || !take(&in,'>'))return 0;
    if(geometry){
        geometry[CX]=values[0];
        geometry[CY]=values[1];
        geometry[R]=values[2];
    }
    *input=in;
    return 1;
}
/* Decode only the fixed XML character names used by passive image labels. */
static int text_chars(Span text,unsigned char *glyphs)
{
    static const char *const entities[]={"lt;","gt;","amp;","quot;","apos;"};
    static const char decoded[]="<>&\"'";
    unsigned count=0;int pending_space=0;
    while(text.p<text.end){
        unsigned char ch=(unsigned char)*text.p++;
        if(ws((char)ch)){pending_space=(count!=0);continue;}
        if(ch=='&'){
            unsigned i=0;
            for(;i<sizeof(entities)/sizeof(*entities);++i){
                size_t n=strlen(entities[i]);
                if(prefix(text,entities[i],n)){text.p+=n;ch=(unsigned char)decoded[i];break;}
            }
            if(i==sizeof(entities)/sizeof(*entities))return -1;
        }
        if(ch<32 || ch>126 || count+pending_space>=TEXT_CHARS)return -1;
        if(pending_space){if(glyphs)glyphs[count]=' ';++count;pending_space=0;}
        if(glyphs)glyphs[count]=ch;
        ++count;
    }
    return (int)count;
}
enum { CSS_BYTES=4096, CLASS_BYTES=256, CLASS_NAME_BYTES=64 };
static int stylesheet(Svg *s, Span in);

/* Consume a passive style element without adding a render node. All rules
 * are collected before viewport or paint attributes are resolved. */
static int read_stylesheet(Svg *s, Span *in)
{
    Span body = *in;
    size_t limit = CSS_BYTES - s->css_bytes;
    if ((size_t)(body.end - body.p) > limit + 16)
        body.end = body.p + limit + 16;
    const char *start = body.p;
    space(&body);
    const char *end;
    if (prefix(body,"<![CDATA[",9)) {
        body.p += 9;
        const char *css = body.p;
        if (!close_sequence(&body,"]]>",3)) return 0;
        end = body.p - 3;
        if (!stylesheet(s,(Span){css,end})) return 0;
        space(&body);
    } else {
        end = memchr(body.p,'<',(size_t)(body.end-body.p));
        if (!end || memchr(body.p,'&',(size_t)(end-body.p)) ||
            !stylesheet(s,(Span){body.p,end})) return 0;
        body.p = end;
    }
    size_t used = (size_t)(body.p-start);
    if (used > limit || !prefix(body,"</style",7)) return 0;
    body.p += 7;
    space(&body);
    if (!take(&body,'>')) return 0;
    s->css_bytes += (unsigned)used;
    in->p = body.p;
    return 1;
}

static int xml(Svg *s,Span in)
{
    unsigned parent=0,depth=0,editors=0;int doctype=0,xlink=0;Span a[ATTRS];
    if(prefix(in,"\xef\xbb\xbf",3))in.p+=3;
    /* An initial XML declaration is metadata only. Other processing
     * instructions and entities are unsupported. */
    if(prefix(in,"<?xml ",6)){in.p+=6;if(!close_sequence(&in,"?>",2))return 0;}
    while(in.p<in.end){
        if(stopped(s))return 0;
        space(&in);if(in.p==in.end)break;
        if(prefix(in,"<!--",4)){in.p+=4;if(!close_sequence(&in,"--",2) || !take(&in,'>'))return 0;continue;}
        if(!s->nodes && !doctype && prefix(in,"<!DOCTYPE",9)){
            if(!svg_doctype(&in))return 0;
            doctype=1;continue;
        }
        if(*in.p!='<'){
            if(!parent || (s->node[parent].kind!=TITLE && s->node[parent].kind!=DESC))return 0;
            while(in.p<in.end && *in.p!='<'){if(*in.p=='&')return 0;++in.p;}continue;
        }
        if(parent && s->node[parent].kind==G && depth<DEPTH && s->nodes<NODES){
            Span end=in;
            if(plain_circle(&end,NULL) && plain_circle(&end,NULL)){
                while(plain_circle(&end,NULL))if(stopped(s))return 0;
                unsigned n=++s->nodes;
                s->node[n]=(Node){{in.p,end.p},CIRCLE_RUN,(unsigned short)parent,(unsigned short)(n+1)};
                s->id[n]=(Span){0};
                in=end;
                continue;
            }
        }
        ++in.p;int closing=take(&in,'/');Span tag=name(&in);
        int k=1+table(tag,tag_name,sizeof(tag_name)/sizeof(tag_name[0]));if(!k)return 0;
        if(closing){
            if(!parent || s->node[parent].kind!=k || (k==USE && parent!=s->nodes))return 0;
            space(&in);if(!take(&in,'>'))return 0;
            s->node[parent].next=(unsigned short)(s->nodes+1);
            parent=s->node[parent].parent;--depth;continue;
        }
        if((s->nodes==NODES && k!=STYLESHEET) || depth==DEPTH || (!parent && s->nodes) || (k==SVG)!=(parent==0))return 0;
        const char *start=in.p;char q=0;
        while(in.p<in.end){
            char c=*in.p;
            if(q){if(c==q)q=0;}
            else if(c=='\'' || c=='"')q=c;
            else if(c=='>' || c=='/')break;
            else if(c=='<')return 0;
            ++in.p;
        }
        Span raw={start,in.p};int empty=take(&in,'/');
        if(!take(&in,'>') || (k==EDITOR_VIEW && (!empty || parent!=1 || !(editors&SOD))))return 0;
        int parsed=attrs(raw,a,(unsigned)k,editors);
        if(!parsed)return 0;
        if (k==STYLESHEET) {
            unsigned container=s->node[parent].kind;
            if (container!=SVG && container!=G && container!=DEFS) return 0;
            for (unsigned i=0;i<ATTRS;++i)
                if (a[i].p && i!=TYPE) return 0;
            if ((a[TYPE].p && !eq(a[TYPE],"text/css")) ||
                (!empty && !read_stylesheet(s,&in))) return 0;
            continue;
        }
        if (a[TYPE].p || (a[CLASS].p && a[CLASS].end-a[CLASS].p>CLASS_BYTES)) return 0;
        if(!parent){editors=(unsigned)parsed-1;xlink=eq(a[NS_XLINK],"http://www.w3.org/1999/xlink");}
        if((a[NS_XLINK].p && (parent || !xlink)) || (a[XHREF].p && !xlink) ||
           ((a[HREF].p || a[XHREF].p) && k!=USE) ||
           (k==USE && ((!a[HREF].p && !a[XHREF].p) ||
            (a[HREF].p && !fragment(a[HREF])) || (a[XHREF].p && !fragment(a[XHREF])))))return 0;
        if((a[NS].p && (parent || !eq(a[NS],"http://www.w3.org/2000/svg"))) ||
           (!parent && !a[NS].p) || (a[NS_SVG].p && !eq(a[NS_SVG],"http://www.w3.org/2000/svg")))return 0;
        unsigned n=++s->nodes;
        s->node[n]=(Node){raw,(unsigned char)k,(unsigned short)parent,(unsigned short)(n+1)};
        s->id[n]=a[ID];
        if(a[ID].p){
            if(a[ID].end-a[ID].p>64 || a[ID].p==a[ID].end)return 0;
            for(const char *p=a[ID].p;p<a[ID].end;++p)if(!namechar(*p))return 0;
            for(unsigned i=1;i<n;++i)if(same(s->id[i],a[ID]))return 0;
        }
        if(k==TEXT && !empty){
            /* A label is a leaf. The immutable source bounds its text span. */
            const char *end=memchr(in.p,'<',(size_t)(in.end-in.p));
            if(!end || end-in.p>TEXT_CHARS*8 || text_chars((Span){in.p,end},NULL)<0)return 0;
            in.p=end;
            if(!prefix(in,"</text",6))return 0;
            in.p+=6;space(&in);
            if(!take(&in,'>'))return 0;
        }else if(!empty){parent=n;++depth;}
    }
    return !parent && s->nodes;
}
/* Decimal parsing is independent of CRT locale and has a finite work and
 * magnitude bound before any transform or integer conversion. */
static int number(Span *s,double *out)
{
    space(s);const char *start=s->p;int neg=take(s,'-');if(!neg)take(s,'+');
    double v=0,scale=0.1;unsigned n=0;
    while(s->p<s->end && digit(*s->p)){if(++n>24)return 0;v=v*10+(*s->p++-'0');}
    if(take(s,'.'))while(s->p<s->end && digit(*s->p)){if(++n>24)return 0;v+=(*s->p++-'0')*scale;scale*=0.1;}
    if(!n)return 0;
    if(take(s,'e') || take(s,'E')){
        int minus=take(s,'-');if(!minus)take(s,'+');
        if(s->p==s->end || !digit(*s->p))return 0;
        unsigned e=0;
        while(s->p<s->end && digit(*s->p)){e=e*10+(*s->p++-'0');if(e>16 || s->p-start>32)return 0;}
        while(e--)v*=minus?0.1:10;
    }
    if(v>1000000)return 0;
    *out=neg?-v:v;return 1;
}
static int scalar(Span s,double *x,int pc)
{
    if(!s.p || !number(&s,x))return 0;
    if(pc && take(&s,'%'))*x*=0.01;
    space(&s);return s.p==s.end;
}
static int seq(Span *s,double *v,unsigned n,int comma)
{
    for(unsigned i=0;i<n;++i){space(s);if(i || comma)take(s,',');if(!number(s,v+i))return 0;}return 1;
}
static int length(Span s,double *x)
{
    if(!s.p || !number(&s,x))return 0;
    if(eq(s,"px"))return 1;
    if(eq(s,"mm"))*x*=96.0/25.4;
    else if(eq(s,"cm"))*x*=96.0/2.54;
    else if(eq(s,"in"))*x*=96;
    else if(eq(s,"pt"))*x*=96.0/72;
    else if(eq(s,"pc"))*x*=16;
    else if(s.p!=s.end)return 0;
    return 1;
}
static int font_style(Span *a,Font *font)
{
    if(a[FONT_SIZE].p && (!length(a[FONT_SIZE],&font->size) || font->size<=0 || font->size>512))return 0;
    if(a[LETTER_SPACING].p){
        if(eq(a[LETTER_SPACING],"normal"))font->spacing=0;
        else if(!length(a[LETTER_SPACING],&font->spacing) || font->spacing < -128 || font->spacing>128)return 0;
    }
    if(a[TEXT_ANCHOR].p){
        if(eq(a[TEXT_ANCHOR],"start"))font->anchor=0;
        else if(eq(a[TEXT_ANCHOR],"middle"))font->anchor=1;
        else if(eq(a[TEXT_ANCHOR],"end"))font->anchor=2;
        else return 0;
    }
    /* The bundled face supplies every label. A family hint is inert. */
    Span family=a[FONT_FAMILY];
    if(family.p){
        if(family.p==family.end || family.end-family.p>96)return 0;
        while(family.p<family.end){
            char c=*family.p++;
            if(!aletter(c) && !digit(c) && c!=' ' && c!='-' && c!='_' && c!=',' && c!='\"' && c!='\'')return 0;
        }
    }
    return 1;
}
static Matrix mul(Matrix a,Matrix b)
{
    return (Matrix){a.a*b.a+a.c*b.b,a.b*b.a+a.d*b.b,a.a*b.c+a.c*b.d,a.b*b.c+a.d*b.d,
                    a.a*b.e+a.c*b.f+a.e,a.b*b.e+a.d*b.f+a.f};
}
static Pt map(Matrix m,Pt p){return (Pt){m.a*p.x+m.c*p.y+m.e,m.b*p.x+m.d*p.y+m.f};}
static int bounded(double a,double lim){return a>=-lim && a<=lim;}
static int valid(Matrix m)
{
    return bounded(m.a,1e6) && bounded(m.b,1e6) && bounded(m.c,1e6) && bounded(m.d,1e6) &&
           bounded(m.e,1e8) && bounded(m.f,1e8);
}
static Matrix rotated(double degrees,double cx,double cy)
{
    double c,t;
    int q=(int)(degrees/90);
    if(degrees==q*90){
        static const signed char quadrants[]={1,0,-1,0,1};
        unsigned i=(unsigned)q&3;
        c=quadrants[i];t=quadrants[(i+3)&3];
    }else{
        double a=degrees*0.017453292519943295;
        c=cos(a);t=sin(a);
    }
    return (Matrix){c,t,-t,c,(1-c)*cx+t*cy,(1-c)*cy-t*cx};
}
static int transform(Span s,Matrix *m)
{
    if(!s.p)return 1;
    for(unsigned step=0;s.p<s.end && step<8;++step){
        Span op=name(&s);double a[6];Matrix n=ident;space(&s);if(!take(&s,'('))return 0;
        if(eq(op,"matrix")){
            if(!seq(&s,a,6,0))return 0;
            n=(Matrix){a[0],a[1],a[2],a[3],a[4],a[5]};
        }else if(eq(op,"translate") || eq(op,"scale")){
            if(!number(&s,a))return 0;
            space(&s);a[1]=eq(op,"scale")?a[0]:0;
            if(s.p<s.end && *s.p!=')' && !seq(&s,a+1,1,1))return 0;
            if(eq(op,"scale")){n.a=a[0];n.d=a[1];}else{n.e=a[0];n.f=a[1];}
        }else if(eq(op,"rotate")){
            if(!number(&s,a))return 0;
            a[1]=a[2]=0;
            int separated=gap(&s);
            if(s.p<s.end && *s.p!=')' && ((!separated && *s.p!=',') || !seq(&s,a+1,2,1)))return 0;
            n=rotated(a[0],a[1],a[2]);
        }else return 0;
        space(&s);if(!take(&s,')'))return 0;
        *m=mul(*m,n);if(!valid(*m))return 0;
        space(&s);if(take(&s,',')){space(&s);if(s.p==s.end)return 0;}
    }
    return s.p==s.end;
}
static int css_space(Span *s)
{
    space(s);
    while (prefix(*s,"/*",2)) {
        s->p += 2;
        if (!close_sequence(s,"*/",2)) return 0;
        space(s);
    }
    return 1;
}

static int declarations(Span s, Span *a, int root_inline, int sheet)
{
    if (!s.p) return 1;
    if (sheet && !css_space(&s)) return 0;
    while(s.p<s.end){
        const char *key=s.p;while(s.p<s.end && (aletter(*s.p) || *s.p=='-'))++s.p;
        Span k={key,s.p};space(&s);if(!take(&s,':'))return 0;
        const char *v=s.p;
        while (s.p<s.end && *s.p!=';') {
            if (sheet && (memchr("!{}<>@",*s.p,6) || prefix(s,"/*",2))) return 0;
            ++s.p;
        }
        Span value=trim((Span){v,s.p});
        if (sheet && value.p==value.end) return 0;
        int id=table(k,attr_name,ATTRS);
        switch(id){
        case FILL:case FILL_RULE:case FILL_OPACITY:case STROKE:case STROKE_WIDTH:case STROKE_OPACITY:
        case STROKE_CAP:case STROKE_JOIN:case DASH_ARRAY:case DASH_OFFSET:case MITER_LIMIT:case CLIP_PATH:case CLIP_RULE:case STOP_COLOR:case STOP_OPACITY:
        case FONT_SIZE:case FONT_FAMILY:case LETTER_SPACING:case TEXT_ANCHOR:
            a[id]=value;break;
        case ENABLE_BG:
            if (!root_inline) return 0;
            a[id]=value;break;
        default:return 0;
        }
        take(&s,';');
        if (sheet) {
            if (!css_space(&s)) return 0;
        } else space(&s);
    }
    return 1;
}

static int css_ident_start(char c)
{
    return aletter(c) || c=='_' || c=='-';
}

static int stylesheet(Svg *s, Span in)
{
    if (!css_space(&in)) return 0;
    while (in.p<in.end) {
        unsigned first_rule=s->rules;
        do {
            if (s->rules==TB_SVG_RULES || !css_space(&in) || !take(&in,'.') || in.p==in.end)
                return 0;
            const char *start=in.p;
            if (*in.p=='-') ++in.p;
            if (in.p==in.end || !css_ident_start(*in.p)) return 0;
            do { ++in.p; } while (in.p<in.end && (css_ident_start(*in.p) || digit(*in.p)));
            if (in.p-start>CLASS_NAME_BYTES) return 0;
            s->rule[s->rules++]=(TbSvgRule){(unsigned short)(start-s->source),
                (unsigned char)(in.p-start),0,0};
            if (!css_space(&in)) return 0;
        } while (take(&in,','));
        if (!take(&in,'{')) return 0;
        const char *end=memchr(in.p,'}',(size_t)(in.end-in.p));
        Span a[ATTRS]={0};
        if (!end || !declarations((Span){in.p,end},a,0,1)) return 0;
        unsigned first=s->decls;
        for (unsigned i=0;i<ATTRS;++i) {
            if (!a[i].p) continue;
            if (s->decls==TB_SVG_DECLS) return 0;
            s->decl[s->decls++]=(TbSvgDecl){(unsigned short)(a[i].p-s->source),
                (unsigned short)(a[i].end-a[i].p),(unsigned char)i};
        }
        for (unsigned i=first_rule;i<s->rules;++i) {
            s->rule[i].first=(unsigned char)first;
            s->rule[i].count=(unsigned char)(s->decls-first);
        }
        in.p=end+1;
        if (!css_space(&in)) return 0;
    }
    return 1;
}

static int class_paint(Svg *s, Span classes, Span *a)
{
    if (!spend(s,s->rules*((unsigned)(classes.end-classes.p)+1))) return 0;
    uint32_t matched=0;
    while (classes.p<classes.end) {
        const char *start=classes.p;
        while (classes.p<classes.end && !ws(*classes.p)) ++classes.p;
        unsigned length=(unsigned)(classes.p-start);
        for (unsigned i=0;i<s->rules;++i) {
            const TbSvgRule *r=&s->rule[i];
            if (r->length==length && !memcmp(start,s->source+r->start,length))
                matched|=UINT32_C(1)<<i;
        }
        space(&classes);
    }
    /* Equal specificity. Apply the matching rules in stylesheet order. */
    for (unsigned i=0;matched;++i,matched>>=1) {
        if (!(matched&1)) continue;
        const TbSvgRule *r=&s->rule[i];
        for (unsigned j=r->first;j<(unsigned)r->first+r->count;++j) {
            const TbSvgDecl *d=&s->decl[j];
            const char *p=s->source+d->start;
            a[d->property]=(Span){p,p+d->length};
        }
    }
    return 1;
}

static int attributes(Svg *s,unsigned i,Span *a)
{
    /* xml() has already checked prefix bindings for these immutable spans. */
    if (!attrs(s->node[i].attrs,a,s->node[i].kind,EDITOR_NAMES)) return 0;
    if (s->rules && a[CLASS].p && !class_paint(s,a[CLASS],a)) return 0;
    a[CLASS]=(Span){0};
    return declarations(a[STYLE],a,i==1,0);
}
static int paint(Span *a,Paint *p)
{
    if(a[FILL].p)p->fill=a[FILL];
    if(a[STROKE].p)p->stroke=a[STROKE];
    if(a[STROKE_CAP].p)p->cap=a[STROKE_CAP];
    if(a[STROKE_JOIN].p)p->join=a[STROKE_JOIN];
    if(a[DASH_ARRAY].p)p->dash=a[DASH_ARRAY];
    if(a[DASH_OFFSET].p)p->offset=a[DASH_OFFSET];
    if(a[MITER_LIMIT].p && (!scalar(a[MITER_LIMIT],&p->miter,0) || p->miter<1))return 0;
    if(a[STROKE_WIDTH].p && (!scalar(a[STROKE_WIDTH],&p->sw,0) || p->sw<0))return 0;
    if(a[STROKE_OPACITY].p && (!scalar(a[STROKE_OPACITY],&p->stroke_opacity,1) ||
       p->stroke_opacity<0 || p->stroke_opacity>1))return 0;
    if(a[FILL_OPACITY].p && (!scalar(a[FILL_OPACITY],&p->opacity,1) || p->opacity<0 || p->opacity>1))return 0;
    if(a[FILL_RULE].p){if(eq(a[FILL_RULE],"evenodd"))p->odd=1;else if(eq(a[FILL_RULE],"nonzero"))p->odd=0;else return 0;}
    return 1;
}
static int hex(char c){return digit(c)?c-'0':c>='a' && c<='f'?c-'a'+10:c>='A' && c<='F'?c-'A'+10:-1;}
static int color(Span a,uint32_t *rgb)
{
    if(!a.p || eq(a,"black")){*rgb=0;return 1;}
    if(eq(a,"white")){*rgb=0xffffffu;return 1;}
    if(eq(a,"red")){*rgb=0xff0000u;return 1;}
    if(eq(a,"green")){*rgb=0x008000u;return 1;}
    if(eq(a,"blue")){*rgb=0x0000ffu;return 1;}
    if(eq(a,"lime")){*rgb=0x00ff00u;return 1;}
    if(prefix(a,"rgb(",4)){
        uint32_t color=0;
        int percent=0;
        a.p+=4;
        for(unsigned i=0;i<3;++i){
            double value;
            if(!number(&a,&value))return 0;
            int unit=take(&a,'%');
            if(!i)percent=unit;
            if(unit!=percent)return 0;
            if(percent)value=value*255/100;
            unsigned channel=value<=0?0:value>=255?255:(unsigned)(value+0.5);
            color=(color<<8)|channel;
            space(&a);
            if(!take(&a,i==2?')':','))return 0;
        }
        if(a.p!=a.end)return 0;
        *rgb=color;return 1;
    }
    if(!take(&a,'#') || (a.end-a.p!=3 && a.end-a.p!=6))return 0;
    int small=a.end-a.p==3;uint32_t v=0;
    for(unsigned i=0;i<3;++i){int h=hex(*a.p++),l=small?h:hex(*a.p++);if(h<0 || l<0)return 0;v=(v<<8)|(unsigned)(h*16+l);}
    *rgb=v;return 1;
}
static unsigned reference(Svg *s,Span a,unsigned kind)
{
    if(!prefix(a,"url(#",5) || a.end-a.p<7 || a.end[-1]!=')')return 0;
    a.p+=5;--a.end;
    for(unsigned i=1;i<=s->nodes;++i){
        if(s->node[i].kind!=kind || !same(s->id[i],a))continue;
        unsigned parent=s->node[s->node[i].parent].kind;
        if(parent==DEFS || ((kind==GRAD || kind==MASK || kind==CLIP) && (parent==SVG || parent==G)))return i;
    }
    return 0;
}
static unsigned local_target(Svg *s,Span link)
{
    if(!link.p)return 0;
    ++link.p; /* XML parsing has already validated the local fragment. */
    for(unsigned i=1;i<=s->nodes;++i){
        if(!spend(s,1))return 0;
        if(same(s->id[i],link))return i;
    }
    return 0;
}
static int fixed(double v){return (int)(v*16+(v<0?-0.5:0.5));}
static int edge(Svg *s,Pt a,Pt b)
{
    if(!bounded(a.x,1440) || !bounded(a.y,1440) || !bounded(b.x,1440) || !bounded(b.y,1440))return 0;
    int x=fixed(a.x),y=fixed(a.y),x1=fixed(b.x),y1=fixed(b.y);
    if(y==y1)return 1;
    if(s->edges==EDGES)return 0;
    Edge e={(short)x,(short)y,(short)x1,(short)y1,1};
    if(y>y1)e=(Edge){(short)x1,(short)y1,(short)x,(short)y,-1};
    s->edge[s->edges++]=e;return 1;
}
static int rounded_contour(Svg *s,Matrix m,double x,double y,double w,double h,double rx,double ry);
/* A round stroke is the union of capsules along the flattened centerline.
 * Each capsule has the same winding; overlapping joins never punch holes. */
static int dash_segment(Svg *s,Dash *d,Pt a,Pt b);
static int segment(Svg *s,Pt a,Pt b,double radius,Dash *dash)
{
    if(dash)return dash_segment(s,dash,a,b);
    if(!radius)return edge(s,a,b);
    double x=b.x-a.x,y=b.y-a.y,len=sqrt(x*x+y*y);
    if(!len)return 1;
    double ux=x/len,uy=y/len;
    Matrix at={ux,uy,-uy,ux,a.x,a.y};
    return spend(s,16) && rounded_contour(s,at,-radius,-radius,len+2*radius,2*radius,radius,radius);
}
static Pt mid(Pt a,Pt b){return (Pt){(a.x+b.x)*0.5,(a.y+b.y)*0.5};}
static int cubic(Svg *s,Pt a,Pt b,Pt c,Pt d,unsigned depth,double radius,Dash *dash)
{
    /* The second differences detect turns/cusps too, unlike just testing
     * deviation from the infinite endpoint chord. Flatten in DEVICE space. */
    if(!spend(s,1))return 0;
    double tolerance=dash && dash->count?0.045:0.20;
    if(bounded(a.x-2*b.x+c.x,tolerance) && bounded(a.y-2*b.y+c.y,tolerance) &&
       bounded(b.x-2*c.x+d.x,tolerance) && bounded(b.y-2*c.y+d.y,tolerance))return segment(s,a,d,radius,dash);
    if(depth==CURVE_DEPTH)return 0;
    Pt ab=mid(a,b),bc=mid(b,c),cd=mid(c,d),abc=mid(ab,bc),bcd=mid(bc,cd),p=mid(abc,bcd);
    return cubic(s,a,ab,abc,p,depth+1,radius,dash) && cubic(s,p,bcd,cd,d,depth+1,radius,dash);
}
static int outline_curve(Svg *s,Matrix m,Pt a,Pt b,Pt c,Pt d,double radius,Dash *dash)
{
    a=map(m,a);b=map(m,b);c=map(m,c);d=map(m,d);
    if(!bounded(b.x,2880) || !bounded(b.y,2880) || !bounded(c.x,2880) || !bounded(c.y,2880))return 0;
    return cubic(s,a,b,c,d,0,radius,dash);
}
static int curve(Svg *s,Matrix m,Pt a,Pt b,Pt c,Pt d)
{
    return outline_curve(s,m,a,b,c,d,0,NULL);
}
static Pt add(Pt a,Pt b){return (Pt){a.x+b.x,a.y+b.y};}
static Pt reflect(Pt a,Pt b){return (Pt){2*a.x-b.x,2*a.y-b.y};}
static Pt two_thirds(Pt a,Pt b){return (Pt){a.x+(b.x-a.x)*(2.0/3),a.y+(b.y-a.y)*(2.0/3)};}
static int arc_flag(Span *s,int *flag)
{
    space(s);take(s,',');space(s);
    if(take(s,'0')){*flag=0;return 1;}
    if(take(s,'1')){*flag=1;return 1;}
    return 0;
}
static double norm(Pt p){return sqrt(p.x*p.x+p.y*p.y);}
static Pt arc_half(Pt a,Pt b,int sweep)
{
    /* Directed bisector of a sweep no larger than pi. Unlike a+b normalized,
     * it still has a well-defined direction for opposite unit vectors. */
    double c=0.5*norm(add(a,b)),t=(sweep?0.5:-0.5)*norm((Pt){a.x-b.x,a.y-b.y});
    return (Pt){a.x*c-a.y*t,a.x*t+a.y*c};
}
static int arc_cubic(Svg *s,Matrix ellipse,Pt a,Pt b,Pt first,Pt last,int sweep,double radius,Dash *dash)
{
    double t=0.5*norm((Pt){a.x-b.x,a.y-b.y});
    double k=(sweep?4.0/3:-4.0/3)*t/(1+0.5*norm(add(a,b)));
    Pt c=map(ellipse,(Pt){a.x-k*a.y,a.y+k*a.x}),d=map(ellipse,(Pt){b.x+k*b.y,b.y-k*b.x});
    if(!bounded(c.x,2880) || !bounded(c.y,2880) || !bounded(d.x,2880) || !bounded(d.y,2880))return 0;
    return cubic(s,first,c,d,last,0,radius,dash);
}
/* SVG endpoint arc in normalized ellipse coordinates. Radii correction, center
 * and directed midpoint are derived from the half chord. No atan2 or repeated
 * trig: split into at most four <=90 degree cubics, then reuse device-space
 * flattening, bounds and the usual fill/clip/round-stroke edge arena. */
#if defined(__GNUC__)
__attribute__((noinline)) /* Keep arc-only temporaries off ordinary path frames. */
#endif
static int arc(Svg *s,Matrix m,Pt p,Pt q,const double *v,int large,int sweep,double radius,Dash *dash)
{
    if(p.x==q.x && p.y==q.y)return 1;
    double rx=fabs(v[0]),ry=fabs(v[1]);Pt first=map(m,p),last=map(m,q);
    if(!rx || !ry)return segment(s,first,last,radius,dash);
    if(stopped(s) || !spend(s,24))return 0;
    Matrix axis=rotated(v[2],0,0);
    Pt h=map((Matrix){axis.a,-axis.b,axis.b,axis.a,0,0},(Pt){(p.x-q.x)*0.5,(p.y-q.y)*0.5});
    h.x/=rx;h.y/=ry;
    double r=norm(h);
    if(!r)return 0;
    h.x/=r;h.y/=r;
    double f=0;
    if(r>1){rx*=r;ry*=r;r=1;}
    else f=(large==sweep?-1:1)*sqrt((1-r)*(1+r));
    Pt o={f*h.y,-f*h.x};
    Pt a={r*h.x-o.x,r*h.y-o.y},b={-r*h.x-o.x,-r*h.y-o.y};
    axis.a*=rx;axis.b*=rx;axis.c*=ry;axis.d*=ry;
    Pt off=map(axis,o);axis.e=(p.x+q.x)*0.5+off.x;axis.f=(p.y+q.y)*0.5+off.y;
    Matrix ellipse=mul(m,axis);
    if(!valid(ellipse))return 0;
    if(!large && r*r<=0.5)return arc_cubic(s,ellipse,a,b,first,last,sweep,radius,dash);
    Pt half=sweep?(Pt){-h.y,h.x}:(Pt){h.y,-h.x},middle=map(ellipse,half);
    if(!large || r==1)
        return arc_cubic(s,ellipse,a,half,first,middle,sweep,radius,dash) &&
               arc_cubic(s,ellipse,half,b,middle,last,sweep,radius,dash);
    Pt l=arc_half(a,half,sweep),n=arc_half(half,b,sweep),left=map(ellipse,l),right=map(ellipse,n);
    return arc_cubic(s,ellipse,a,l,first,left,sweep,radius,dash) && arc_cubic(s,ellipse,l,half,left,middle,sweep,radius,dash) &&
           arc_cubic(s,ellipse,half,n,middle,right,sweep,radius,dash) && arc_cubic(s,ellipse,n,b,right,last,sweep,radius,dash);
}
static void dash_reset(Dash *d);
static int dash_finish(Svg *s,Dash *d,int closed);
static int path(Svg *s,Matrix m,Span in,double radius,Dash *dash)
{
    if(!in.p)return 0;
    Pt p={0,0},start={0,0},last={0,0};char cmd=0,prev=0;int sub=0,started=0;
    while(in.p<in.end){
        space(&in);if(in.p==in.end)break;
        if(!spend(s,16))return 0;
        int explicit_cmd=aletter(*in.p);if(explicit_cmd)cmd=*in.p++;
        int rel=cmd>='a' && cmd<='z';char op=rel?(char)(cmd-'a'+'A'):cmd;
        if(!started && op!='M')return 0;
        if(op=='Z' && explicit_cmd){
            if(!segment(s,map(m,p),map(m,start),radius,dash) ||
               (dash && !dash_finish(s,dash,1)))return 0;
            p=start;cmd=0;prev='Z';sub=0;continue;
        }
        unsigned n=op=='C'?6:op=='A'?5:op=='S'||op=='Q'?4:op=='H'||op=='V'?1:
                   op=='M'||op=='L'||op=='T'?2:0;
        double v[6];int large=0,sweep=0;
        if(op=='A'){
            if(!seq(&in,v,3,!explicit_cmd))return 0;
            if(!gap(&in) && (in.p==in.end || *in.p!=','))return 0;
            if(!arc_flag(&in,&large) || !arc_flag(&in,&sweep) || !seq(&in,v+3,2,1))return 0;
        }else if(!n || !seq(&in,v,n,!explicit_cmd))return 0;
        Pt end=op=='H'?(Pt){v[0]+(rel?p.x:0),p.y}:op=='V'?(Pt){p.x,v[0]+(rel?p.y:0)}:
                   (Pt){v[n-2]+(rel?p.x:0),v[n-1]+(rel?p.y:0)};
        if(!bounded(end.x,1e6) || !bounded(end.y,1e6))return 0;
        if(op=='M'){
            if(dash){if(sub && !dash_finish(s,dash,0))return 0;}
            else if(sub && (radius || !edge(s,map(m,p),map(m,start))))return 0;
            p=start=end;started=sub=1;cmd=rel?'l':'L';prev='M';continue;
        }
        sub=1;
        Pt off=rel?p:(Pt){0,0},a,b;
        if(op=='C' || op=='S' || op=='Q' || op=='T'){
            if(op=='C'){a=add(off,(Pt){v[0],v[1]});b=add(off,(Pt){v[2],v[3]});last=b;}
            else if(op=='S'){a=prev=='C'||prev=='S'?reflect(p,last):p;b=add(off,(Pt){v[0],v[1]});last=b;}
            else{
                last=op=='Q'?add(off,(Pt){v[0],v[1]}):prev=='Q'||prev=='T'?reflect(p,last):p;
                a=two_thirds(p,last);b=two_thirds(end,last);
            }
            if(!outline_curve(s,m,p,a,b,end,radius,dash))return 0;
        }else if(op=='A'){
            if(!arc(s,m,p,end,v,large,sweep,radius,dash))return 0;
        }else if(!segment(s,map(m,p),map(m,end),radius,dash))return 0;
        p=end;prev=op;
    }
    return started && (!sub || (dash?dash_finish(s,dash,0):!radius && edge(s,map(m,p),map(m,start))));
}
static int dim(Span a,double *v){return !a.p || length(a,v);}
static int rounded_contour(Svg *s,Matrix m,double x,double y,double w,double h,double rx,double ry)
{
    const double k=0.5522847498307936;
    Pt from[4]={{x+w-rx,y},{x+w,y+h-ry},{x+rx,y+h},{x,y+ry}};
    Pt to[4]={{x+w,y+ry},{x+w-rx,y+h},{x,y+h-ry},{x+rx,y}};
    Pt c1[4]={{x+w-rx+rx*k,y},{x+w,y+h-ry+ry*k},{x+rx-rx*k,y+h},{x,y+ry-ry*k}};
    Pt c2[4]={{x+w,y+ry-ry*k},{x+w-rx+rx*k,y+h},{x,y+h-ry+ry*k},{x+rx-rx*k,y}};
    for(unsigned i=0;i<4;++i){
        if(!edge(s,map(m,to[(i+3)%4]),map(m,from[i])))return 0;
        if(rx && !curve(s,m,from[i],c1[i],c2[i],to[i]))return 0;
    }
    return 1;
}
static int polygon(Svg *s,Span in,Matrix m,double radius)
{
    double v[2];if(!in.p || !seq(&in,v,2,0))return 0;
    Pt start=map(m,(Pt){v[0],v[1]}),prev=start;
    for(unsigned n=1;;++n){
        space(&in);if(in.p==in.end)return n>=3 && segment(s,prev,start,radius,NULL);
        if(!spend(s,16) || !seq(&in,v,2,1))return 0;
        Pt next=map(m,(Pt){v[0],v[1]});if(!segment(s,prev,next,radius,NULL))return 0;prev=next;
    }
}
static int shape(Svg *s,unsigned kind,Span *a,Matrix m,Paint p)
{
    uint32_t ink,stroke;double grow=0;
    if(p.stroke.p && !eq(p.stroke,"none") && p.sw>0){
        /* Only an opaque, same-color rounded rectangle stroke can be
         * represented by its outer filled contour without changing paint. */
        if(kind!=RECT || p.opacity!=1 || p.stroke_opacity!=1 || !eq(p.join,"round") ||
           !color(p.fill,&ink) || !color(p.stroke,&stroke) || ink!=stroke)return 0;
        grow=p.sw*0.5;
    }
    if(kind==PATH)return path(s,m,a[D],0,NULL);
    if(kind==POLYGON)return polygon(s,a[POINTS],m,0);
    double x=0,y=0,w=0,h=0,rx=0,ry=0;
    if(kind==RECT){
        if(!dim(a[X],&x) || !dim(a[Y],&y) || !dim(a[WIDTH],&w) || !dim(a[HEIGHT],&h) ||
           !dim(a[RX],&rx) || !dim(a[RY],&ry))return 0;
        if(!a[RX].p)rx=ry;
        if(!a[RY].p)ry=rx;
    }else{
        if(!dim(a[CX],&x) || !dim(a[CY],&y) || !dim(a[kind==CIRCLE?R:RX],&rx))return 0;
        if(kind==ELLIPSE){if(!dim(a[RY],&ry))return 0;}else ry=rx;
        w=2*rx;h=2*ry;x-=rx;y-=ry;
    }
    if(w<0 || h<0 || rx<0 || ry<0)return 0;
    if(!w || !h)return 1;
    if(rx>w*.5)rx=w*.5;
    if(ry>h*.5)ry=h*.5;
    if(!rx || !ry)rx=ry=0;
    x-=grow;y-=grow;w+=2*grow;h+=2*grow;rx+=grow;ry+=grow;
    return rounded_contour(s,m,x,y,w,h,rx,ry);
}

/* Parse a single SVG subpath segment. Do not stroke an implicitly closed
 * fill contour, or approximate the joins of arbitrary SVG paths. */
static int single_segment(Span in,Pt *a,Pt *b,int *empty)
{
    double v[2];
    if(!in.p)return 0;
    space(&in);
    if(!take(&in,'M') && !take(&in,'m'))return 0;
    int relative=in.p[-1]=='m';
    if(!seq(&in,v,2,0))return 0;
    *a=(Pt){v[0],v[1]};*b=*a;
    space(&in);
    if(in.p==in.end){*empty=1;return 1;}
    char op=*in.p;
    int implicit=!aletter(op);
    if(implicit)op=relative?'l':'L';else ++in.p;
    if(op=='L' || op=='l'){
        if(!seq(&in,v,2,implicit))return 0;
        *b=(Pt){v[0]+(op=='l'?a->x:0),v[1]+(op=='l'?a->y:0)};
    }else if(op=='H' || op=='h' || op=='V' || op=='v'){
        if(!number(&in,v))return 0;
        if(op=='H' || op=='h')b->x=v[0]+(op=='h'?a->x:0);
        else b->y=v[0]+(op=='v'?a->y:0);
    }else return 0;
    space(&in);return in.p==in.end;
}
static int dashed_shape(Svg *s,unsigned k,Span *a,Matrix m,Paint p);
static int stroke_shape(Svg *s,unsigned kind,Span *a,Matrix m,Paint p,int *odd)
{
    double h=p.sw*.5;
    *odd=kind==CIRCLE;
    if(kind==CIRCLE){
        double x=0,y=0,r=0;
        if(!dim(a[CX],&x) || !dim(a[CY],&y) || !dim(a[R],&r) || r<0)return 0;
        if(!r)return 1;
        double outer=r+h,inner=r-h;
        return rounded_contour(s,m,x-outer,y-outer,2*outer,2*outer,outer,outer) &&
               (inner<=0 || rounded_contour(s,m,x-inner,y-inner,2*inner,2*inner,inner,inner));
    }
    Pt u={0,0},v={0,0};int empty=0;
    if(kind==LINE){
        if(!dim(a[X1],&u.x) || !dim(a[Y1],&u.y) || !dim(a[X2],&v.x) || !dim(a[Y2],&v.y))return 0;
    }else if(kind!=PATH)return 0;
    else if(!single_segment(a[D],&u,&v,&empty))return dashed_shape(s,kind,a,m,p);
    if(empty)return 1;
    int round=eq(p.cap,"round"),square=eq(p.cap,"square");
    if(p.cap.p && !round && !square && !eq(p.cap,"butt"))return 0;
    double dx=v.x-u.x,dy=v.y-u.y,len,ux=1,uy=0;
    if(!dy)len=dx<0?-dx:dx;
    else if(!dx)len=dy<0?-dy:dy;
    else len=sqrt(dx*dx+dy*dy);
    if(len){ux=dx/len;uy=dy/len;}
    else if(!round && !square)return 1;
    double ext=(round || square)?h:0,corner=round?h:0;
    Matrix at=mul(m,(Matrix){ux,uy,-uy,ux,u.x,u.y});
    return valid(at) && rounded_contour(s,at,-ext,-h,len+2*ext,2*h,corner,corner);
}


static Pt shift(Pt p,Pt direction,double distance)
{
    return (Pt){p.x+direction.x*distance,p.y+direction.y*distance};
}
static double cross(Pt a,Pt b){return a.x*b.y-a.y*b.x;}
static int triangle(Svg *s,Pt a,Pt b,Pt c)
{
    if(cross((Pt){b.x-a.x,b.y-a.y},(Pt){c.x-a.x,c.y-a.y})<0){Pt t=b;b=c;c=t;}
    return edge(s,a,b) && edge(s,b,c) && edge(s,c,a);
}
static int dash_strip(Svg *s,Pt a,Pt b,Pt u,double r)
{
    Pt n={-u.y,u.x},al=shift(a,n,r),ar=shift(a,n,-r),bl=shift(b,n,r),br=shift(b,n,-r);
    return edge(s,al,ar) && edge(s,ar,br) && edge(s,br,bl) && edge(s,bl,al);
}
static int dash_disk(Svg *s,Pt at,double r)
{
    return rounded_contour(s,ident,at.x-r,at.y-r,2*r,2*r,r,r);
}
static int dash_cap(Svg *s,const Dash *d,Pt p,Pt u,int first)
{
    if(d->cap==DASH_BUTT)return 1;
    if(d->cap==DASH_ROUND)return dash_disk(s,p,d->radius);
    Pt end=shift(p,u,first?-d->radius:d->radius);
    return first?dash_strip(s,end,p,u,d->radius):dash_strip(s,p,end,u,d->radius);
}
static int dash_join(Svg *s,const Dash *d,Pt p,Pt u,Pt v)
{
    double turn=cross(u,v),dot=u.x*v.x+u.y*v.y;
    if(fabs(turn)<1e-8 && dot>0)return 1;
    if(d->join==DASH_ROUND)return dash_disk(s,p,d->radius);
    double sign=turn<0?d->radius:-d->radius;
    Pt a=shift(p,(Pt){-u.y,u.x},sign),b=shift(p,(Pt){-v.y,v.x},sign);
    if(!triangle(s,p,a,b))return 0;
    /* |n1+n2|/(1+dot) <= miter limit. Fall back to bevel. */
    if(d->join!=DASH_MITER || dot<=-1 || dot<d->miter_dot)return 1;
    Pt tip=shift(p,(Pt){-u.y-v.y,u.x+v.x},sign/(1+dot));
    return triangle(s,a,tip,b);
}
static int dash_begin(Dash *d,Paint p,Matrix m)
{
    double scale2=m.a*m.a+m.b*m.b;
    /* Progress is measured along the flattened device-space curve. Lengths
     * and stroke width have a single scale only for similarity transforms. */
    if(scale2<=0 || !bounded(m.c*m.c+m.d*m.d-scale2,scale2*1e-6) ||
       !bounded(m.a*m.c+m.b*m.d,scale2*1e-6))return 0;
    double scale=sqrt(scale2),sum=0,offset=0;
    d->radius=p.sw*.5*scale;d->miter_dot=2/(p.miter*p.miter)-1;
    if(!bounded(d->radius,1440) || (p.offset.p && !scalar(p.offset,&offset,0)))return 0;
    d->cap=!p.cap.p || eq(p.cap,"butt")?DASH_BUTT:eq(p.cap,"round")?DASH_ROUND:eq(p.cap,"square")?DASH_SQUARE:0;
    d->join=!p.join.p || eq(p.join,"miter")?DASH_MITER:eq(p.join,"round")?DASH_ROUND:eq(p.join,"bevel")?DASH_BEVEL:0;
    if(!d->cap || !d->join)return 0;
    Span in=p.dash;
    if(!in.p || eq(in,"none")){d->initial_left=1e9;return 1;}
    int zero=0;
    for(;;){
        double value;
        if(d->count==DASH_VALUES || !number(&in,&value) || value<0)return 0;
        if(!value)zero=1;
        d->length[d->count++]=value*scale;sum+=value*scale;
        int separated=gap(&in);
        if(in.p==in.end)break;
        if(!take(&in,',') && !separated)return 0;
    }
    if(sum==0){d->count=0;d->initial_left=1e9;return 1;}
    /* Mixed zeros have special point-cap semantics; don't replace them with
     * thin segments or loop indefinitely. Bound the shortest device dash. */
    if(zero)return 0;
    for(unsigned i=0;i<d->count;++i)if(d->length[i]<1.0/64)return 0;
    d->period=d->count*(d->count&1?2:1);
    double phase=fmod(offset*scale,sum*(d->count&1?2:1));
    if(phase<0)phase+=sum*(d->count&1?2:1);
    for(unsigned i=0;i<d->period;++i){
        double width=d->length[i%d->count];
        if(phase<width){d->initial_index=i;d->initial_left=width-phase;return 1;}
        phase-=width;
    }
    d->initial_left=d->length[0]; /* Round-off at the end of the period. */
    return 1;
}
static void dash_reset(Dash *d)
{
    d->index=d->initial_index;d->left=d->initial_left;
    d->started=d->head_on=d->tail_on=d->continuous=0;
}
static int dash_finish(Svg *s,Dash *d,int closed)
{
    if(!d->started){
        if(!closed && d->head_on){
            Pt x={1,0};
            if(!dash_cap(s,d,d->head,x,1) || (d->cap==DASH_SQUARE && !dash_cap(s,d,d->head,x,0)))return 0;
        }
    }else if(closed && d->head_on && d->tail_on){
        if(!dash_join(s,d,d->head,d->tail_dir,d->head_dir))return 0;
    }else if((d->head_on && !dash_cap(s,d,d->head,d->head_dir,1)) ||
             (d->tail_on && !dash_cap(s,d,d->tail,d->tail_dir,0)))return 0;
    dash_reset(d);return 1;
}
static int dash_segment(Svg *s,Dash *d,Pt a,Pt b)
{
    if(!bounded(a.x,1440) || !bounded(a.y,1440) || !bounded(b.x,1440) || !bounded(b.y,1440) || stopped(s))return 0;
    Pt diff={b.x-a.x,b.y-a.y};double len=norm(diff);
    if(!len){if(!d->started){d->head=a;d->head_on=!(d->index&1);}return 1;}
    Pt u={diff.x/len,diff.y/len},start=a;
    double cursor=0;
    while(cursor<len){
        if(!spend(s,16))return 0;
        double left=len-cursor;
        int boundary=d->left<=left;
        if(boundary)cursor+=d->left;else cursor=len;
        Pt end=cursor>=len?b:shift(a,u,cursor);
        int on=!(d->index&1),connect=d->tail_on && d->continuous && on;
        if(d->tail_on && !connect && !dash_cap(s,d,d->tail,d->tail_dir,0))return 0;
        if(!d->started){d->head=start;d->head_dir=u;d->head_on=on;d->started=1;}
        else if(on && !connect && !dash_cap(s,d,start,u,1))return 0;
        if(on && ((connect && !dash_join(s,d,start,d->tail_dir,u)) || !dash_strip(s,start,end,u,d->radius)))return 0;
        d->tail=end;d->tail_dir=u;d->tail_on=on;d->continuous=!boundary;
        if(boundary){
            /* n stays small; wrap the odd list as two logical copies. */
            if(++d->index==d->period)d->index=0;
            d->left=d->length[d->index<d->count?d->index:d->index-d->count];
        }else d->left-=left;
        start=end;
    }
    return 1;
}
#if defined(__GNUC__)
__attribute__((noinline)) /* Dashed pattern and ellipse controls stay off the render stack. */
#endif
static int dashed_shape(Svg *s,unsigned k,Span *a,Matrix m,Paint p)
{
    Dash d={0};
    if(!dash_begin(&d,p,m))return 0;
    dash_reset(&d);
    if(k==PATH)return path(s,m,a[D],0,&d);
    if(k==LINE){
        Pt u={0,0},v={0,0};
        return dim(a[X1],&u.x) && dim(a[Y1],&u.y) && dim(a[X2],&v.x) && dim(a[Y2],&v.y) &&
               dash_segment(s,&d,map(m,u),map(m,v)) && dash_finish(s,&d,0);
    }
    if(k!=CIRCLE && k!=ELLIPSE)return 0;
    double x=0,y=0,rx=0,ry=0;
    if(!dim(a[CX],&x) || !dim(a[CY],&y) || !dim(a[k==CIRCLE?R:RX],&rx) ||
       !dim(a[RY],&ry) || rx<0 || ry<0)return 0;
    if(k==CIRCLE)ry=rx;
    if(!rx || !ry)return 1;
    const double c=0.5522847498307936;
    for(unsigned i=0;i<4;++i){
        static const signed char axis[][2]={{1,0},{0,1},{-1,0},{0,-1}};
        unsigned j=(i+1)&3;
        Pt u={x+axis[i][0]*rx,y+axis[i][1]*ry},v={x+axis[j][0]*rx,y+axis[j][1]*ry};
        Pt a1={u.x+axis[j][0]*rx*c,u.y+axis[j][1]*ry*c},a2={v.x+axis[i][0]*rx*c,v.y+axis[i][1]*ry*c};
        if(!outline_curve(s,m,u,a1,a2,v,0,&d))return 0;
    }
    return dash_finish(s,&d,1);
}

static int sample(int x){int a=x-2;return a/4+(a%4>0);}
enum { NONZERO, EVENODD, POSITIVE };
static int runs(Svg *s,unsigned begin,unsigned end,int y,int rule,Run *r)
{
    if(!spend(s,end-begin))return -1;
    unsigned n=0;int count=0;int limit=(int)s->out->w*4;
    for(unsigned i=begin;i<end;++i){
        const Edge *e=s->edge+i;
        if(y<e->y || y>=e->y1)continue;
        if(n==CROSSINGS)return -1;
        int numerator=(y-e->y)*(e->x1-e->x),den=e->y1-e->y;
        /* Round crossing UP in the fixed grid: samples exactly on the
         * left edge are included, and exactly on the right are excluded. */
        int x=e->x+numerator/den+(numerator%den>0);
        unsigned j=n++;
        while(j && s->cross[j-1].x>x){if(!spend(s,1))return -1;s->cross[j]=s->cross[j-1];--j;}
        s->cross[j]=(Crossing){(short)x,e->sign};
    }
    int winding=0,start=0;
    for(unsigned i=0;i<n;){
        int x=s->cross[i].x,old=winding;
        do{winding+=rule==EVENODD?1:s->cross[i].sign;++i;}while(i<n && s->cross[i].x==x);
        if(rule==EVENODD)winding&=1;
        int was=rule==POSITIVE?old>0:old!=0,inside=rule==POSITIVE?winding>0:winding!=0;
        if(!was && inside)start=x;
        if(was && !inside){
            int lo=sample(start),hi=sample(x);if(lo<0)lo=0;if(hi>limit)hi=limit;
            if(lo<hi)r[count++]=(Run){(unsigned short)lo,(unsigned short)hi};
        }
    }
    return winding?-1:count;
}
static void cover(Svg *s,unsigned lo,unsigned hi)
{
    /* Add whole horizontal groups of four samples with one byte operation. */
    while((lo&3) && lo<hi)++s->cover[lo++>>2];
    /* Each byte holds at most 16 samples, so packed addition cannot carry
     * into another pixel. memcpy keeps unaligned x86 loads alias-safe. */
    while(lo+16<=hi){
        uint32_t v;unsigned char *p=s->cover+(lo>>2);
        memcpy(&v,p,4);v+=0x04040404u;memcpy(p,&v,4);lo+=16;
    }
    while(lo+4<=hi){s->cover[lo>>2]+=4;lo+=4;}
    while(lo<hi)++s->cover[lo++>>2];
}
static uint32_t mix(uint32_t a,uint32_t b,unsigned t)
{
    unsigned u=256-t;
    uint32_t rb=((a&0xff00ffu)*u+(b&0xff00ffu)*t+0x800080u)>>8;
    uint32_t g=((a&0xff00u)*u+(b&0xff00u)*t+0x8000u)>>8;
    return 0xff000000u|(rb&0xff00ffu)|(g&0xff00u);
}
#define A(k) (UINT64_C(1)<<(k))
#define META (A(ID)|A(NS_SVG)|A(ARIA_LABEL))
#define PAINT (A(FILL)|A(FILL_RULE)|A(FILL_OPACITY)|A(STROKE)|A(STROKE_WIDTH)|A(STROKE_JOIN)|A(STROKE_CAP)|A(DASH_ARRAY)|A(DASH_OFFSET)|A(MITER_LIMIT)|A(STROKE_OPACITY)|A(STYLE))
#define GEOM (A(TRANSFORM)|META)
#define FONT_STYLE (A(FONT_SIZE)|A(FONT_FAMILY)|A(LETTER_SPACING)|A(TEXT_ANCHOR))
static int allow(Span *a,uint64_t mask)
{
    for(unsigned i=0;i<ATTRS;++i)if(a[i].p && !(mask&A(i)))return 0;
    return 1;
}
#define LINEAR_ATTRS (META|A(G_MATRIX)|A(G_UNITS)|A(SPREAD)|A(X1)|A(Y1)|A(X2)|A(Y2))
typedef struct {double dx,dy,base;int has_alpha;} Gradient;
static int gradient(Svg *s,unsigned i,Matrix m,Gradient *g)
{
    Span a[ATTRS];double x,y,x2,y2,t[STOPS];uint32_t c[STOPS];unsigned n=0;
    int has_alpha=0;
    if(!attributes(s,i,a) || !allow(a,LINEAR_ATTRS) || !eq(a[G_UNITS],"userSpaceOnUse") || (a[SPREAD].p && !eq(a[SPREAD],"pad")) ||
       !scalar(a[X1],&x,0) || !scalar(a[Y1],&y,0) || !scalar(a[X2],&x2,0) || !scalar(a[Y2],&y2,0) || !transform(a[G_MATRIX],&m))return 0;
    for(unsigned j=i+1;j<s->node[i].next;j=s->node[j].next){
        double opacity=1;
        if(s->node[j].kind!=STOP || s->node[j].next!=j+1 || n==STOPS || !attributes(s,j,a) ||
           !allow(a,META|A(STYLE)|A(STOP_COLOR)|A(STOP_OPACITY)|A(OFFSET)))return 0;
        t[n]=0; /* SVG stop offset defaults to zero. */
        if((a[OFFSET].p && !scalar(a[OFFSET],t+n,1)) || !color(a[STOP_COLOR],c+n) ||
           (a[STOP_OPACITY].p && (!scalar(a[STOP_OPACITY],&opacity,1) || opacity<0 || opacity>1)))return 0;
        unsigned alpha=(unsigned)(opacity*255+0.5);
        has_alpha|=alpha<255;
        c[n]|=(uint32_t)alpha<<24;
        if(t[n]<0)t[n]=0;
        if(t[n]>1)t[n]=1;
        if(n && t[n]<t[n-1])t[n]=t[n-1];
        ++n;
    }
    if(!n)return 0;
    unsigned k=0;
    for(unsigned j=0;j<=256;++j){
        double at=j/256.0;
        while(k+1<n && at>=t[k+1])++k;
        if((at<=t[0] && k==0) || k+1==n)s->lut[j]=c[k];
        else{
            unsigned weight=(unsigned)((at-t[k])*256/(t[k+1]-t[k])+0.5);
            unsigned alpha=((c[k]>>24)*(256-weight)+(c[k+1]>>24)*weight+128)>>8;
            s->lut[j]=(mix(c[k],c[k+1],weight)&0xffffffu)|((uint32_t)alpha<<24);
        }
    }
    double vx=x2-x,vy=y2-y,length2=vx*vx+vy*vy,det=m.a*m.d-m.b*m.c;
    if(!length2){s->lut[256]=c[n-1];*g=(Gradient){0,0,1,has_alpha};return 1;}
    if(!det)return 0;
    /* Apply inverse transform to the gradient covector. Projecting on the
     * transformed vector instead would be wrong under nonuniform scaling. */
    g->has_alpha=has_alpha;
    g->dx=(vx*m.d-vy*m.b)/(det*length2);g->dy=(vy*m.a-vx*m.c)/(det*length2);
    g->base=-(g->dx*m.e+g->dy*m.f+(vx*x+vy*y)/length2);
    return bounded(g->dx,64) && bounded(g->dy,64) && bounded(g->base,100000);
}
static int union_runs(const Run *a,int n,const Run *b,int m,Run *out)
{
    int i=0,j=0,k=0;
    while(i<n || j<m){
        Run next=j==m || (i<n && a[i].lo<=b[j].lo)?a[i++]:b[j++];
        if(k && next.lo<=out[k-1].hi){if(next.hi>out[k-1].hi)out[k-1].hi=next.hi;}
        else{
            if(k==CROSSINGS/2)return -1;
            out[k++]=next;
        }
    }
    return k;
}
static int draw_blend(Svg *s,State state,int clip_odd,uint32_t rgb,const Gradient *grad,unsigned stroke_at)
{
    unsigned w=s->out->w,begin=state.clip,end=s->edges;
    if(begin==end || state.empty_clip)return 1;
    if(!spend(s,256))return 0;
    int min=COORD,max=-COORD;
    for(unsigned i=begin;i<end;++i){if(s->edge[i].y<min)min=s->edge[i].y;if(s->edge[i].y1>max)max=s->edge[i].y1;}
    min=min<0?0:min/16;max=(max+15)/16;if(max>(int)s->out->h)max=(int)s->out->h;
    unsigned alpha=(unsigned)(state.p.opacity*256+0.5);
    unsigned cut=grad?1:0;
    int step=cut?(int)(grad->dx*65536):0;
    for(int y=min;y<max;++y){
        if(stopped(s) || !spend(s,w))return 0;
        memset(s->cover,0,w);unsigned lo=w*4,hi=0;
        for(int sub=2;sub<16;sub+=4){
            int sample_y=y*16+sub;
            const Run *active=s->run[0];
            int n=runs(s,begin,stroke_at?stroke_at-1:end,sample_y,state.p.odd,s->run[0]);if(n<0)return 0;
            if(stroke_at){
                int m=runs(s,stroke_at-1,end,sample_y,NONZERO,s->run[2]);if(m<0)return 0;
                if(!n){n=m;active=s->run[2];}
                else if(m){
                    if(!spend(s,(unsigned)(n+m)))return 0;
                    n=union_runs(s->run[0],n,s->run[2],m,s->run[3]);if(n<0)return 0;
                    active=s->run[3];
                }
            }
            if(!n)continue;
            int clips=begin?runs(s,0,begin,y*16+sub,clip_odd,s->run[1]):0;if(clips<0)return 0;
            if(begin && !clips)continue;
            for(int i=0,j=0;i<n;){
                unsigned a=active[i].lo,b=active[i].hi;
                if(begin){
                    if(a<s->run[1][j].lo)a=s->run[1][j].lo;
                    if(b>s->run[1][j].hi)b=s->run[1][j].hi;
                }
                if(a<b){
                    if(!spend(s,(b-a+3)/4))return 0;
                    cover(s,a,b);if(a<lo)lo=a;if(b>hi)hi=b;
                }
                if(!begin || active[i].hi<=s->run[1][j].hi)++i;
                else if(++j==clips)break;
            }
        }
        if(lo>=hi)continue;
        lo/=4;hi=(hi+3)/4;
        uint32_t *dst=s->out->pixels+y*w;
        if(!cut && alpha==256){
            uint32_t opaque=rgb|0xff000000u;
            for(unsigned x=lo;x<hi;++x){
                unsigned c=s->cover[x];
                if(c)dst[x]=c==16?opaque:mix(dst[x],rgb,c<<4);
            }
            continue;
        }
        /* One x87 gradient evaluation per covered row, then integer LUT
         * stepping. Clamp the initial position only past a whole row's range. */
        int inc=0,at=0;
        if(cut){
            double t=grad->base+(y+0.5)*grad->dy+(lo+0.5)*grad->dx;
            double last=t+(hi-lo-1)*grad->dx;
            if(t>=1 && last>=1)at=16384;
            else if(t>0 || last>0){
                /* With |dx|<=64 and at most 608 pixels, a row crossing
                 * the ramp fits in i32 at Q14, including all increments. */
                at=(int)(t*16384);inc=step/4;
            }
        }
        if(cut && grad->has_alpha){
            for(unsigned x=lo;x<hi;++x,at+=inc){
                unsigned a=(s->cover[x]*alpha+8)>>4;
                if(!a)continue;
                uint32_t ink=s->lut[at<=0?0:at>=16384?256:(at+32)>>6];
                unsigned opacity=ink>>24;
                a=a*opacity+128;
                a=(a+(a>>8))>>8;
                if(a)dst[x]=a==256?ink:mix(dst[x],ink,a);
            }
            continue;
        }
        for(unsigned x=lo;x<hi;++x,at+=inc){
            unsigned a=(s->cover[x]*alpha+8)>>4;
            if(!a)continue;
            uint32_t ink=cut?s->lut[at<=0?0:at>=16384?256:(at+32)>>6]:rgb;
            dst[x]=a==256?(ink|0xff000000u):mix(dst[x],ink,a);
        }
    }
    return 1;
}
static int draw(Svg *s,State state,int clip_odd,uint32_t rgb,const Gradient *grad)
{
    return draw_blend(s,state,clip_odd,rgb,grad,0);
}
static uint64_t shape_attrs(unsigned k)
{
    switch(k){
    case PATH:return A(D);
    case LINE:return A(X1)|A(Y1)|A(X2)|A(Y2);
    case RECT:return A(X)|A(Y)|A(WIDTH)|A(HEIGHT)|A(RX)|A(RY);
    case CIRCLE:return A(CX)|A(CY)|A(R);
    case ELLIPSE:return A(CX)|A(CY)|A(RX)|A(RY);
    case POLYGON:return A(POINTS);
    default:return 0;
    }
}
static int clip_rule(Span value,int *odd)
{
    if(!value.p)return 1;
    if(eq(value,"evenodd"))*odd=1;
    else if(eq(value,"nonzero"))*odd=0;
    else return 0;
    return 1;
}
static int clip(Svg *s,unsigned i,State *st,int inherited,int *odd)
{
    Span a[ATTRS];unsigned child=i+1;
    Matrix m=st->m;
    if(!attributes(s,i,a) || !allow(a,GEOM|A(CLIP_UNITS)|A(CLIP_RULE)|A(STYLE)) ||
       (a[CLIP_UNITS].p && !eq(a[CLIP_UNITS],"userSpaceOnUse")) || !transform(a[TRANSFORM],&m) ||
       child>=s->node[i].next || s->node[i].next!=child+1 || !shape_attrs(s->node[child].kind))return 0;
    *odd=inherited;
    if(!clip_rule(a[CLIP_RULE],odd))return 0;
    unsigned k=s->node[child].kind;
    if(!attributes(s,child,a) || !allow(a,GEOM|shape_attrs(k)|A(CLIP_RULE)|A(STYLE)) || !transform(a[TRANSFORM],&m))return 0;
    if(!clip_rule(a[CLIP_RULE],odd))return 0;
    s->edges=0;
    if(!shape(s,k,a,m,(Paint){0}))return 0;
    st->clip=s->edges;st->empty_clip=!s->edges;return 1;
}
static unsigned resolve_use(Svg *s,Span *a,Matrix *m)
{
    double x=0,y=0;
    if(!dim(a[X],&x) || !dim(a[Y],&y) || !transform(a[TRANSFORM],m))return 0;
    unsigned ref=local_target(s,a[HREF].p?a[HREF]:a[XHREF]);
    *m=mul(*m,(Matrix){1,0,0,1,x,y});
    return ref && valid(*m)?ref:0;
}
/* Bounded hard luminance stencil: one white rectangle then opaque black
 * rectangles/circles (including local instances). Compile a signed stencil
 * into the same edge arena as clipPath: inside iff winding is positive.
 * Overlapping black cutouts remain cut out, unlike even-odd toggling. */
static int stencil(Svg *s,unsigned i,State *st)
{
    Span a[ATTRS];unsigned end=s->node[i].next;
    if(!attributes(s,i,a) || !allow(a,META|A(MASK_CONTENT)|A(MASK_TYPE)) ||
       (a[MASK_CONTENT].p && !eq(a[MASK_CONTENT],"userSpaceOnUse")) ||
       (a[MASK_TYPE].p && !eq(a[MASK_TYPE],"luminance")) || end<=i+1 || end-i>17)return 0;
    s->edges=0;
    for(unsigned j=i+1;j<end;++j){
        unsigned k=s->node[j].kind;
        Matrix m=st->m;
        if(s->node[j].next!=j+1 || !attributes(s,j,a) || !spend(s,16) || stopped(s))return 0;
        if(k==USE){
            if(!allow(a,GEOM|A(HREF)|A(XHREF)|A(X)|A(Y)))return 0;
            unsigned ref=resolve_use(s,a,&m);
            if(!ref || s->node[ref].next!=ref+1 || !attributes(s,ref,a))return 0;
            k=s->node[ref].kind;
        }
        int white=j==i+1;
        uint32_t ink;
        if((white?k!=RECT:k!=RECT && k!=CIRCLE) || !allow(a,GEOM|A(FILL)|shape_attrs(k)) ||
           !transform(a[TRANSFORM],&m) || !color(a[FILL],&ink) || ink!=(white?0xffffffu:0u))return 0;
        unsigned first=s->edges;
        if(!shape(s,k,a,m,(Paint){0}))return 0;
        /* rounded_contour is clockwise; a reflection reverses its winding. */
        if(white==(m.a*m.d-m.b*m.c>0))
            for(unsigned e=first;e<s->edges;++e)s->edge[e].sign=-s->edge[e].sign;
    }
    st->clip=s->edges;st->empty_clip=!s->edges;return 1;
}
#include "svg_text_font.inc"

static Pt glyph_point(const int16_t **words)
{
    Pt p={(*words)[0],(*words)[1]};
    *words+=2;
    return p;
}
static int glyph_edges(Svg *s,unsigned glyph,Matrix m)
{
    const int16_t *words=svg_outlines+svg_glyphs[glyph].start;
    unsigned count=(unsigned)(sizeof(svg_glyphs)/sizeof(*svg_glyphs));
    const int16_t *end=glyph+1<count?svg_outlines+svg_glyphs[glyph+1].start:
                                      svg_outlines+sizeof(svg_outlines)/sizeof(*svg_outlines);
    Pt pen={0},first={0};
    while(words<end){
        switch(*words++){
        case 1:
            first=pen=glyph_point(&words);
            break;
        case 2:{
            Pt point=glyph_point(&words);
            if(!edge(s,map(m,pen),map(m,point)))return 0;
            pen=point;
            break;
        }
        case 3:{
            Pt control=glyph_point(&words);
            Pt point=glyph_point(&words);
            if(!curve(s,m,pen,two_thirds(pen,control),two_thirds(point,control),point))return 0;
            pen=point;
            break;
        }
        case 4:
            if(!edge(s,map(m,pen),map(m,first)))return 0;
            break;
        default:return 0;
        }
    }
    return 1;
}
#if defined(__GNUC__)
__attribute__((noinline))
#endif
static int render_text(Svg *s,const Node *node,Span *a,State state,int rule,Font font)
{
    double x=0,y=0;
    if(!dim(a[X],&x) || !dim(a[Y],&y) || !font_style(a,&font))return 0;
    if(state.p.stroke.p && !eq(state.p.stroke,"none") && state.p.sw>0)return 0;
    if(*node->attrs.end=='/' || eq(state.p.fill,"none"))return 1;
    const char *start=node->attrs.end+1;
    const char *end=memchr(start,'<',(size_t)(s->source_end-start));
    unsigned char glyphs[TEXT_CHARS];
    int count=end?text_chars((Span){start,end},glyphs):-1;
    if(count<=0)return count==0;
    double scale=font.size/SVG_FONT_EM;
    if(font.anchor){
        unsigned advance=0;
        for(int i=0;i<count;++i)advance+=svg_glyphs[glyphs[i]-32].advance;
        double width=advance*scale+(count-1)*font.spacing;
        x-=font.anchor==1?width*.5:width;
    }
    /* All glyph contours enter the same edge table for one fill. The matrix
     * maps font coordinates from the baseline to the existing SVG surface. */
    for(int i=0;i<count;++i){
        if(stopped(s) || !spend(s,16))return 0;
        unsigned glyph=glyphs[i]-32;
        Matrix m=mul(state.m,(Matrix){scale*.5,0,0,-scale*.5,x,y});
        if(!glyph_edges(s,glyph,m))return 0;
        x+=svg_glyphs[glyph].advance*scale+font.spacing;
    }
    uint32_t ink=0;
    Gradient grad;int uses_gradient=!color(state.p.fill,&ink);
    if(uses_gradient){
        unsigned id=reference(s,state.p.fill,GRAD);
        if(!id || !gradient(s,id,state.m,&grad))return 0;
    }
    state.p.odd=0;
    return draw(s,state,rule,ink,uses_gradient?&grad:NULL);
}
static int render_shape(Svg *s,unsigned k,Span *a,State next,int rule)
{
    int stroked=next.p.stroke.p && !eq(next.p.stroke,"none") && next.p.sw>0;
    int no_fill=k==LINE || eq(next.p.fill,"none");
    uint32_t ink=0;
    if(stroked && ((next.p.dash.p && !eq(next.p.dash,"none")) || k==ELLIPSE || (k==CIRCLE && !no_fill))){
        if(!no_fill){
            Gradient grad;int uses_gradient=!color(next.p.fill,&ink);
            if(uses_gradient){
                unsigned j=reference(s,next.p.fill,GRAD);
                if(!j || !gradient(s,j,next.m,&grad))return 0;
            }
            Paint fill=next.p;fill.stroke=(Span){0};
            if(!shape(s,k,a,next.m,fill) || !draw(s,next,rule,ink,uses_gradient?&grad:NULL))return 0;
            s->edges=next.clip;
        }
        if(!color(next.p.stroke,&ink) || !dashed_shape(s,k,a,next.m,next.p))return 0;
        next.p.opacity=next.p.stroke_opacity;next.p.odd=0;
        if(!draw(s,next,rule,ink,NULL))return 0;
        return 1;
    }
    if(no_fill){
        if(stroked){
            if(!color(next.p.stroke,&ink) || !stroke_shape(s,k,a,next.m,next.p,&next.p.odd))return 0;
            next.p.opacity=next.p.stroke_opacity;
            if(!draw(s,next,rule,ink,NULL))return 0;
        }
        return 1;
    }
    Gradient grad;int uses_gradient=!color(next.p.fill,&ink);
    if(uses_gradient){
        unsigned j=reference(s,next.p.fill,GRAD);
        if(!j || !gradient(s,j,next.m,&grad))return 0;
    }
    if(stroked && (k==PATH || k==POLYGON)){
        uint32_t stroke;Matrix m=next.m;
        double scale2=m.a*m.a+m.b*m.b;
        if(uses_gradient || next.p.opacity!=1 || next.p.stroke_opacity!=1 || !eq(next.p.join,"round") ||
           !color(next.p.stroke,&stroke) || stroke!=ink || scale2<=0 ||
           !bounded(m.c*m.c+m.d*m.d-scale2,scale2*1e-6) || !bounded(m.a*m.c+m.b*m.d,scale2*1e-6))return 0;
        double radius=next.p.sw*.5*sqrt(scale2);
        if(!bounded(radius,1440))return 0;
        Paint fill=next.p;fill.stroke=(Span){0};
        if(!shape(s,k,a,m,fill))return 0;
        unsigned stroke_at=s->edges+1;
        if(!(k==PATH?path(s,m,a[D],radius,NULL):polygon(s,a[POINTS],m,radius)) ||
           !draw_blend(s,next,rule,ink,NULL,stroke_at))return 0;
    }else if(!shape(s,k,a,next.m,next.p) || !draw(s,next,rule,ink,uses_gradient?&grad:NULL))return 0;
    return 1;
}
/* Each circle retains the original scan conversion and paint order, including
 * overlapping translucent edges. Only the XML node storage is shared. */
static int render_circles(Svg *s,Span in,State state,int rule,Span *a)
{
    memset(a,0,sizeof(*a)*ATTRS);
    while(in.p<in.end){
        if(stopped(s) || !spend(s,16) || !plain_circle(&in,a))return 0;
        s->edges=state.clip;
        if(!render_shape(s,CIRCLE,a,state,rule))return 0;
    }
    return 1;
}
static int render(Svg *s,unsigned lo,unsigned hi,State st,int clip_odd,unsigned depth,const Font *font)
{
    if(depth==RENDER_DEPTH)return 0;
    Span a[ATTRS];
    for(unsigned i=lo;i<hi;i=s->node[i].next){
        Node *node=s->node+i;unsigned k=node->kind;
        if(stopped(s) || !spend(s,16))return 0;
        if(k==EDITOR_VIEW)continue; /* Validated root-only empty annotation. */
        if(k==CIRCLE_RUN){
            if(!render_circles(s,node->attrs,st,clip_odd,a))return 0;
            continue;
        }
        if(!attributes(s,i,a))return 0;
        if(k==TITLE || k==DESC){if(node->next!=i+1 || !allow(a,META))return 0;continue;}
        if(k==DEFS){
            if(node->parent!=1 || !allow(a,META))return 0;
            for(unsigned j=i+1;j<node->next;j=s->node[j].next)
                if(s->node[j].kind!=GRAD && s->node[j].kind!=CLIP && s->node[j].kind!=MASK && s->node[j].kind!=G &&
                   s->node[j].kind!=USE && s->node[j].kind!=TEXT && !shape_attrs(s->node[j].kind))return 0;
            continue;
        }
        /* A paint server can be a child of svg/g, not only of defs.
         * It never paints here; a local fill reference supplies the matrix
         * and validates/compiles its stops only when drawn. */
        if(k==GRAD){
            if(!allow(a,LINEAR_ATTRS))return 0;
            for(unsigned j=i+1;j<node->next;j=s->node[j].next)
                if(s->node[j].kind!=STOP || s->node[j].next!=j+1)return 0;
            continue;
        }
        if(k==CLIP){
            unsigned child=i+1;
            if(!allow(a,GEOM|A(CLIP_UNITS)|A(CLIP_RULE)|A(STYLE)) ||
               node->next!=child+1 || !shape_attrs(s->node[child].kind))return 0;
            continue;
        }
        if(k==MASK)continue;
        if(a[DISPLAY].p && (k==G || k==USE || k==TEXT || shape_attrs(k))){
            /* xml() has already validated the structure, including the hidden
             * nodes. Jump to the next sibling without compiling hidden shapes. */
            if(eq(a[DISPLAY],"none"))continue;
            if(!eq(a[DISPLAY],"inline") && !eq(a[DISPLAY],"block"))return 0;
            a[DISPLAY]=(Span){0};
        }
        if(k==USE){
            State instance=st;
            if(node->next!=i+1 || !allow(a,GEOM|PAINT|A(CLIP_RULE)|A(HREF)|A(XHREF)|A(X)|A(Y)) ||
               !paint(a,&instance.p) || !clip_rule(a[CLIP_RULE],&instance.clip_rule_odd))return 0;
            unsigned ref=resolve_use(s,a,&instance.m);
            if(!ref || (s->node[ref].kind!=G && s->node[ref].kind!=USE && s->node[ref].kind!=TEXT &&
                        !shape_attrs(s->node[ref].kind)) ||
               !render(s,ref,s->node[ref].next,instance,clip_odd,depth+1,font))return 0;
            continue;
        }
        uint64_t geo=shape_attrs(k);
        State next=st;int rule=clip_odd;
        if(k==TEXT)geo=A(X)|A(Y)|FONT_STYLE;
        if(k==G)geo=FONT_STYLE;
        if(!geo || !allow(a,GEOM|PAINT|A(CLIP_RULE)|A(CLIP_PATH)|A(MASK_REF)|geo) ||
           !paint(a,&next.p) || !clip_rule(a[CLIP_RULE],&next.clip_rule_odd) ||
           !transform(a[TRANSFORM],&next.m))return 0;
        s->edges=st.clip;
        if(a[CLIP_PATH].p && !eq(a[CLIP_PATH],"none")){
            unsigned j=reference(s,a[CLIP_PATH],CLIP);
            if(!j || st.clip || st.empty_clip || !clip(s,j,&next,next.clip_rule_odd,&rule))return 0;
        }
        if(a[MASK_REF].p && !eq(a[MASK_REF],"none")){
            unsigned j=reference(s,a[MASK_REF],MASK);
            if(!j || next.clip || next.empty_clip || !stencil(s,j,&next))return 0;
            rule=POSITIVE;
        }
        if(k==G){
            Font local;
            const Font *child_font=font;
            if(a[FONT_SIZE].p || a[LETTER_SPACING].p || a[TEXT_ANCHOR].p || a[FONT_FAMILY].p){
                local=*font;
                if(!font_style(a,&local))return 0;
                child_font=&local;
            }
            if(!render(s,i+1,node->next,next,rule,depth+1,child_font))return 0;
            continue;
        }
        if(node->next!=i+1)return 0;
        if(k==TEXT){if(!render_text(s,node,a,next,rule,*font))return 0;}
        else if(!render_shape(s,k,a,next,rule))return 0;
    }
    return 1;
}
static int root_metadata(Span *a)
{
    double v[4];
    if((a[NS_XLINK].p && !eq(a[NS_XLINK],"http://www.w3.org/1999/xlink")) ||
       (a[XML_SPACE].p && !eq(a[XML_SPACE],"default") && !eq(a[XML_SPACE],"preserve")) ||
       !dim(a[X],v) || !dim(a[Y],v))return 0;
    /* x/y do not position the outermost svg. xml:space is immaterial for
     * label layout outside the default collapse rule. No filter path
     * consumes enable-background, so validate the legacy hint and ignore it. */
    Span eb=a[ENABLE_BG];
    if(!eb.p || eq(eb,"accumulate"))return 1;
    if(!prefix(eb,"new",3))return 0;
    eb.p+=3;
    if(eb.p==eb.end)return 1;
    if(!gap(&eb) || !seq(&eb,v,4,0) || v[2]<0 || v[3]<0)return 0;
    space(&eb);return eb.p==eb.end;
}
static int viewport(Svg *s,TbImageFit size,TbImagePlacement *place,State *st,Font *font)
{
    Span a[ATTRS];double vw=0,vh=0,v[4];int box=0;
    if(!attributes(s,1,a) || !allow(a,META|PAINT|FONT_STYLE|A(CLIP_RULE)|A(NS)|A(VERSION)|A(WIDTH)|A(HEIGHT)|A(VIEW)|A(ASPECT)|
          A(NS_XLINK)|A(XML_SPACE)|A(ENABLE_BG)|A(X)|A(Y)) || !root_metadata(a))return 0;
    if(!clip_rule(a[CLIP_RULE],&st->clip_rule_odd))return 0;
    if(a[VIEW].p){
        Span b=a[VIEW];if(!seq(&b,v,4,0))return 0;
        space(&b);if(b.p!=b.end || v[2]<=0 || v[3]<=0)return 0;
        box=1;
    }
    if(!dim(a[WIDTH],&vw) || !dim(a[HEIGHT],&vh) || (a[WIDTH].p && vw<=0) || (a[HEIGHT].p && vh<=0))return 0;
    int natural=size.mode>=TB_IMAGE_FIT_NONE;
    /* A viewBox supplies a ratio, not a natural size. With neither
     * dimension, fit that ratio into the element's default object size. */
    if(natural && box && !vw && !vh)size.mode=TB_IMAGE_FIT_CONTAIN;
    double default_w=natural?size.width:300,default_h=natural?size.height:150;
    if(!vw && !vh){vw=box?v[2]:default_w;vh=box?v[3]:default_h;}
    else if(!vw)vw=box?vh*v[2]/v[3]:default_w;
    else if(!vh)vh=box?vw*v[3]/v[2]:default_h;
    if(vw>8192 || vh>8192 || vw<=0 || vh<=0)return 0;
    unsigned w=(unsigned)(vw+0.5),h=(unsigned)(vh+0.5);
    if(!w)w=1;
    if(!h)h=1;
    if(!tb_image_fit(s->out,w,h,&size))return 0;
    unsigned viewport_w=s->out->w,viewport_h=s->out->h;
    unsigned skip_x=0,skip_y=0;
    if(size.mode==TB_IMAGE_FIT_COVER || size.mode==TB_IMAGE_FIT_NONE ||
       (size.mode==TB_IMAGE_FIT_FILL && size.position)){
        TbImageObject object=tb_image_object(w,h,viewport_w,viewport_h,size);
        int empty=!object.x.count || !object.y.count;
        *place=(TbImagePlacement){viewport_w,viewport_h,object.x.start,object.y.start,empty};
        /* Draw only the intersection. The fitted viewport drives viewBox
         * mapping while the smaller raster clips even shapes outside it. */
        if(empty){
            viewport_w=viewport_h=s->out->w=s->out->h=1;
        }else{
            viewport_w=object.object_w;viewport_h=object.object_h;
            skip_x=object.x.skip;skip_y=object.y.skip;
            s->out->w=object.x.count;s->out->h=object.y.count;
        }
    }
    if(!box){v[0]=v[1]=0;v[2]=vw;v[3]=vh;}
    double sx=viewport_w/v[2],sy=viewport_h/v[3],dx=0,dy=0;
    if(a[ASPECT].p && !eq(a[ASPECT],"none") && !eq(a[ASPECT],"xMidYMid") && !eq(a[ASPECT],"xMidYMid meet"))return 0;
    if(box && !eq(a[ASPECT],"none")){
        sx=sy=sx<sy?sx:sy;dx=(viewport_w-v[2]*sx)*.5;dy=(viewport_h-v[3]*sy)*.5;
    }
    st->m=(Matrix){sx,0,0,sy,dx-v[0]*sx-skip_x,dy-v[1]*sy-skip_y};
    st->p.sw=st->p.opacity=st->p.stroke_opacity=1;st->p.miter=4;
    font->size=16;
    return valid(st->m) && paint(a,&st->p) && font_style(a,font);
}
int tb_svg_image(TbSvgWorkspace *s,const unsigned char *data,size_t len,uint32_t bg,TbThumb *out,TbImageFit fit,
                 TbImagePlacement *place,int (*cancel)(void *),void *ctx)
{
    if(!data || !len || len>TB_SVG_CAP || memchr(data,0,len))return 0;
    s->nodes=s->edges=0;s->work=WORK;s->out=out;s->cancel=cancel;s->ctx=ctx;
    State root={0};
    Font font={0};
    const char *a=(const char *)data;
    s->source=a;s->source_end=a+len;
    s->rules=s->decls=s->css_bytes=0;
    int ok=xml(s,(Span){a,s->source_end}) && viewport(s,fit,place,&root,&font);
    if(ok){
        for(unsigned i=0,n=out->w*out->h;i<n;++i)out->pixels[i]=bg|0xff000000u;
        ok=render(s,2,s->nodes+1,root,root.clip_rule_odd,0,&font) && !stopped(s);
    }
    return ok;
}
