#include "../win32/article.h"
#include "../src/image.h"
#include "../win32/html_entity.h"
#include "../win32/author_css.h"
#include <assert.h>
#include "../win32/reader_break.h"
#include "../win32/reader_symbols.h"
#include "../win32/search_home.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static TbArticle a;
static char source[262145];
static int has_mark(unsigned type,const char *s)
{
    for(unsigned i=0;i<a.count;++i) if(a.mark[i].kind==type && !strcmp(a.mark[i].value,s)) return 1;
    return 0;
}
static void snapshot(const char *filename,const char *host,const char *path,const char *title,const char *needle)
{
    FILE *f=fopen(filename,"rb");
    if(!f) { printf("SKIP optional snapshot %s\n",filename);return; }
    size_t n=fread(source,1,sizeof(source),f); assert(n<sizeof(source)); fclose(f);source[n]=0;
    assert(tb_article_read(tb_article_profile(host,path),source,&a));
    printf("%s: %u bytes, %u marks, truncated=%d\n",filename,a.len,a.count,a.truncated);
    assert(strstr(a.text,title) && strstr(a.text,needle));
    if(strstr(filename,"wiki")) assert(has_mark(TB_ART_SECTION,"\xe7\xb3\xbb\xe7\xb5\xb1\xe9\x9c\x80\xe6\xb1\x82"));
}
static unsigned at_flags(const char *word)
{
    const char *p=strstr(a.text,word);assert(p);unsigned at=(unsigned)(p-a.text);
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].begin<=at && a.run[i].end>at)return a.run[i].flags;
    return 0;
}
static unsigned at_color(const char *word)
{
    unsigned index=at_flags(word)>>TB_RUN_COLOR_SHIFT;return index?a.palette[index-1]:0;
}
static unsigned at_link(const char *word)
{
    const char *p=strstr(a.text,word);assert(p);unsigned at=(unsigned)(p-a.text);
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].begin<=at && a.run[i].end>at)return a.run[i].link;
    return 0;
}
static void author_css(void)
{
    assert(tb_article_read(0,"<html><head><style media=print>.safe{display:none}</style>"
        "<style>@media print{span{display:none}} a, .bad:hover {display:none} .safe{content:'; }';color:#abc}"
        ".hot{color:#789;font-weight:700}.hot{color:#456} span.hot{color:#123}"
        "#winner{color:#f0f ! IMPORTANT}.hide{display:none}.flow{display:block}.keep{white-space:pre-wrap}"
        ".invisible{visibility:hidden}.restore{visibility:visible}"
        "</style></head><body><p class='safe'>Root <span>Inherited</span> <b style='font-weight:normal'>Thin</b> "
        "<i class=hot>Latest</i> <span class='x hot'>Compound</span> <b class=hot id=winner style='color:#fff'>Important</b> "
        "<a style='color:#765432 !important;color:#fff' href='ok'>Link</a></p><p>A<span class=flow>B</span>C</p>"
        "<div class=hide><a href='reject'>Hidden</a></div><p class=keep>X  Y\n   Z<span style='white-space:normal'>  One  Two</span></p>"
        "<p style='display:inline'>left</p><p style='display:inline'>right</p>"
        "<p class=invisible>Retained <a href='inert'>hidden link</a><span class=restore>Visible child</span>"
        "<a href='visible-target' style='visibility:hidden'><span style='visibility:visible'>Visible linked child</span></a></p></body></html>",&a));
    assert(at_color("Root")==0xffaabbccu && at_color("Inherited")==at_color("Root") && !(at_flags("Thin")&TB_RUN_BOLD));
    assert(at_color("Latest")==0xff445566u && (at_flags("Latest")&TB_RUN_BOLD) && at_color("Compound")==0xff112233u);
    assert(at_color("Important")==0xffff00ffu && at_color("Link")==0xff765432u && has_mark(TB_ART_LINK,"ok"));
    assert(!has_mark(TB_ART_LINK,"reject") && !strstr(a.text,"Hidden") && strstr(a.text,"A\r\nB\r\nC") && strstr(a.text,"X  Y\r\n   Z One Two") && strstr(a.text,"leftright"));
    assert((at_flags("Retained")&TB_RUN_INVISIBLE) && (at_flags("hidden link")&TB_RUN_INVISIBLE));
    assert(!(at_flags("Visible child")&TB_RUN_INVISIBLE));
    assert(has_mark(TB_ART_LINK,"inert") && !at_link("hidden link") && has_mark(TB_ART_LINK,"visible-target"));
    assert(at_link("Visible linked child") && strstr(a.text,"Retained") && strstr(a.text,"hidden link"));
    assert(tb_article_read(0,"<style>.ih{visibility:hidden}.sh{visibility:hidden;background:#123456}</style>"
        "<img class=ih src='/hidden.png' width=20 height=30 alt='Hidden image'>"
        "<div class=sh>Hidden surface</div>",&a));
    unsigned image=0,surface=0;
    for(unsigned i=0;i<a.count;++i)if(a.mark[i].kind==TB_ART_IMAGE)image=i;
    for(unsigned i=0;i<a.surfaces;++i)if(a.surface[i].invisible)surface=i+1;
    assert(a.mark[image].picture_flags&TB_PICTURE_INVISIBLE);
    assert(surface && a.surface[surface-1].color==0xff123456u);
    assert(tb_article_read(0,"<style>.hidden-state{visibility:hidden}</style>"
        "<input class=hidden-state type=checkbox disabled checked>",&a));
    assert(at_flags("[x]")&TB_RUN_INVISIBLE);
    assert(tb_article_read(0,"<body style='display:none'>secret</body>",&a) && !a.len && !a.runs);
    assert(tb_article_read(0,"<body><span class='hot'>Clean</span></body>",&a) && !a.colors && !a.runs);
    assert(tb_article_read(0,"<head><style>.cta{color:#123;background-color:#abc;border-color:#789;border-width:2px;border-radius:9999px;border-radius:20% ;padding:4px 12px}</style></head>"
        "<body><a class=cta href='/next'>Button</a></body>",&a));
    assert(a.runs==1 && a.run[0].link && a.run[0].background==0xffaabbccu && a.run[0].border_color==0xff778899u &&
        a.run[0].radius==9999 && a.run[0].border_width==2 && a.run[0].pad_left==12 && a.run[0].pad_right==12);
    strcpy(source,"<head><style>");size_t n=strlen(source);
    for(int i=0;i<TB_CSS_RULES;++i)n+=(size_t)sprintf(source+n,".s95{color:#abc}");
    strcpy(source+n,".over{display:none}</style></head><body><i class=s95>Last</i><i class=over>Survives</i></body>");
    assert(tb_article_read(0,source,&a) && at_color("Last")==0xffaabbccu && at_color("Survives")==0);
    puts("PASS author CSS: cascade, inline, inherited runs, hidden links, whitespace, page reset and cap");
}
static const TbBand *band_at(const char *word);
static void document_selector_filter(void)
{
    size_t size=(size_t)sprintf(source,"<style>");
    for(unsigned i=0;i<TB_CSS_RULES*2u;++i)
        size+=(size_t)sprintf(source+size,".absent%u{--noise%u:red;color:red}",i,i);
    strcpy(source+size,".absent-group, html>body #lead.active{color:blue}"
        "#lead.active,.absent:unsupported{display:none}"
        "#lead.active{color:green} .source\\:active + p{color:orange} .source\\:active + p{color:purple}"
        "body > p{font-size:22px}</style>"
        "<div id=lead class=active>Kept lead</div><div class=source:active></div><p>Kept sibling</p>");
    assert(tb_article_read(0,source,&a));
    assert(at_color("Kept lead")==0xff0000ffu && at_color("Kept sibling")==0xff800080u);
    assert(band_at("Kept sibling")->font_size==22);
    assert(tb_article_read(0,"<style>.absent1{color:red}</style><p class=absent1>Fresh key</p>",&a));
    assert(at_color("Fresh key")==0xffff0000u);
    puts("PASS document selector filter: rule/variable capacity, groups, implicit roots, escaped keys and reset");
}
static void custom_properties(void)
{
    const char *html="<style>:root{--ink:#123;--alias:var(--ink);--Case:#321;--r:11px;--c:17px}"
        "p{color:var(--ink)} p.alias{color:var(--alias)} .scope{--ink:#456!important;--ink:#bbb}"
        "#priority{--ink:#789!important} .fallback{color:var(--unknown,var(--Case,#fff))}"
        ".cycle{--a:var(--b,var(--c));--b:var(--a);--c:var(--b,#aaa);color:var(--c,#f0f)}"
        ".self{--loop:var(--Case,var(--loop));color:var(--loop,#f00)}"
        ".invalid{color:#999;color:var(--missing)} .literal{color:var(--missing);color:#567}"
        ".row{display:flex;flex-wrap:wrap;gap:var(--r) var(--c)}.left{width:var(--pane)}"
        ".right{flex:1;min-width:0}</style>"
        "<section class=scope id=priority style='--ink:#aaa'><p>Scoped</p>"
        "<p class=alias>Frozen alias</p><p style='--ink:#789;--ink:#abc'>Inline wins</p>"
        "<p style='--ink:inherit'>Inherited token</p></section><p>Restored scope</p>"
        "<div class=row style='--pane:180px'><div class=left>Fixed side</div><div class=right>Contents</div></div>"
        "<p class=fallback>Fallback tokens</p><p class=cycle>Cycle fallback</p><p class=self>Self fallback</p>"
        "<p class=literal>Later literal</p><p class=invalid>Unset winner</p>";
    assert(tb_article_read(0,html,&a));
    assert(at_color("Scoped")==0xff778899u && at_color("Frozen alias")==0xff112233u);
    assert(at_color("Inline wins")==0xffaabbccu && at_color("Inherited token")==0xff778899u);
    assert(at_color("Restored scope")==0xff112233u && at_color("Fallback tokens")==0xff332211u);
    assert(at_color("Cycle fallback")==0xffff00ffu && at_color("Self fallback")==0xffff0000u);
    assert(at_color("Later literal")==0xff556677u && !at_color("Unset winner"));
    assert(a.pairs==1 && a.pair[0].gap==17 && a.pair[0].row_gap==11 && a.pair[0].flex[0].basis==181);
    assert(tb_article_read(0,"<p style='color:var(--ink, #fff)'>Fresh scope</p>",&a));
    assert(at_color("Fresh scope")==0xffffffffu);
    puts("PASS CSS custom properties: cascade, inheritance, cycles, gap values and navigation reset");
}
static TbCssSource demand_sheet(void *ctx,const char *parent,const char *ref,int anonymous,int more_external)
{
    (void)parent;
    (void)more_external;
    (void)anonymous;
    unsigned *calls=ctx;
    ++*calls;
    const char *css=!strcmp(ref,"sizes.css")?
        ".details{width:var(--pane);margin-left:var(--offset);color:var(--ink)}"
        ":root{--pane:18px;--pane:var(--width,116px);--offset:13px;--ink:#f00}":
        ":root{--width:var(--unit);--unit:320px!important;--unit:12px;--ancestor:#345;--Ink:#456}"
        ".wide{--ink:var(--ancestor)!important;--ink:#abc}"
        ".use-only:hover{--ancestor:#000}.variants,.zone>p{--live:var(--Ink)}";
    return (TbCssSource){css,strlen(css),NULL};
}

static void demand_variables(void)
{
    size_t size=(size_t)sprintf(source,"<style>:root{");
    for(unsigned i=0;i<1800;++i)size+=(size_t)sprintf(source+size,"--unused-theme-%u:#555;",i);
    strcpy(source+size,"}</style><link rel=stylesheet href=sizes.css><link rel=stylesheet href=tokens.css>"
        "<style>.caption{color:var(--live)}.zone > p+span{color:purple}</style>"
        "<body class=wide><div class=details>Demand sidebar</div>"
        "<div class=details style='--pane:240px'>Inline width</div>"
        "<section class=zone><p class=caption>Grouped token</p><span>Post compaction sibling</span></section>"
        "<p style='color:var(--Ink)'>Inline only root</p></body>");
    unsigned calls=0;
    assert(tb_article_resources(0,source,&a,demand_sheet,&calls,1024) && calls==2);
    const TbBand *main=band_at("Demand sidebar"),*inlined=band_at("Inline width");
    assert(main->box && a.box[main->box-1].value.width==321 && a.box[main->box-1].value.ml==14);
    assert(inlined->box && a.box[inlined->box-1].value.width==241);
    assert(at_color("Demand sidebar")==0xff334455u && at_color("Inline width")==0xff334455u);
    assert(at_color("Grouped token")==0xff445566u && at_color("Inline only root")==0xff445566u);
    assert(at_color("Post compaction sibling")==0xff800080u);
    /* When the staging arena is full, a CSS fallback still works and the
     * following literal selector is not discarded. Two bounded inline sheets. */
    size=0;
    for(unsigned part=0;part<2;++part){
        size+=(size_t)sprintf(source+size,"<style>:root{");
        for(unsigned i=0;i<5000;++i)size+=(size_t)sprintf(source+size,"--overflow-%u:#000;",part*5000+i);
        size+=(size_t)sprintf(source+size,"}</style>");
    }
    strcpy(source+size,"<style>:root{--late:blue}p{color:var(--late,#123)}span{color:green}</style>"
        "<p>Demand fallback</p><span>Literal after overflow</span>");
    assert(tb_article_read(0,source,&a));
    assert(at_color("Demand fallback")==0xff112233u && at_color("Literal after overflow")==0xff008000u);
    assert(tb_article_read(0,"<style>p{color:var(--Ink, #987)}</style><p>Clean demand set</p>",&a));
    assert(at_color("Clean demand set")==0xff998877u);
    puts("PASS CSS variable demand under theme pressure, cross-file dependencies, compact selectors and reset");
}

static void attribute_css(void)
{
    assert(tb_article_read(0,
        "<head><style>"
        "[data-page]>[data-section] .entry[data-tone=\"a, > ] b\"]{color:green}"
        "[data-empty=\"\"], [data-theme=light i]{color:blue}"
        "[data-theme=light s]{color:red}"
        "p[data-mode].record{color:orange}.record[data-mode]#selected{color:purple}"
        "[data-hide]{display:none}[data-show=show]{display:none}"
        "[data-escaped=\"&amp;\"], [data-prefix!=x]{display:none}"
        "[data-bad], :hover{display:none}"
        "[data-match][data-only][data-match][data-only]{display:none}"
        "article.d.e[data-base]>div.d.e[data-base]>p.d.e[data-base]{color:red}"
        "#priority{color:purple}"
        "[data-equal=plain]{display:none}"
        "</style></head>"
        "<body DATA-PAGE><section data-section><p class=entry DATA-TONE='a, > ] b'>Matches</p></section>"
        "<div><section data-section><p class=entry data-tone='a, > ] b'>Nested</p></section></div>"
        "<p data-empty>Empty</p><p data-theme=LIGHT>Folded</p>"
        "<p data-mode class=record id=selected>Selected</p><p class=record data-mode>Record</p>"
        "<p data-show=other DATA-SHOW=show>First value</p><p data-hide>Invisible</p>"
        "<p data-escaped='&amp;' data-bad>Unsupported group</p><p data-match data-only>Unsupported chain</p>"
        "<article class='d e' data-base><div class='d e' data-base><p class='d e' data-base id=priority>Priority</p></div></article>"
        "<p data-equal=plain>Exact hidden</p><p data-equal=Plain>Exact kept</p></body>",&a));
    assert(at_color("Matches")==0xff008000u && at_color("Nested")==0);
    assert(at_color("Empty")==0xff0000ffu && at_color("Folded")==0xff0000ffu);
    assert(at_color("Selected")==0xff800080u && at_color("Record")==0xffffa500u);
    assert(at_color("Priority")==0xff800080u);
    assert(!strstr(a.text,"Invisible") && !strstr(a.text,"Exact hidden") && strstr(a.text,"Exact kept"));
    assert(strstr(a.text,"First value") && strstr(a.text,"Unsupported group") && strstr(a.text,"Unsupported chain"));
    assert(tb_article_read(0,"<body><p data-hide>Reset kept</p></body>",&a) && strstr(a.text,"Reset kept"));
    strcpy(source,"<head><style>");size_t n=strlen(source);
    for(unsigned i=0;i<TB_CSS_ATTR_RULES;++i)n+=(size_t)sprintf(source+n,"[data-x%d]{color:blue}",i);
    strcpy(source+n,"[data-hide]{display:none}.strong{color:green}</style></head><body><p class=strong data-hide>Cap kept</p></body>");
    assert(tb_article_read(0,source,&a) && at_color("Cap kept")==0xff008000u);
    assert(tb_article_read(0,
        "<style>"
        "[data-label^=repo i][data-mode~=live][lang|=en]{color:green}"
        "[data-name$='.PDF' i].file[data-owner*=ALPHA i]{color:blue}"
        "[data-name$='.PDF' s]{color:red}"
        "[data-noopt^=''],[data-noopt$=''],[data-noopt*=''],[data-mode~=''],[data-mode~='live now']{display:none}"
        "[data-state=first][data-code='a, + ~ ]']{color:purple}"
        "[data-first][data-second],p[data-third][data-fourth!]{display:none}"
        "[data-chunk/=bad]{display:none}"
        "</style><p data-label=REPO-42 lang=EN-us data-mode='now\tlive'>All</p>"
        "<p data-label=repository lang=eng data-mode='now live'>Wrong dash</p>"
        "<p data-mode='notlive now' lang=en data-label=repo>Wrong token</p>"
        "<p data-name=Readme.pdf data-owner=xxalphaYY class=file>Match file</p>"
        "<p data-name=Readme.pdf data-owner=beta class=file>Miss file</p>"
        "<p data-name=Readme.PDF class=file>Exact suffix</p>"
        "<p data-first data-second data-noopt=abc>Keep empty</p>"
        "<p data-state=first DATA-STATE=second data-code='a, + ~ ]'>First wins</p>"
        "<p data-label='repo&amp;bad' lang=en data-mode=live>Raw guarded</p>",&a));
    assert(at_color("All")==0xff008000u && !at_color("Wrong dash") && !at_color("Wrong token"));
    assert(at_color("Match file")==0xff0000ffu && !at_color("Miss file") && at_color("Exact suffix")==0xffff0000u);
    assert(strstr(a.text,"Keep empty") && at_color("First wins")==0xff800080u && !at_color("Raw guarded"));
    puts("PASS attribute operators, compound conjunction, quoted delimiters, empty operands, case, and bounded rollback");
}

static void sibling_css(void)
{
    assert(tb_article_read(0,
        "<style>.badge + p {color:green}.badge ~ p.tail {color:blue}"
        ".badge ~ .branch > p {color:purple}.badge + .branch p {font-weight:bold}"
        "section > .badge + p {color:#123456}.before + .middle + p{font-weight:bold}"
        "[data-note] + li[data-next] {color:orange}"
        ".lead + .lead {color:red}.bad + + p, .safe{display:none}"
        "template.tagged + p{color:olive}script.tagged + p{color:teal}</style>"
        "<section><div class=badge hidden></div> whitespace <!-- ignored --><p>Immediate</p>"
        "<div><p class=tail>Nested miss</p></div><p class=tail>General sibling</p>"
        "<div class=branch><p>Child of sibling</p></div>"
        "<div class=badge></div><div class=branch><article><p>Adjacent ancestor</p></article></div>"
        "<div class=badge></div><template class=tagged><div class=badge>Inert</div></template><p>After template</p>"
        "<div class=badge></div><script class=tagged>ignored()</script><p>After script</p>"
        "<div class=badge></div><br><p>After void</p>"
        "<div class=before></div><div class=middle></div><p>Chain match</p>"
        "<div class=before></div><p>Short chain miss</p><div class=lead>First self miss</div>"
        "</section><section><p class='tail safe'>Other parent</p></section>"
        "<ol><li data-note hidden>hidden item<li data-next>Optional sibling<li data-next>Not repeated</ol>",&a));
    assert(at_color("Immediate")==0xff123456u && at_color("General sibling")==0xff0000ffu);
    assert(!at_color("Nested miss") && !at_color("Other parent") && !at_color("First self miss"));
    assert(at_color("Child of sibling")==0xff800080u && !(at_flags("Child of sibling")&TB_RUN_BOLD));
    assert((at_flags("Adjacent ancestor")&TB_RUN_BOLD) && (at_flags("Chain match")&TB_RUN_BOLD));
    assert(!(at_flags("Short chain miss")&TB_RUN_BOLD));
    assert(at_color("After template")==0xff808000u && at_color("After script")==0xff008080u && !at_color("After void"));
    assert(!strstr(a.text,"Inert") && at_color("Optional sibling")==0xffffa500u && !at_color("Not repeated"));
    assert(tb_article_read(0,"<style>.old ~ .canary {color:red}</style><div class=old></div><div>Reset seed</div>",&a));
    assert(tb_article_read(0,"<style>.new ~ .canary {color:red}</style><div class=canary>Fresh navigation</div>",&a));
    assert(!at_color("Fresh navigation"));
    strcpy(source,"<style>.early + p{color:green}");size_t n=strlen(source);
    for(unsigned i=0;i<TB_CSS_RULES-2;++i)n+=(size_t)sprintf(source+n,".dummy{color:red}");
    strcpy(source+n,".latest ~ .end p{color:purple}</style><div class=early></div><p>Low bit</p>"
        "<div class=dummy></div><div class=latest></div><div class=end><p>High bit</p></div>");
    assert(tb_article_read(0,source,&a) && at_color("Low bit")==0xff008000u && at_color("High bit")==0xff800080u);
    puts("PASS adjacent and general siblings, mixed axes, optional list endings, inert nodes, parent isolation and high rule index");
}
static TbCssSource media_sheet(void *ctx,const char *parent,const char *ref,int anonymous,int more_external)
{
    (void)parent;
    (void)more_external;
    assert(!anonymous);
    unsigned *reads=ctx;
    static const char css[]="@media screen and (min-width: calc(64rem + 0px)){.test{color:blue}}";
    assert(!strcmp(ref,"wide.css"));
    ++*reads;
    return (TbCssSource){css,sizeof(css)-1,NULL};
}
static void responsive_media(void)
{
    const char *html="<head><style>html{font-size:23px}</style>"
        "<style media=' print, screen and (max-width:calc(64rem - .02px)) '>.test{color:red}</style>"
        "<link rel=stylesheet media='only screen and (min-width: 64em)' href=wide.css>"
        "<link rel=stylesheet media='print and (width:1024px)' href=print.css>"
        "<style>@media screen and (min-width:1024px) and (max-width:1024px) {"
        "@media (width:1024px) {.at-edge{color:green}}}"
        "@media screen and (width:1024px) and (orientation:landscape){.test{display:none}}"
        "@media screen(width:1024px){.test{display:none}}"
        "@media (width:){.test{display:none}}"
        "@media (min-width:1100px), ALL {.survives{color:purple}}"
        "</style></head><body><p class=test>Width</p><p class=at-edge>Boundary</p><p class=survives>Last</p></body>";
    unsigned reads=0;
    assert(tb_article_resources(0,html,&a,media_sheet,&reads,1023));
    assert(!reads && at_color("Width")==0xffff0000u && !at_color("Boundary") && at_color("Last")==0xff800080u);
    assert(tb_article_resources(0,html,&a,media_sheet,&reads,1024));
    assert(reads==1 && at_color("Width")==0xff0000ffu && at_color("Boundary")==0xff008000u);
    assert(tb_article_resources(0,html,&a,media_sheet,&reads,1025));
    assert(reads==2 && at_color("Width")==0xff0000ffu && !at_color("Boundary"));
    static const struct {const char *query; unsigned at_1023,at_1024,at_1025;} ranges[] = {
        {"(width>=1024px)",0,1,1}, {"(1024px <= WIDTH)",0,1,1},
        {"(width > 1024px)",0,0,1}, {"(1024px<width)",0,0,1},
        {"(width < 1024px)",1,0,0}, {"(1024px >= width)",1,1,0},
        {"(1024.00px = width)",0,1,0}, {"(width = 1024.001px)",0,0,0},
        {"(1023.999px < width < 1024.001px)",0,1,0},
        {"(1025px >= width > 1023.999999999px)",0,1,1},
        {"screen and (width >= 1024px) and (width < 1025px)",0,1,0},
        {"(width > 2048px), (1025px > width >= 1024px)",0,1,0},
        {"(width > -.25px)",1,1,1}, {"(width < 4294967296px)",0,0,0},
        {"(1023px < width > 1022px)",0,0,0}, {"(1024px = width <= 1024px)",0,0,0},
        {"(width < = 1025px)",0,0,0}, {"(width = = 1024px)",0,0,0},
        {"(width <= 100rem)",1,1,1}, {"(height <= 1025px)",0,0,0},
        {"(width = 64REM)",0,1,0}, {"(min-width:63.99em)",0,1,1},
        {"(width <= calc(64rem - .02px))",1,0,0},
        {"(calc(64rem - .02px) < width < calc(64em + .02px))",0,1,0},
        {"(width = CALC((64rem - 2px) + calc(1px + 1px)))",0,1,0},
        {"screen and (width >= calc(63em + 16px)) and (width <= 64rem)",0,1,0},
        {"(width > calc(2px - 3px))",1,1,1},
        {"(width <= calc(64rem-.02px))",0,0,0}, {"(width <= calc(64rem - .02px)",0,0,0},
        {"(width > calc(64rem - 100%))",0,0,0}, {"(width > calc(64rem + 0))",0,0,0},
        {"(width < calc(64rem * 2))",0,0,0}, {"(width < calc(4294967295rem))",0,0,0},
        {"(width < calc(4000000000px + 4000000000px + 4000000000px))",0,0,0},
        {"(width <= calc(64rem + .0000000001px))",0,0,0},
        {"(width <= calc(((((64rem))))))",0,0,0},
        {"(width < calc(1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 1px + 64rem))",0,0,0},
        {"(width < 1025.px)",0,0,0}, {"(width:1024.0px)",0,1,0},
        {"(prefers-color-scheme: LIGHT)",1,1,1}, {"(prefers-color-scheme: dark)",0,0,0},
        {"(prefers-color-scheme)",1,1,1}, {"(prefers-color-scheme: no-preference)",0,0,0},
        {"(min-hover: hover)",0,0,0}, {"(hover: hover)",1,1,1}, {"(hover: none)",0,0,0},
        {"(hover: hover junk)",0,0,0}, {"(any-hover)",1,1,1},
        {"(any-pointer: fine)",1,1,1}, {"(any-pointer: none)",0,0,0}, {"(pointer: coarse)",0,0,0},
        {"(pointer = fine)",0,0,0}, {"(pointer:)",0,0,0},
        {"screen and (width >= 1024px) and (hover) and (pointer: fine)",0,1,1},
        {"(prefers-color-scheme: dark), (hover: none), (any-pointer: fine)",1,1,1},
    };
    for (unsigned i=0;i<sizeof(ranges)/sizeof(*ranges);++i) {
        const char *query=ranges[i].query;
        size_t n=strlen(query);
        assert(tb_css_media_matches(query,n,1023)==(int)ranges[i].at_1023);
        assert(tb_css_media_matches(query,n,1024)==(int)ranges[i].at_1024);
        assert(tb_css_media_matches(query,n,1025)==(int)ranges[i].at_1025);
    }
    puts("PASS CSS media: viewport boundaries, ranges, font-relative units, additive calc and stylesheet filtering");
}
static const TbBand *band_at(const char *word)
{
    const char *text=strstr(a.text,word);
    assert(text && a.bands);
    unsigned offset=(unsigned)(text-a.text),index=0;
    while(index+1<a.bands && a.band[index+1].offset<=offset)++index;
    return a.band+index;
}
static void author_tab_sizes(void)
{
    assert(tb_article_read(0,
        "<html style='tab-size:3'><head><style>"
        "pre { tab-size: 4 } #strong {tab-size:var(--indent) !important}"
        "</style></head><body><pre id='strong' style='--indent:2.5;tab-size:6'>\tNamed</pre>"
        "<section style='tab-size:24px'><pre style='tab-size:inherit'>\tLength</pre>"
        "<pre style='tab-size:unset'>\tUnset</pre>"
        "<pre style='tab-size:initial'>\tInitial</pre></section>"
        "<pre style='tab-size:0'>\tZero</pre><pre style='tab-size:4;tab-size:-2'>\tValid</pre>"
        "<pre style='tab-size:5;tab-size:50%'>\tPercentage</pre>"
        "<div style='white-space:pre-wrap'>\tRoot</div></body></html>",&a));
    assert(!a.band_overflow && strstr(a.text,"\tNamed") && strstr(a.text,"\tZero"));
    assert(band_at("Named")->tab_size==251);
    assert(band_at("Length")->tab_size==(TB_CSS_TAB_PIXELS|2401));
    assert(band_at("Unset")->tab_size==(TB_CSS_TAB_PIXELS|2401));
    assert(band_at("Initial")->tab_size==801);
    assert(band_at("Zero")->tab_size==1);
    assert(band_at("Valid")->tab_size==401);
    assert(band_at("Percentage")->tab_size==501);
    assert(band_at("Root")->tab_size==301);
    assert(tb_article_read(0,"<pre>\tNext page</pre>",&a) && band_at("Next page")->tab_size==0);
    puts("PASS CSS tab-size: cascade, variables, inheritance, numeric and length bounds, reset");
}
static unsigned width_at_word(const char *word)
{
    unsigned box=band_at(word)->box;
    assert(box);
    return a.box[box-1].value.width;
}

static void font_relative_dimensions(void)
{
    assert(tb_article_read(0,"<html style='font-size:24px'><style>"
        ":root{--picture-height:2rem}.image{height:var(--picture-height)}"
        "</style><body><div style='font-size:12px'><a href='/target' style='font-size:.75em'>"
        "<img class=image src='/first' height=19 width=20 style='width:auto;max-width:10em'>"
        "<img src='/second' style='height:2.25em'>"
        "</a><img src='/sibling' style='height:2em'>"
        "<div style='width:9rem;max-width:10em'>Box width</div>"
        "<div style='display:flex'><div style='min-width:2rem;flex:0 1 8em'>Flex basis</div>"
        "<div style='flex:1;min-width:0'>Other item</div></div>"
        "<img src='/zero' width=40 style='width:0rem'>"
        "<img src='/invalid' width=27 style='width:5rrem'>"
        "<img src='/capped' style='width:4096rem'>"
        "</div></body></html>",&a));
    unsigned found=0;
    for(unsigned i=0;i<a.count;++i){
        const TbArticleMark *m=a.mark+i;
        if(m->kind!=TB_ART_IMAGE)continue;
        switch(found++){
        case 0:assert(m->width==TB_CSS_AUTO && m->height==49 && m->max_width==91 && m->owner);break;
        case 1:assert(m->height==21 && m->owner);break;
        case 2:assert(m->height==25 && !m->owner);break;
        case 3:assert(m->width==1);break;
        case 4:assert(m->width==28);break;
        case 5:assert(m->width==4097);break;
        default:assert(0);
        }
    }
    assert(found==6 && width_at_word("Box width")==217);
    assert(a.box[band_at("Box width")->box-1].value.max_width==121);
    assert(a.pairs==1 && a.pair[0].flex[0].basis==97 && a.pair[0].flex[0].min_width==49);
    assert(tb_article_read(0,"<p>Fresh page</p><img src='/fresh' style='height:2rem'>",&a));
    assert(a.count==1 && a.mark[0].height==33);
    puts("PASS relative geometry: image, variable, inline inheritance, Flex basis, clamp and reset");
}
static void math_layout_sizes(void)
{
    const char *html="<style>:root{--trim:804px;--cap:calc(100vw - var(--trim));--floor:110px}"
        ".pane{--trim:999px;width:clamp(var(--floor),calc(25% + 34.75px),var(--cap))}"
        ".nest{width:max(70px,min(calc(50% - 10px),200px),1px)}"
        ".loop{--a:calc(30px + var(--a));width:var(--a,90px)}"
        ".bad{width:77px;width:calc(10px+9px)}.zero{width:calc(4px - 8px)}"
        ".forced{width:clamp(90px,55px,40px)}"
        ".block{display:flex;gap:calc(9px + var(--missing, 8px))}"
        ".basis{flex-basis:calc(100% - 100px);min-width:0}.fill{width:50px;min-width:0}"
        "</style><div class=pane>Responsive pane</div><div class=nest>Nested sizes</div>"
        "<div class=loop>Cycle fallback</div><div class=bad>Invalid syntax</div>"
        "<div class=zero>Negative clamp</div><div class=forced>Minimum wins</div>"
        "<div class=block><div class=basis>Chosen basis</div><div class=fill>Fixed one</div></div>";
    assert(tb_article_resources(0,html,&a,NULL,NULL,1024));
    unsigned pane=width_at_word("Responsive pane"),nested=width_at_word("Nested sizes");
    assert(tb_css_pixels(pane,200)==110 && tb_css_pixels(pane,501)==160 && tb_css_pixels(pane,900)==220);
    assert(tb_css_pixels(nested,120)==70 && tb_css_pixels(nested,300)==140 && tb_css_pixels(nested,500)==200);
    assert(width_at_word("Cycle fallback")==91 && width_at_word("Invalid syntax")==78);
    assert(width_at_word("Negative clamp")==1 && width_at_word("Minimum wins")==91);
    assert(a.pairs==1 && a.pair[0].gap==17 && tb_css_pixels(a.pair[0].flex[0].basis,500)==400);
    assert(tb_article_resources(0,html,&a,NULL,NULL,940));
    assert(tb_css_pixels(width_at_word("Responsive pane"),501)==136);
    puts("PASS CSS math sizes: containing width, viewport, nested bounds, variable scope and invalid expressions");

    html="<style>:root{font-size:20px;--space:1rem;--row:calc(var(--space) * 4);--scalar:3.5}"
        ".a{width:calc(15px + 2 * 3rem / 4)}"
        ".b{font-size:24px;width:calc(25% * (min(2, 3) + 1) + 2em / 2)}"
        ".bad1{width:73px;width:calc(10px / (2 - 2))}"
        ".bad2{width:74px;width:calc(10px * 2px)}"
        ".bad3{width:75px;width:calc(10px + 2)}"
        ".bad4{width:76px;width:calc(10px / 2px)}"
        ".bad5{width:77px;width:calc(4 * 2)}"
        ".bad6{width:78px;width:calc(500px * 4096)}"
        ".bad7{width:79px;width:calc(1px * 2+ 3px)}"
        ".ordinary{width:calc(50% / 2 + 8px)}"
        ".grid{display:grid;width:520px;grid-template-columns:1fr 1fr;"
        "gap:calc(var(--row) / 2) calc(var(--scalar) * var(--space) / 2)}"
        ".simple{gap:2rem 1.75rem}"
        "</style><div class=a>Product precedence</div><div class=b>Typed lazy width</div>"
        "<div class=bad1>Zero divisor</div><div class=bad2>Length product</div>"
        "<div class=bad3>Mixed sum</div><div class=bad4>Length divisor</div>"
        "<div class=bad5>Number result</div><div class=bad6>Overflow result</div>"
        "<div class=bad7>Malformed sum</div><div class=ordinary>Plain percentage</div>"
        "<div class=grid><div>Card Alpha</div><div>Card Beta</div></div>"
        "<div class='grid simple'><div>Card Gamma</div><div>Card Delta</div></div>";
    assert(tb_article_resources(0,html,&a,NULL,NULL,1024));
    assert(width_at_word("Product precedence")==46);
    unsigned lazy=width_at_word("Typed lazy width");
    assert(tb_css_pixels(lazy,200)==174 && tb_css_pixels(lazy,400)==324);
    assert(tb_css_pixels(width_at_word("Plain percentage"),320)==88);
    assert(width_at_word("Zero divisor")==74 && width_at_word("Length product")==75);
    assert(width_at_word("Mixed sum")==76 && width_at_word("Length divisor")==77);
    assert(width_at_word("Number result")==78 && width_at_word("Overflow result")==79);
    assert(width_at_word("Malformed sum")==80);
    assert(a.pairs==2 && a.pair[0].gap==35 && a.pair[0].row_gap==40);
    assert(a.pair[1].gap==35 && a.pair[1].row_gap==40);
    assert(tb_article_read(0,"<div style='width:calc(1rem * 2)'>Default root basis</div>",&a));
    assert(width_at_word("Default root basis")==33);
    puts("PASS typed CSS math: products, division, relative bases, both gap axes and rejection");

    static TbSheet sheet;
    static const char inline_style[]="width:calc(2em + 1rem / 2)";
    const TbCssAttrs attrs={0};
    const TbCssTrail parent={0};
    TbCssTrail child={0},siblings={0};
    tb_css_reset_math(1024);
    TbDecl shared=tb_css_match(&sheet,"div","",0,"",0,inline_style,sizeof(inline_style)-1,
        &attrs,&parent,&child,&siblings,NULL,NULL);
    assert(shared.value[CSS_WIDTH]>65535u);
    /* More distinct font bases than the entire node arena, using one rule. */
    for(unsigned font=16u<<16;font<(16u<<16)+4096u;++font){
        TbDecl box=shared;
        tb_css_resolve_dimensions(&box,font,20u<<16);
        assert(box.value[CSS_WIDTH]==43);
    }
    puts("PASS CSS math font-only evaluation does not consume nodes per computed size");
}
static void visual_clipping(void)
{
    assert(tb_article_read(0,
        "<style>:root{--clip:rect(0 0 0 0)}"
        ".legacy{position:absolute;clip:rect(1px,1px,1px,1px)}"
        ".path{clip-path:var(--clip)} .rect{clip-path:rect(-1px 12px 12px 2px)}"
        ".inset{clip-path:inset(0 57% 0 43%)}"
        ".hide-important{clip-path:inset(50%)!important}"
        ".clipped + p{color:#123456}</style><body>"
        "<div class='legacy'>Legacy hidden<a href='/skip-legacy'>Skip</a></div>"
        "<div class='legacy' style='position:static'>Legacy static</div>"
        "<div class='legacy' style='clip:auto'>Legacy clear</div>"
        "<div class='path clipped'><p>Path hidden</p><img src='/skip-image.png' alt='Image hidden'></div>"
        "<p>Next sibling</p>"
        "<div class='path' style='clip-path:inset(20%)'>Partial inset</div>"
        "<div class='path' style='clip-path:inset(0 100% 0 -1%)'>Negative inset</div>"
        "<div class='path' style='clip-path:unset'>Path clear</div>"
        "<div class='path' style='clip-path:circle(45%)'>Circle fallback</div>"
        "<div class='path' style='clip-path:padding-box ellipse(20px farthest-side)'>Ellipse fallback</div>"
        "<div class='path' style='clip-path:content-box'>Box fallback</div>"
        "<div class='path' style='--shape:circle();clip-path:var(--shape)'>Variable fallback</div>"
        "<div style='clip-path:rect(0 0 0 0) padding-box'>Boxed rect hidden</div>"
        "<div style='clip-path:border-box inset(50%)'>Boxed inset hidden</div>"
        "<div class='path' style='clip-path:circle(-2px)'>Invalid circle hidden</div>"
        "<div class='path' style='clip-path:border-box ellipse() padding-box'>Duplicate box hidden</div>"
        "<div class='rect'>Partial rectangle</div>"
        "<div class='inset'>Inset hidden</div>"
        "<div class='hide-important' style='clip-path:none'>Important hidden</div>"
        "<div class='path' style='clip-path:rect(0 0 10px)'>Invalid hidden</div>"
        "<p><a href='/keep'>Readable link</a></p></body>",&a));
    assert(!strstr(a.text,"hidden") && !has_mark(TB_ART_LINK,"/skip-legacy") && !has_mark(TB_ART_IMAGE,"/skip-image.png"));
    assert(strstr(a.text,"Legacy static") && strstr(a.text,"Legacy clear") && strstr(a.text,"Partial inset"));
    assert(strstr(a.text,"Negative inset") && strstr(a.text,"Path clear") && strstr(a.text,"Partial rectangle"));
    assert(strstr(a.text,"Circle fallback") && strstr(a.text,"Ellipse fallback"));
    assert(strstr(a.text,"Box fallback") && strstr(a.text,"Variable fallback"));
    assert(has_mark(TB_ART_LINK,"/keep"));
    unsigned at=(unsigned)(strstr(a.text,"Next sibling")-a.text);
    int colored=0;
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].begin==at){
        unsigned color=a.run[i].flags>>TB_RUN_COLOR_SHIFT;
        colored=color && a.palette[color-1]==0xff123456u;
    }
    assert(colored);
    assert(tb_article_read(0,"<html style='clip-path:inset(50%)'><body>Root hidden</body></html>",&a) && !a.len);
    assert(tb_article_read(0,"<body style='clip-path:rect(0 0 0 0)'>Body hidden</body>",&a) && !a.len);
    assert(tb_article_read(0,"<body><p>Next page visible</p></body>",&a) && strstr(a.text,"Next page visible"));
    puts("PASS CSS visual clipping, resets, fixed edge syntax, variables, hidden targets and sibling cascade");
}

static void typography(void)
{
    assert(tb_article_read(0,"<head><style>.large{font-size:30px;line-height:1.5}"
        ".child{font-size:18px}.force{line-height:38px!important}</style></head>"
        "<body><div class=large>Heading<div class=child>Inherited</div>Tail</div>"
        "<div class=force style='font-size:14px;line-height:normal'>Priority</div>"
        "<div style='line-height:normal;font-size:99999px'>Default</div></body>",&a));
    assert(band_at("Heading")->font_size==30 && band_at("Heading")->line_height==45);
    assert(band_at("Inherited")->font_size==18 && band_at("Inherited")->line_height==27);
    assert(band_at("Tail")->font_size==30 && band_at("Tail")->line_height==45);
    assert(band_at("Priority")->font_size==14 && band_at("Priority")->line_height==38);
    assert(band_at("Default")->font_size==20 && !band_at("Default")->line_height);
    puts("PASS CSS block typography: cascade, inherited line-height ratio and parent restore");
}
static void relative_typography(void)
{
    const char *html="<style>:root{font-size:1.25rem;font-weight:650}"
        "body{font-size:90%;line-height:1.5} h1{font-size:1.6em;font-weight:575}"
        ".root{font-size:1.125rem} .outer{font-size:.575em} .inner{font-size:1.8em}"
        ".big{font-size:80px}.small-daughter{font-size:25%}"
        ".minimum{font-size:0} .bad{font-size:17px;font-size:109999px;font-size:-1em}"
        "</style><h1>Relative heading</h1><p class=root>Root relative</p>"
        "<section class=outer><p class=inner>Fractional inheritance</p></section>"
        "<section class=big>Clamped parent<p class=small-daughter>Unclamped basis</p></section>"
        "<p class=minimum>Small text</p><p class=bad>Invalid ignored</p><p>Parent restored</p>";
    assert(tb_article_read(0,html,&a));
    assert(band_at("Relative heading")->font_size==29 && band_at("Relative heading")->line_height==44);
    assert(!(at_flags("Relative heading")&TB_RUN_BOLD));
    assert(band_at("Root relative")->font_size==23 && (at_flags("Root relative")&TB_RUN_BOLD));
    assert(band_at("Fractional inheritance")->font_size==19);
    assert(band_at("Clamped parent")->font_size==36 && band_at("Unclamped basis")->font_size==20);
    assert(band_at("Small text")->font_size==8 && band_at("Invalid ignored")->font_size==17);
    assert(band_at("Parent restored")->font_size==18);
    assert(tb_article_read(0,"<body style='font-size:1em'><p>Initial basis</p><p style='font-size:1.5rem'>Unstyled root</p>",&a));
    assert(band_at("Initial basis")->font_size==16 && band_at("Unstyled root")->font_size==24);
    assert(tb_article_read(0,"<p>Reader default</p>",&a) && band_at("Reader default")->font_size==20);
    puts("PASS relative CSS typography: root, inheritance, limits and numeric font weight");
}
static void block_margin_reset(void)
{
    const char *html="<style>.tight{margin:0 16px}.logical{margin-block:0 0%;margin-left:9px}"
        ".override{margin:0}.override{margin-bottom:12px}"
        ".priority{margin:0!important;margin-block-end:12px}"
        ".invalid{margin-block:0 0 0}.nested{margin:0}</style>"
        "<main><div>Lead</div><h2 class=tight>Tight</h2><div>Tight next</div>"
        "<h2 class=logical>Logical</h2><div>Logical next</div>"
        "<h2 class=override>Override</h2><div>Override next</div>"
        "<h2 class=priority style='margin-bottom:8px'>Priority</h2><div>Priority next</div>"
        "<h2 class=invalid>Invalid</h2><div>Invalid next</div>"
        "<section class=nested><div>Section lead</div>"
        "<h2 style='margin-top:0px;margin-bottom:auto'>Longhand</h2><div>Longhand next</div>"
        "<h2>Default</h2><div>Default next</div></section></main>";
    assert(tb_article_read(0,html,&a));
    assert(strstr(a.text,"Lead\r\nTight\r\nTight next\r\nLogical\r\nLogical next\r\nOverride\r\nOverride next"));
    assert(strstr(a.text,"Override next\r\nPriority\r\nPriority next\r\n\r\nInvalid\r\n\r\nInvalid next"));
    assert(strstr(a.text,"Section lead\r\nLonghand\r\nLonghand next\r\n\r\nDefault\r\n\r\nDefault next"));
    assert(a.box[band_at("Tight")->box-1].value.ml==17);
    assert(a.box[band_at("Logical")->box-1].value.ml==10);
    assert(a.margins==1 && a.margin[0].bottom==12 && !a.margin[0].top);
    assert(a.margin[0].at==(unsigned)(strstr(a.text,"Override")-a.text)+strlen("Override"));
    assert(tb_article_read(0,"<main><div style='margin:7px 0 13px'><h2 style='margin:0 0 17px'>Nested</h2></div>"
        "<div style='display:none;margin:10px'>Hidden</div><div style='margin:12px'></div>"
        "<div style='margin-top:5px'><img src=local.png></div><div>Tail</div></main>",&a));
    assert(a.margins==3 && a.margin[0].at==0 && a.margin[0].top==7 && !a.margin[0].bottom);
    assert(a.margin[1].at==strlen("Nested") && a.margin[1].bottom==17);
    assert(a.count==1 && a.mark[0].kind==TB_ART_IMAGE && a.margin[2].at==a.mark[0].offset && a.margin[2].top==5);
    puts("PASS CSS block margins: pixel offsets, priority, non-inheritance, empty and hidden blocks");
}
static TbCssSource structure_sheet(void *ctx,const char *parent,const char *ref,int anonymous,int more_external)
{
    (void)parent;
    (void)more_external;
    assert(!anonymous);
    unsigned *reads=ctx;
    static const char stylesheet[]="html > body {color:green;font-size:17px} body > p {color:blue}";
    assert(!strcmp(ref,"rules.css"));
    ++*reads;
    return (TbCssSource){stylesheet,sizeof(stylesheet)-1,NULL};
}

static void document_structure(void)
{
    unsigned reads=0;
    const char markup[]="<!doctype html>\n<title>Invisible head title</title>"
        "<template><base href=/not-a-base><link rel=stylesheet href=bad.css>"
        "<script>var dead='</template>'</script><template><p>Hidden template</template></template>"
        "<link rel=stylesheet href=rules.css><style>html{color:purple} :root{color:red}"
        "body > p > i {color:orange} p.active div {color:purple}"
        "h2 {font-size:18px}</style>"
        "<h1>Primary</h1><h2>Author</h2><h3>Third</h3><h4>Fourth</h4><h5>Fifth</h5><h6>Sixth</h6>"
        "<p class=active style='font-size:25px'><i>Paragraph</i><div>Following block</div>"
        "<p>Sibling paragraph<p><a href=/next>Following link</a>";
    assert(tb_article_resources(0,markup,&a,structure_sheet,&reads,1024) && reads==1 && a.passive);
    assert(!strstr(a.text,"head title") && !strstr(a.text,"Hidden template"));
    assert(band_at("Primary")->font_size==32 && band_at("Author")->font_size==18);
    assert(band_at("Third")->font_size==24 && band_at("Fourth")->font_size==22);
    assert(band_at("Fifth")->font_size==20 && band_at("Sixth")->font_size==18);
    assert(at_color("Primary")==0xff008000u && at_color("Paragraph")==0xffffa500u);
    assert(at_color("Following block")==0xff008000u && at_color("Sibling paragraph")==0xff0000ffu);
    assert(band_at("Paragraph")->font_size==25 && band_at("Following block")->font_size==17);
    assert(has_mark(TB_ART_LINK,"/next"));
    const char explicit_root[]="<html lang=en style='font-size:19px'><head><style>"
        ":root {color:darkgreen;line-height:1.5}html{color:red}[lang=en]>body>p{color:blue}"
        "</style><body><p>Explicit child<div>Root fallback</div>";
    assert(tb_article_read(0,explicit_root,&a));
    assert(at_color("Explicit child")==0xff0000ffu && at_color("Root fallback")==0xff006400u);
    assert(band_at("Root fallback")->font_size==19 && band_at("Root fallback")->line_height==29);
    assert(tb_article_resources(0,"<link rel=stylesheet href=rules.css><meta http-equiv=refresh><p>Blocked",&a,structure_sheet,&reads,1024));
    assert(reads==1 && !a.passive && !at_color("Blocked"));
    assert(tb_article_resources(0,"<link rel=stylesheet href=rules.css><meta http-equiv=x-revision><p>Style applies",&a,structure_sheet,&reads,1024));
    assert(reads==2 && a.passive && at_color("Style applies")==0xff0000ffu);
    assert(tb_article_resources(0,"<link rel=stylesheet href=rules.css><meta http-equiv='CONTENT-SECURITY-POLICY'><p>Policy directive",&a,structure_sheet,&reads,1024));
    assert(reads==2 && !a.passive && !at_color("Policy directive"));
    assert(tb_article_resources(0,"<link rel=stylesheet href=rules.css><meta http-equiv='&#99ontent-security-policy'><p>Encoded directive",&a,structure_sheet,&reads,1024));
    assert(reads==2 && !a.passive && !at_color("Encoded directive"));
    assert(tb_article_read(0,"\r\nPlain text <em>fragment</em>",&a) && !strcmp(a.text,"Plain text fragment"));
    assert(tb_article_read(0,"<template><div>Never emit this</div><img src=dead.png><script>",&a) && !a.len && !a.count);
    assert(tb_article_read(0,"<html hidden><p>Invisible root",&a) && !a.len);
    assert(tb_article_read(0,"<p class=late>Before sheet</p><STYLE>.late{color:purple;font-size:26px}</STYLE>"
        "<template><style>.late{display:none}</style></template>"
        "<script>const sample='<style>.late{display:none}</style>';</script>"
        "<style media='print'>.late{display:none}</style>"
        "<style type='x-invalid'>.late{display:none}</style><p class=late>After sheet",&a));
    assert(at_color("Before sheet")==0xff800080u && at_color("After sheet")==0xff800080u);
    assert(band_at("Before sheet")->font_size==26 && band_at("After sheet")->font_size==26);
    assert(tb_article_resources(0,"<body><p class=late>Before policy</p><style>.late{display:none}</style>"
        "<link rel=stylesheet href=rules.css><meta http-equiv='content-security-policy'>"
        "<style>.late{display:none}</style>",&a,structure_sheet,&reads,1024));
    assert(strstr(a.text,"Before policy") && !a.passive && reads==2);
    assert(tb_article_read(0,"<body><p class=late>Fresh after body CSS</p>",&a));
    assert(!at_color("Fresh after body CSS"));
    puts("PASS implied document elements, inert templates, root CSS, baked heading sizes, optional paragraph end");
}

static void ancestors(void)
{
    assert(tb_article_read(0,"<head><style>.same .same{color:#abc} body .box i{color:#123} #special{color:#987}"
        ".outer ++ span, .safe{display:none}.too .many .levels i{display:none}.box .box i{font-weight:bold}"
        ".item b{color:#def}</style></head><body><div class='same'>Single<span class='same'>Double</span></div>"
        "<div class=box><i id=special>Ident</i><i>Flat</i><div class=box><p><i>Nested</i></p></div></div>"
        "<span class=safe>Safe</span><i>Sibling</i><ol><li class=item><b>First</b><li><b>Second</b></ol></body>",&a));
    assert(!at_color("Single") && at_color("Double")==0xffaabbccu && at_color("Ident")==0xff998877u);
    assert(at_color("Nested")==0xff112233u && (at_flags("Nested")&TB_RUN_BOLD) && !(at_flags("Flat")&TB_RUN_BOLD));
    assert(strstr(a.text,"Safe") && !at_color("Sibling") && at_color("First")==0xffddeeffu && !at_color("Second"));
    puts("PASS descendant prefix scope, specificity, unsupported groups, optional closing and sibling isolation");
    assert(tb_article_read(0,"<head><style>.box>p{color:#123}.box > section i{color:#456}.box section > b{color:#789}"
        ".safe, .bad>>p{display:none}.safe, p>{display:none}.safe, >p{display:none}</style></head>"
        "<body><div class=box><p>Direct</p><section><p>Deep</p><div><i>Leaf</i><b>RemoteB</b></div><b>ChildB</b></section>"
        "<div><section><i>NoLeaf</i><b>NestedB</b></section></div></div><p class=safe>Outside</p></body>",&a));
    assert(at_color("Direct")==0xff112233u && !at_color("Deep") && !at_color("Outside"));
    assert(at_color("Leaf")==0xff445566u && !at_color("NoLeaf") && !at_color("RemoteB"));
    assert(at_color("ChildB")==0xff778899u && at_color("NestedB")==0xff778899u);
    puts("PASS direct child, mixed combinators and invalid selector groups");
    assert(tb_article_read(0,"<head><style>.hot.cold{color:red}p.hot{color:blue}"
        "#winner{color:green}.a.b>.c.d .hot.cold{color:red}"
        "#alpha.hot,.hot#beta{font-weight:bold}.safe,.a.b.c{display:none}"
        "</style></head><body><div class='a b'><section class='d c'>"
        "<p id=winner class='hot cold'>IdWins</p><p class='cold hot hot'>Both</p>"
        "</section></div><p class='hot coldish'>OnlyOne</p><span class='Cold hot'>CaseMiss</span>"
        "<p class=hot id=alpha>IdFirst</p><p class=hot id=beta>ClassFirst</p>"
        "<p id=alpha>MissingClass</p><p class=safe>SafeGroup</p></body>",&a));
    assert(at_color("IdWins")==0xff008000u && at_color("Both")==0xffff0000u);
    assert(at_color("OnlyOne")==0xff0000ffu && !at_color("CaseMiss") && strstr(a.text,"SafeGroup"));
    assert((at_flags("IdFirst")&TB_RUN_BOLD) && (at_flags("ClassFirst")&TB_RUN_BOLD) && !(at_flags("MissingClass")&TB_RUN_BOLD));
    puts("PASS compound class tokens, ID order, specificity and unsupported group rollback");
    assert(tb_article_read(0,"<body><p style='color:GrEeN'>Mixed</p><p style='color:lightgoldenrodyellow'>Long</p>"
        "<p style='color:aliceblue'>First</p><p style='color:yellowgreen'>Last</p><p style='color:green;color:greenish'>Unknown</p></body>",&a));
    assert(at_color("Mixed")==0xff008000u && at_color("Long")==0xfffafad2u && at_color("Unknown")==0xff008000u);
    assert(at_color("First")==0xfff0f8ffu && at_color("Last")==0xff9acd32u);
}

static void closed_navigation(void)
{
    assert(tb_article_read(0,"<style>.show{display:block}#closed + .next{color:red}</style>"
        "<a href='#start'>Skip</a><nav><a href='/guide'>Guide</a>"
        "<button type=button aria-expanded=false aria-controls=closed>Menu</button><!-- comment -->"
        "<div id=closed><a href='/lost'>Hidden menu</a><img src=lost.png></div><p class=next>Visible neighbor</p>"
        "<button type=button aria-expanded=true aria-controls=open>Menu</button><div id=open>Open menu</div>"
        "<button type=button aria-expanded=false aria-controls=override>Menu</button><div class=show id=override>Author override</div>"
        "<button type=button aria-expanded=false aria-controls=separate>Menu</button><span></span><div id=separate>Not adjacent</div>"
        "<button type=button aria-expanded=false aria-controls=text>Menu</button>Text<div id=text>After text</div>"
        "<button type=button aria-expanded=false aria-controls=inert>Menu</button><template><p>Inert</p></template><div id=inert>After template</div>"
        "<button type=button aria-expanded=false aria-controls='one two'>Menu</button><div id=one>Multiple IDs</div>"
        "<button type=button aria-expanded=true aria-expanded=false aria-controls=duplicate>Menu</button><div id=duplicate>First state</div>"
        "</nav><main><div id=start></div><h1>Repository</h1>"
        "<button type=button aria-expanded=false aria-controls=body>Menu</button><div id=body>Body details</div></main>",&a));
    assert(!strstr(a.text,"Hidden menu") && !has_mark(TB_ART_LINK,"/lost") && !has_mark(TB_ART_IMAGE,"lost.png"));
    assert(at_color("Visible neighbor")==0xffff0000u && has_mark(TB_ART_LINK,"/guide"));
    assert(strstr(a.text,"Open menu") && strstr(a.text,"Author override") && strstr(a.text,"Not adjacent"));
    assert(strstr(a.text,"After text") && strstr(a.text,"After template") && strstr(a.text,"Multiple IDs"));
    assert(strstr(a.text,"First state") && strstr(a.text,"Body details"));
    assert(has_mark(TB_ART_LINK,"#start") && has_mark(TB_ART_SECTION,"start"));
    assert(tb_article_read(0,"<nav><ul><li><button type=button>Unavailable</button><li>Real entry<li><i hidden>X</i></ul>"
        "<ol><li>First<li><button>Unavailable</button><li><span>Third</span></ol></nav>",&a));
    assert(strstr(a.text,"  - Real entry") && !strstr(a.text,"- \r") && !strstr(a.text,"Unavailable"));
    assert(strstr(a.text,"  1. First") && strstr(a.text,"  3. Third") && !strstr(a.text,"2. "));
    assert(tb_article_read(0,"<nav><div id=closed>Fresh navigation</div></nav>",&a) && strstr(a.text,"Fresh navigation"));
    puts("PASS direct closed navigation pairs, visible overrides, isolation, sibling CSS and forward block fragments");
}
static void flex_bases(void)
{
    int left=0,right=0;
    assert(tb_article_read(0,"<style>.left{flex:1 0 30% !important}.right{flex:1 1 120px;flex-grow:2}</style>"
        "<div style='display:flex;gap:17px'><div class=left style='flex-basis:200px'>First</div>"
        "<div class=right style='width:190px'>Second</div></div>",&a));
    assert(a.pairs==1 && a.pair[0].n==2 && !a.pair[0].disabled);
    assert(a.pair[0].flex[0].basis==TB_CSS_PERCENT+30 && a.pair[0].flex[1].basis==121);
    assert(a.pair[0].flex[0].grow==1 && a.pair[0].flex[1].grow==2);
    assert(tb_css_flex_widths(a.pair[0].flex,501,17,&left,&right) && left==221 && right==263);
    assert(!tb_css_flex_widths(a.pair[0].flex,190,17,&left,&right));
    assert(tb_article_read(0,"<div style='display:flex;gap:17px'><div style='flex:1; width:190px'>First</div>"
        "<div style='flex:2 0 0'>Second</div></div>",&a));
    assert(a.pairs==1 && !a.pair[0].disabled);
    assert(tb_css_flex_widths(a.pair[0].flex,501,17,&left,&right) && left==161 && right==323);
    assert(tb_article_read(0,"<div style='display:flex'><div style='flex:none;width:120px'>First</div>"
        "<div style='flex:auto'>Second</div></div>",&a));
    assert(a.pairs==1 && !a.pair[0].disabled);
    assert(tb_css_flex_widths(a.pair[0].flex,500,0,&left,&right) && left==120 && right==380);
    assert(tb_article_read(0,"<div style='display:flex'><div style='flex:1 0 min-content'>First</div>"
        "<div style='flex:2'>Second</div></div>",&a));
    assert(a.pairs==1 && a.pair[0].disabled);
    assert(tb_article_read(0,"<div style='display:flex'><div style='flex:0.5'>First</div>"
        "<div style='flex:2'>Second</div></div>",&a));
    assert(a.pairs==1 && a.pair[0].disabled);
    assert(tb_article_read(0,"<style>:root{--rail:200px;--full:1 1 0%;--twice:2}"
        ".rail{flex:0 0 var(--rail) !important}.fill{flex:var(--full);flex-grow:var(--twice)}</style>"
        "<div style='display:flex'><a href='#target' style='position:absolute'>Skip control</a>"
        "<nav class=rail style='flex-basis:12px'>Reference rail</nav><i style='position:fixed'></i>"
        "<main class=fill><p id=target>Reference text</p></main></div>",&a));
    assert(a.pairs==1 && a.pair[0].n==2 && !a.pair[0].disabled && strstr(a.text,"Skip control"));
    assert(a.pair[0].flex[0].basis==201 && !a.pair[0].flex[0].grow && !a.pair[0].flex[0].shrink);
    assert(a.pair[0].flex[1].basis==TB_CSS_PERCENT && a.pair[0].flex[1].grow==2);
    assert(tb_article_read(0,"<div style='display:flex;--right:51px'>"
        "<div style='width:67px;flex:none;flex:0 0 var(--missing)'>First</div>"
        "<div style='flex:1 0 var(--missing,var(--right));flex-shrink:2'>Second</div></div>",&a));
    assert(a.pairs==1 && a.pair[0].n==2 && !a.pair[0].disabled);
    assert(a.pair[0].flex[0].basis==68 && !a.pair[0].flex[0].grow && a.pair[0].flex[0].shrink==1);
    assert(a.pair[0].flex[1].basis==52 && a.pair[0].flex[1].grow==1 && a.pair[0].flex[1].shrink==2);
    puts("PASS flex shorthand and longhand cascade, bases, positive free space and source-order fallback");
}
static void flex_empty_clear(void)
{
    const char *items="<main style='order:1;flex:1'>Main text</main>"
        "<aside style='width:180px;flex-shrink:0'>Contents text</aside>";
    const struct {const char *extra_css,*third;unsigned items;} cases[]={
        {"","<div style='clear:both'> \n</div>",2},
        {"","<div style='clear:both'>Third item</div>",3},
        {"","<div style='clear:both;margin-top:8px'></div>",3},
        {"","<div id=section style='clear:both'></div>",3},
        {";gap:8px","<div style='clear:both'></div>",3},
        {"","<div></div>",3},
    };
    char html[512];
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        snprintf(html,sizeof(html),"<div style='display:flex%s'>%s%s</div>",
                 cases[i].extra_css,items,cases[i].third);
        assert(tb_article_read(0,html,&a) && a.pairs==1 && a.pair[0].n==cases[i].items);
        if(cases[i].items==2)assert(!a.pair[0].disabled && (a.pair[0].grid_flags&TB_GRID_REVERSE));
    }
    puts("PASS reversed Flex ignores only a neutral empty clear item");
}

static void long_preview_keeps_rail(void)
{
    static char html[80000];
    const char *head="<style>.frame{display:flex}.body{order:1;flex:1;min-width:0}"
        ".guide{width:200px;flex-shrink:0}.body+.hidden{display:none}</style>"
        "<div class=frame><div class=body><main><h1>Preview start</h1>"
        "<a href='#early'>Go early</a><h2 id=early>Early section</h2>"
        "<template></div><nav>Template decoy</nav></template>"
        "<script>var x='</div><nav>Script decoy</nav>';</script><p>";
    const char *guide="</p></main></div><!-- same parent -->"
        "<div role=navigation class=guide><h2>Long page guide</h2>"
        "<a href='/catalogue'>Catalogue link</a> <a href='#early'>Return early</a></div></div>";
    size_t prefix=strlen(head);
    memcpy(html,head,prefix);
    memset(html+prefix,'Q',40000);
    size_t cut=prefix+40000;
    strcpy(html+cut,guide);
    assert(tb_article_read(0,html,&a) && a.truncated && a.rail_mark && a.len<TB_ART_TEXT);
    assert(strstr(a.text,"Preview start") && strstr(a.text,"Long page guide") && has_mark(TB_ART_LINK,"/catalogue"));
    assert(!strstr(a.text,"Template decoy") && !strstr(a.text,"Script decoy"));
    assert(a.pairs==1 && !a.pair[0].disabled && a.pair[0].n==2 && (a.pair[0].grid_flags&TB_GRID_REVERSE));

    strcpy(html+cut,"</p></main></div><div role=navigation class=hidden><p>Hidden guide</p></div></div>");
    assert(tb_article_read(0,html,&a) && a.truncated && !a.rail_mark && a.len==TB_ART_TEXT);
    assert(!strstr(a.text,"Hidden guide"));
    strcpy(html+cut,"</p></main></div></div><nav><p>Unrelated guide</p></nav>");
    assert(tb_article_read(0,html,&a) && a.truncated && !a.rail_mark && a.len==TB_ART_TEXT);
    assert(!strstr(a.text,"Unrelated guide"));
    const char *with_details="</p><details><summary>Toggle</summary>Details text</details><p>";
    strcpy(html+cut,with_details);
    strcat(html,guide);
    assert(tb_article_read(0,html,&a) && a.truncated && !a.rail_mark && a.len==TB_ART_TEXT);
    strcpy(html+prefix+42,guide);
    assert(tb_article_read(0,html,&a) && !a.truncated && !a.rail_mark && strstr(a.text,"Long page guide"));
    tb_markdown_read("# Plain page",&a);
    assert(!a.rail_mark);
    puts("PASS long preview rail, landmarks, author-hidden fallback, inert markup and short-page reset");
}

static void flex_constraints(void)
{
    int left=0,right=0;
    assert(tb_article_read(0,"<style>.a{flex:0 2 240px !important}.b{flex:0 1 160px;min-width:0 !important}</style>"
        "<div style='display:flex;gap:17px'><div class=a style='flex-shrink:0;min-width:0'>First</div>"
        "<div class=b style='min-width:150px'>Second</div></div>",&a));
    assert(a.pairs==1 && a.pair[0].n==2 && !a.pair[0].disabled);
    TbFlexItem *item=a.pair[0].flex;
    assert(item[0].shrink==2 && item[1].shrink==1 && item[1].min_width==1);
    assert(tb_css_flex_widths(item,337,17,&left,&right) && left==180 && right==140);
    item[0].min_width=201;
    assert(tb_css_flex_widths(item,337,17,&left,&right) && left==200 && right==120);
    item[0].shrink=0;
    assert(tb_css_flex_widths(item,337,17,&left,&right) && left==240 && right==80);
    item[1].min_width=0;
    assert(!tb_css_flex_widths(item,337,17,&left,&right));
    item[1].min_width=TB_CSS_PERCENT+30;
    assert(!tb_css_flex_widths(item,337,17,&left,&right));
    assert(tb_article_read(0,"<div style='display:flex;gap:17px'><div style='flex:1;max-width:120px'>First</div>"
        "<div style='flex:1'>Second</div></div>",&a));
    assert(tb_css_flex_widths(a.pair[0].flex,337,17,&left,&right) && left==120 && right==200);
    assert(tb_article_read(0,"<div style='display:flex;gap:17px'><div style='flex:none;width:50%'>First</div>"
        "<div style='flex:initial;width:190px;min-width:0'>Second</div></div>",&a));
    assert(a.pair[0].flex[0].shrink==0 && a.pair[0].flex[1].shrink==1);
    assert(tb_css_flex_widths(a.pair[0].flex,337,17,&left,&right) && left==168 && right==152);
    puts("PASS flex weighted deficit, zero shrink, min/max redistribution and important masks");
}
static void flex_wrapped_full_row(void)
{
    assert(tb_article_read(0,"<body><div style='display:flex;flex-wrap:wrap'>"
        "<div style='display:flex;flex-wrap:wrap;flex-basis:100%'>"
        "<div style='width:120px'>Source</div><div style='width:80px'>Notes</div></div></div></body>",&a));
    assert(a.pairs==2 && a.pair[0].wrap && a.pair[0].n==1 && !a.pair[0].disabled);
    assert(a.pair[1].wrap && a.pair[1].parent_pair==1 && a.pair[1].n==2 && !a.pair[1].disabled);
    assert(strstr(a.text,"Source\r\nNotes"));
    assert(tb_article_read(0,"<body><div style='display:flex;flex-wrap:wrap'>"
        "<div style='display:flex;flex-wrap:wrap;flex-basis:60%'>"
        "<div style='width:120px'>Source</div><div style='width:80px'>Notes</div></div></div></body>",&a));
    assert(a.pairs==1 && strstr(a.text,"Source\r\nNotes"));

    const char *parent[] = {"height:auto", "min-height:100px", "height:120px"};
    for(unsigned i=0;i<sizeof(parent)/sizeof(parent[0]);++i){
        char html[640];
        snprintf(html,sizeof(html),"<!doctype html><section style='%s'>"
            "<div style='display:flex;flex-wrap:wrap;height:100%%'>"
            "<div style='display:flex;flex-wrap:wrap;flex-basis:100%%'>"
            "<div style='width:120px'>Source</div><div style='width:80px'>Notes</div>"
            "</div></div></section>",parent[i]);
        assert(tb_article_read(0,html,&a) && strstr(a.text,"Source\r\nNotes"));
        if(i<2){
            assert(a.pairs==2 && !a.pair[0].fixed_height && !a.pair[0].disabled);
            assert(a.pair[1].parent_pair==1 && a.pair[1].n==2 && !a.pair[1].disabled);
        }else assert(a.pairs==1 && a.pair[0].fixed_height==TB_CSS_AUTO && a.pair[0].disabled);
    }
    puts("PASS wrapped percent height under auto, min-height and definite parents");
}

static void flex_flow_wrap(void)
{
    const struct {const char *style; unsigned pairs,wrap;} cases[]={
        {"flex-flow:wrap row",1,1},
        {"flex-flow:wrap",1,1},
        {"flex-flow:wrap-reverse row",1,2},
        {"flex-flow:var(--axis);--axis:row wrap-reverse",1,2},
        {"flex-flow:row wrap-reverse;flex-wrap:wrap",1,1},
        {"flex-direction:column;flex-flow:wrap",1,1},
        {"flex-flow:row wrap;flex-wrap:nowrap",1,0},
        {"flex-wrap:nowrap!important;flex-flow:wrap row",1,0},
        {"flex-flow:wrap;flex-flow:wrap wrap",1,1},
        {"flex-flow:wrap;flex-flow:initial",1,0},
        {"flex-flow:column wrap",0,0},
        {"flex-flow:var(--axis);--axis:wrap row",1,1},
        {"flex-flow:var(--axis);--axis:wrap row;flex-wrap:var(--lines,nowrap)",1,0},
        {"flex-flow:wrap;flex-flow:var(--missing)",1,0},
        {"flex-flow:wrap;flex-flow:inherit",0,0},
    };
    char html[640];
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        snprintf(html,sizeof(html),"<!doctype html><div style='display:flex;width:100px;height:100px;%s'>"
            "<div style='width:50px;height:50px'>One</div><div style='width:50px;height:50px'>Two</div></div>",cases[i].style);
        assert(tb_article_read(0,html,&a) && a.pairs==cases[i].pairs);
        if(a.pairs){
            assert(a.pair[0].wrap==cases[i].wrap && a.pair[0].n==2 && !a.pair[0].disabled);
            if(cases[i].wrap)assert(a.pair[0].fixed_height==101 && a.pair[0].child_width[0]==51);
        }
    }
    const struct {const char *style;unsigned mode,height;} packing[]={
        {"align-content:space-between",TB_ALIGN_CONTENT_BETWEEN,101},
        {"align-content:var(--space);--space:space-around",TB_ALIGN_CONTENT_AROUND,101},
        {"align-content:space-evenly!important;align-content:center",TB_ALIGN_CONTENT_EVENLY,101},
        {"align-content:space-between;align-content:nonsense",TB_ALIGN_CONTENT_BETWEEN,101},
        {"align-content:space-around;align-content:space-evenly",TB_ALIGN_CONTENT_EVENLY,101},
        {"align-content:space-between;align-content:initial",0,101},
        {"align-content:space-between;align-content:var(--missing)",0,101},
        {"align-content:space-between;align-content:center",TB_ALIGN_CONTENT_CENTER,101},
        {"align-content:var(--pos)!important;--pos:safe center;align-content:end",TB_ALIGN_CONTENT_CENTER,101},
        {"align-content:start",TB_ALIGN_CONTENT_START,101},
        {"align-content:end",TB_ALIGN_CONTENT_END,101},
        {"align-content:safe flex-start",TB_ALIGN_CONTENT_FLEX_START,101},
        {"align-content:var(--pos);--pos:flex-end",TB_ALIGN_CONTENT_FLEX_END,101},
        {"align-content:space-between;align-content:safe space-around",TB_ALIGN_CONTENT_BETWEEN,101},
        {"align-content:space-between;align-content:unsafe center",0,TB_CSS_AUTO},
        {"align-content:space-between;place-content:center",TB_ALIGN_CONTENT_BETWEEN,TB_CSS_AUTO},
    };
    for(unsigned i=0;i<sizeof(packing)/sizeof(*packing);++i){
        snprintf(html,sizeof(html),"<!doctype html><div style='display:flex;width:100px;height:100px;flex-wrap:wrap;"
            "background:#e02030;%s'><div style='width:50px;height:50px'>One</div>"
            "<div style='width:50px;height:50px'>Two</div></div>",packing[i].style);
        assert(tb_article_read(0,html,&a) && a.pairs==1);
        assert(a.pair[0].cross_pack==packing[i].mode && a.pair[0].fixed_height==packing[i].height);
        assert(a.pair[0].cross_surface && ((a.surface[a.pair[0].cross_surface-1].color&0xffffffu)==0xe02030u));
    }
    puts("PASS flex-flow reset, unordered components, deferred cascade and fixed cross sizing");
}

static void flex_three_columns(void)
{
    TbFlexItem items[3]={{101,1,0,1,1},{101,1,0,2,1},{101,1,0,1,1}};
    int width[3];
    assert(tb_css_flex_wrap_line(items,3,500,16,width));
    assert(width[0]==142 && width[1]==184 && width[2]==142);
    items[0].max_width=126;
    assert(tb_css_flex_wrap_line(items,3,500,16,width));
    assert(width[0]==125 && width[1]==195 && width[2]==148);
    items[0]=(TbFlexItem){121,1,0,0,2};
    items[1]=(TbFlexItem){131,1,0,0,1};
    items[2]=(TbFlexItem){151,1,0,0,1};
    assert(tb_css_flex_wrap_line(items,3,340,10,width));
    assert(width[0]==84 && width[1]==110 && width[2]==126);
    items[0].min_width=101;
    assert(tb_css_flex_wrap_line(items,3,340,10,width));
    assert(width[0]==100 && width[1]==103 && width[2]==117);
    assert(!tb_css_flex_wrap_line(items,4,340,10,width));
    puts("PASS three flex items: weighted growth, shrink, limits and exact total width");
}
static void grid_tracks(void)
{
    int left=0,right=0;
    assert(tb_article_read(0,"<style>.grid{display:grid;grid-template-columns:minmax(0, 2fr) 1fr;gap:3px 17px}</style>"
        "<div class=grid><div>Left</div><aside>Right</aside></div>",&a));
    assert(a.pairs==1 && a.pair[0].n==2 && !a.pair[0].disabled && a.pair[0].gap==17);
    assert(tb_css_grid_widths(a.pair[0].tracks,501,17,&left,&right) && left==322 && right==162);
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:30% minmax(0, 1fr)'>"
        "<div>Left</div><div>Right</div></div>",&a));
    assert(tb_css_grid_widths(a.pair[0].tracks,501,17,&left,&right) && left==150 && right==334);
    assert(!tb_css_grid_widths(a.pair[0].tracks,70,17,&left,&right));
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:repeat( 2, minmax(0, 1fr))'>"
        "<div>First</div><div>Second</div></div>",&a) && a.pairs==1);
    assert(tb_css_grid_widths(a.pair[0].tracks,502,17,&left,&right) && left==242 && right==243);
    assert(tb_article_read(0,"<style>:root{font-size:20px;--rail:8rem;--gap:20px;--tracks:2}"
        ".rail{display:grid;grid-template-columns:var(--rail) calc(100% - var(--rail) - var(--gap));gap:var(--gap)}"
        ".equal{display:grid;grid-template-columns:repeat(var(--tracks), calc((100% - 20px) / 2));gap:20px}"
        ".invalid{display:grid;grid-template-columns:1fr calc(100px / 0)}"
        ".wide{display:grid;grid-template-columns:repeat(3,calc(100px * 1.5))}</style>"
        "<div class=rail><div>Left rail</div><div>Right body</div></div>"
        "<div class=equal><div>Equal first</div><div>Equal second</div></div>"
        "<div class=invalid><div>Invalid first</div><div>Invalid second</div></div>"
        "<div class=wide><div>Too many first</div><div>Too many second</div></div>",&a));
    assert(a.pairs==2);
    assert(tb_css_grid_widths(a.pair[0].tracks,521,(int)a.pair[0].gap,&left,&right) && left==160 && right==341);
    assert(tb_css_grid_widths(a.pair[0].tracks,341,(int)a.pair[0].gap,&left,&right) && left==160 && right==161);
    assert(!tb_css_grid_widths(a.pair[0].tracks,210,(int)a.pair[0].gap,&left,&right));
    assert(tb_css_grid_widths(a.pair[1].tracks,521,(int)a.pair[1].gap,&left,&right) && left==250 && right==250);
    puts("PASS calculated Grid tracks use the parent width and font, expand variables and stay two-track");
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:1fr 1fr;grid-template-columns:repeat(3,1fr)'>"
        "<div>Left</div><div>Right</div></div>",&a) && !a.pairs);
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:1fr 1fr'>"
        "<div style='grid-column:2'>First</div><div>Second</div></div>",&a));
    assert(a.pairs==1 && a.pair[0].disabled && strstr(a.text,"First\r\nSecond"));
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:1fr 1fr;grid-auto-flow:column'>"
        "<div>First</div><div>Second</div></div>",&a) && !a.pairs);
    puts("PASS grid tracks, fractions, fixed repeat, gap, rounding and unsupported placement fallback");
    const char *automatic="<style>:root{--minimum:160px;--row:13px}"
        ".fill,.fit{display:grid;grid-gap:9px 10px;grid-row-gap:var(--row)}"
        ".fill{grid-template-columns:repeat(auto-fill,minmax(var(--minimum),1fr))}"
        ".fit{grid-template-columns:repeat(auto-fit, minmax(160px, 1fr));column-gap:17px}</style>"
        "<div class=fill><div>First</div><div>Second</div></div>"
        "<div class=fit><div>Third</div><div>Fourth</div></div>";
    assert(tb_article_read(0,automatic,&a) && a.pairs==2);
    assert(a.pair[0].gap==10 && a.pair[1].gap==17 && a.pair[0].row_gap==13 && a.pair[1].row_gap==13);
    int widths[TB_CSS_FLEX_LINE_ITEMS];
    unsigned fill=a.pair[0].tracks,fit=a.pair[1].tracks;
    assert(!tb_css_grid_widths(fill,500,10,&left,&right));
    assert(tb_css_grid_repeat(fill,329,10,4,widths)==1 && widths[0]==329);
    assert(tb_css_grid_repeat(fill,330,10,4,widths)==2 && widths[0]==160 && widths[1]==160);
    assert(tb_css_grid_repeat(fill,501,10,2,widths)==3 && widths[0]==160 && widths[1]==160 && widths[2]==161);
    assert(tb_css_grid_repeat(fit,501,17,2,widths)==2 && widths[0]==242 && widths[1]==242);
    assert(tb_css_grid_repeat(fit,701,17,1,widths)==1 && widths[0]==701);
    assert(!tb_css_grid_repeat(fill,670,10,8,widths) && !tb_css_grid_repeat(fill,159,10,2,widths));
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:repeat(auto-fit,minmax(20%,1fr))'>"
        "<div>First</div><div>Second</div></div>",&a) && !a.pairs);
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:repeat(auto-fill,minmax(160px, 2fr))'>"
        "<div>First</div><div>Second</div></div>",&a) && !a.pairs);
    puts("PASS bounded automatic Grid count, gap aliases, remainder, empty-track collapse and unsupported fallback");
}
static void reader_select_limits(void)
{
    const char *forms="<h1>Filter limits</h1><form hidden>Hidden form</form>"
        "<form style='display:none'>Hidden author form</form>"
        "<form><p>Outside label <select><option>Default choice<option selected label='One &amp; two'>Unused text</select> End label</p>"
        "<input type=hidden name=s value='Private value'></form>";
    assert(tb_article_read(0,forms,&a));
    assert(strstr(a.text,"Outside label One & two End label") && !strstr(a.text,"Hidden"));
    assert(!strstr(a.text,"Unused text") && !strstr(a.text,"Private value") && !a.count);
    char sample[9600];
    strcpy(sample,"<h1>Filter limits</h1><select><option>First visible fallback");
    size_t n=strlen(sample);
    memset(sample+n,' ',8192);
    strcpy(sample+n+8192,"<option selected>Last visible fallback</select><p>Reader continues</p>");
    assert(tb_article_read(0,sample,&a) && strstr(a.text,"First visible fallback Last visible fallback"));
    assert(strstr(a.text,"Reader continues"));
    strcpy(sample,"<h1>Filter limits</h1><select><option>First visible fallback");
    for(unsigned i=0;i<63;++i)strcat(sample,"\n<option>Other");
    strcat(sample,"\n<option selected>Last visible fallback</select><p>Reader continues</p>");
    assert(tb_article_read(0,sample,&a) && strstr(a.text,"First visible fallback Other"));
    assert(strstr(a.text,"Last visible fallback") && strstr(a.text,"Reader continues"));
    puts("PASS read-only selects, hidden forms, invisible values and bounded fallback");
}
static void reader_text_fields(void)
{
    const char *forms="<style>.off{display:none}</style><form>"
        "<p>Search: <input type=search placeholder='A &amp; B'></p>"
        "<p>Value: <input value='Rail &amp; road' value='Duplicate' placeholder='Wrong hint'></p>"
        "<p>Empty: <input TYPE=TeXt value='' placeholder='Enter a region'></p>"
        "<p>Space: <input value=' ' placeholder='Wrong blank'>tail</p>"
        "<input class=off value='Omitted CSS'><input hidden value='Omitted HTML'>"
        "<input type=hidden value='Omitted hidden'><input type=password value='Omitted password' placeholder='Omitted hint'>"
        "<input type=submit value='Omitted submit'><p>Default: <select><option>Wide choice</select></p>"
        "</form>";
    assert(tb_article_read(0,forms,&a));
    assert(strstr(a.text,"Search: A & B") && strstr(a.text,"Value: Rail & road"));
    assert(strstr(a.text,"Empty: Enter a region") && strstr(a.text,"Space: tail"));
    assert(strstr(a.text,"Default: Wide choice") && !strstr(a.text,"Wrong") && !strstr(a.text,"Omitted"));
    assert(!strstr(a.text,"Duplicate") && !a.count);
    char sample[8600];
    strcpy(sample,"<p>Long: <input placeholder='");
    size_t n=strlen(sample);
    memset(sample+n,' ',8192);
    strcpy(sample+n+8192,"over budget'>reader continues</p>");
    assert(tb_article_read(0,sample,&a) && strstr(a.text,"Long: reader continues") && !strstr(a.text,"over budget"));
    puts("PASS bounded text field values, placeholders, hidden controls and plain reading flow");
}
static void reader_search_limits(void)
{
    const char *open="<form action='/docs'>";
    const char *field="<input name=q placeholder='Find docs'>";
    char sample[8400];
    snprintf(sample,sizeof(sample),"%s%s<!-- <input type=hidden name=ignore> -->"
        "<button title='a > b'>Find</button></form><p>Reader continues</p>",open,field);
    assert(tb_article_read(0,sample,&a) && a.count==1 && a.mark[0].kind==TB_ART_SEARCH);
    assert(!strcmp(a.mark[0].value+1,"/docs") && strstr(a.text,"Reader continues"));

    const char *prefix[]={"<!--","<button title='"};
    const char *suffix[]={"--></form>","'>Find</button></form>"};
    for(unsigned i=0;i<2;++i){
        snprintf(sample,sizeof(sample),"%s%s%s",open,field,prefix[i]);
        size_t content=strlen(sample),limit=strlen(open)+8192;
        size_t suffix_length=strlen(suffix[i]);
        memset(sample+content,'x',limit-suffix_length-content);
        strcpy(sample+limit-suffix_length,suffix[i]);
        strcpy(sample+limit,"<p>Reader continues</p>");
        assert(tb_article_read(0,sample,&a) && a.count==1 && a.mark[0].kind==TB_ART_SEARCH);
        memset(sample+content,'x',limit+1-content);
        strcpy(sample+limit+1,suffix[i]);
        strcat(sample,"<p>Reader continues</p>");
        assert(tb_article_read(0,sample,&a) && !a.count);
        assert(strstr(a.text,"Find docs") && strstr(a.text,"Reader continues"));
    }
    assert(tb_article_read(0,"<form action='/docs'><input type=submit name=go value='Find now'>"
                           " <input name=q placeholder='Find docs'></form>",&a));
    assert(a.count==1 && a.mark[0].kind==TB_ART_SEARCH && a.mark[0].value[0]=='1');
    assert(strstr(a.text,"Find now Find docs"));
    unsigned bound=0;
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].link){assert(a.run[i].link==1);++bound;}
    assert(bound);
    assert(tb_article_read(0,"<form><input name=q placeholder='Find docs'><input type=submit name=go></form>",&a));
    assert(!a.count && strstr(a.text,"Find docs"));
    assert(tb_article_read(0,"<form><input name=q placeholder='Find docs'>"
                           "<input type=submit name=go value=Go><button>Other</button></form>",&a));
    assert(!a.count && strstr(a.text,"Find docs"));
    const char *inert="<input type=search name=q placeholder='Find docs'>"
        "<template><div><template><input name=extra></template></div>"
        "<input type=submit name=wrong value=wrong></template>"
        "<input type=submit value=Find></form>";
    snprintf(sample,sizeof(sample),"<form accept-charset='UTF-8' action=/docs>%s",inert);
    assert(tb_article_read(0,sample,&a) && a.count==1 && a.mark[0].kind==TB_ART_SEARCH);
    assert(strstr(a.text,"Find docs") && !strstr(a.text,"wrong"));
    snprintf(sample,sizeof(sample),"<form accept-charset=windows-1252>%s",inert);
    assert(tb_article_read(0,sample,&a) && !a.count && strstr(a.text,"Find docs"));
    assert(tb_article_read(0,"<form><input name=q placeholder='Find docs'>"
           "<template><script>var tag='</template>';</script></template></form>",&a));
    assert(!a.count && strstr(a.text,"Find docs"));
    TbSearchFields fields={.size=sizeof("go\0Find +&"),.query_offset=sizeof("go\0Find +&"),.bytes="go\0Find +&"};
    char url[TB_ADDRESS_LIMIT+1];
    assert(tb_search_query("/docs?old#hash","q","a b",&fields,url) && !strcmp(url,"/docs?go=Find+%2B%26&q=a+b"));
    fields.query_offset=0;
    assert(tb_search_query("/docs","q","a b",&fields,url) && !strcmp(url,"/docs?q=a+b&go=Find+%2B%26"));
    fields.query_offset=1;
    assert(!tb_search_query("/docs","q","a b",&fields,url));
    const char *fixed_only="<input name=q placeholder='Find docs'><input type=hidden name=a value=one>";
    const char *fallback[]={
        "<input type=hidden name=b><input type=hidden name=c><input type=hidden name=d><input type=hidden name=e>",
        "<input type=hidden name=_char&#115;et_ value=ignored>",
        "<input hidden name=b value='line\nbreak'>",
        "<input hidden type=password name=password value='secret'>",
        "<input type=text aria-hidden=true name=b value=ignored>",
        "<input type=hidden name=b form=other value=ignored>"
    };
    for(unsigned i=0;i<sizeof(fallback)/sizeof(*fallback);++i){
        snprintf(sample,sizeof(sample),"%s%s%s</form><p>Reader continues</p>",open,fixed_only,fallback[i]);
        assert(tb_article_read(0,sample,&a) && !a.count && strstr(a.text,"Find docs") && strstr(a.text,"Reader continues"));
    }
    char payload[128];
    memset(payload,'x',127);payload[127]=0;
    snprintf(sample,sizeof(sample),"%s%s<input type=hidden name=b value='%s'><input type=hidden name=c value='%s'></form>",
             open,fixed_only,payload,payload);
    assert(tb_article_read(0,sample,&a) && !a.count && strstr(a.text,"Find docs") && !strstr(a.text,payload));
    puts("PASS bounded reader GET form with fixed fields, inert controls and submission order");
}
static void natural_image_modes(void)
{
    const char *html="<style>img{object-fit:none}.a{--fit:scale-down;object-fit:var(--fit)}"
        ".b{object-fit:initial}</style><img src=a.png><img src=b.png class=a><img src=c.png class=b>";
    assert(tb_article_read(0,html,&a) && a.count==3);
    const unsigned fit=TB_PICTURE_NONE|TB_PICTURE_SCALE_DOWN|TB_PICTURE_CONTAIN|TB_PICTURE_COVER;
    assert((a.mark[0].picture_flags&fit)==TB_PICTURE_NONE);
    assert((a.mark[1].picture_flags&fit)==TB_PICTURE_SCALE_DOWN);
    assert(!(a.mark[2].picture_flags&fit));
}
static void image_positions(void)
{
    static const struct {const char *value; unsigned x,y;} cases[]={
        {"top right",1000,0},{"bottom",500,1000},{".5% 87.5%",5,875},
        {"bottom 12.4% right 25%",750,876},{"left 40% center",400,500},
        {"left 50%",0,500},{"center right",1000,500},{"unset",0,0},
        {"right left",0,0},{"top 20%",0,0},{"center center left",0,0},
        {"0% 100.1%",0,0x63e9u},{"50% -7%",500,0x5fbau},
        {"right -11% bottom 107%",0x6456u,0x5fbau},
        {"-819.1% 819.1%",0x4001u,0x7fffu},
        {"-819.2%",0,0},{"819.2%",0,0},{"3276.8%",0,0},
        {"left 2px top 0%",0xa002u,0},
        {"bottom 1px right 2px",0xe002u,0xe001u},{"-2px 3px",0x9ffeu,0xa003u},
        {"50% -4px",500,0x9ffcu},{"right -2px center",0xdffeu,500},
        {"bottom -1px left 20%",200,0xdfffu},{"8191px -8191px",0xbfffu,0x8001u},
        {"8192px",0,0},{"left 2 top 0",0,0}
    };
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        char html[512];
        snprintf(html,sizeof(html),"<style>img{object-fit:cover;object-position:right bottom}"
                 "img.mark{--pos:%s;object-position:var(--pos)}"
                 "img.mark{object-position:center center left}</style>"
                 "<img width=60 height=60 class=mark src=p.png alt=Photo>",cases[i].value);
        assert(tb_article_read(0,html,&a) && a.count==1);
        unsigned x=cases[i].x,y=cases[i].y;
        unsigned expected=0;
        if(x || y){
            if(x<=TB_IMAGE_POSITION_SCALE)++x;
            if(y<=TB_IMAGE_POSITION_SCALE)++y;
            expected=x|(y<<16);
        }
        if(a.mark[0].image_position!=expected)
            fprintf(stderr,"object-position %s: got %08x expected %08x\n",cases[i].value,a.mark[0].image_position,expected);
        assert(a.mark[0].image_position==expected);
    }
    static const struct {const char *position; uint32_t axes,delta;} affine[]={
        {"calc(25% + 1.25px) 7.75px",0x600060fau,0x007c0014u},
        {"bottom .75px right calc(25% + var(--inset))",0x63e862eeu,0xfff4ffecu},
        {"left .5px top 1px",0xa0016000u,8},
        {"calc((25% + 3px) / 2) bottom",0x03e9607du,24},
        {"calc(50%+2px) top",0x000103e9u,0},
        {"calc(50% + 2) top",0x000103e9u,0}
    };
    for(unsigned i=0;i<sizeof(affine)/sizeof(*affine);++i){
        char html[512];
        snprintf(html,sizeof(html),"<style>img{--inset:1.25px;object-position:right top}"
                 "img{object-position:%s}</style><img src=p.png alt=P>",affine[i].position);
        assert(tb_article_read(0,html,&a) && a.count==1);
        if(a.mark[0].image_position!=affine[i].axes || a.mark[0].image_position_offset!=affine[i].delta)
            fprintf(stderr,"object-position %s: got %08x/%08x, expected %08x/%08x\n",
                    affine[i].position,a.mark[0].image_position,a.mark[0].image_position_offset,affine[i].axes,affine[i].delta);
        assert(a.mark[0].image_position==affine[i].axes && a.mark[0].image_position_offset==affine[i].delta);
    }
    char gallery[6144];
    size_t used=0;
    for(unsigned i=0;i<67;++i){
        unsigned offset=i==66?0:i;
        used+=(size_t)snprintf(gallery+used,sizeof(gallery)-used,
                "<img style='object-position:calc(25%% + %u.25px) top' src=p.png alt=P>",offset);
        assert(used<sizeof(gallery));
    }
    assert(tb_article_read(0,gallery,&a) && a.count==67);
    assert(a.mark[0].image_position_offset==4 && a.mark[63].image_position_offset==63*16+4);
    assert(!a.mark[64].image_position && !a.mark[65].image_position);
    assert(a.mark[66].image_position==a.mark[0].image_position && a.mark[66].image_position_offset==4);
    assert(tb_article_read(0,"<img style='object-position:calc(25% + 64.25px) top' src=p.png alt=P>",&a));
    assert(a.count==1 && a.mark[0].image_position_offset==64*16+4);
    puts("PASS affine object position: px, percentages, variables, syntax, fixed slots and navigation reset");
    assert(tb_article_read(0,"<img style='object-position:bottom;object-position:unset' src=p.png alt=P>", &a));
    assert(a.count==1 && a.mark[0].image_position==((501u<<16)|501u));
    assert(tb_article_read(0,"<p style='object-position:left 25%'><img src=p.png alt=P></p>", &a));
    assert(a.count==1 && !a.mark[0].image_position);
}

static void image_track(void)
{
    const char *style="<style>.card{display:grid;grid-template-rows:var(--tracks);--tracks:max-content 120px 1fr}"
        ".card img{object-fit:var(--fit,cover);height:100%;width:100%}"
        ".card .plain{object-fit:fill}</style>";
    char html[1024];
    const char *fragments[]={
        "<div>Title</div><div hidden>Not a track</div><img src=p.png alt=Photo><div>Content</div>",
        "<div>Title</div><img class=plain src=p.png alt=Photo><div>Content</div><footer>Footer</footer>",
        "Text<div>Title</div><img src=p.png alt=Photo><div>Content</div>",
        "<div>Title</div><img src=p.png alt=Photo><div style='grid-row:3'>Content</div>",
        "<div>Title</div><div><img src=p.png alt=Photo></div><div>Content</div>",
        "<div>Title</div><img src=p.png alt=Photo><div>Content</div><div>Footer</div><div>Over limit</div>",
        "<div>Title</div><img style='height:31px' src=p.png alt=Photo><div>Content</div>"
    };
    for(unsigned i=0;i<sizeof(fragments)/sizeof(*fragments);++i){
        snprintf(html,sizeof(html),"%s<article class=card>%s</article>",style,fragments[i]);
        assert(tb_article_read(0,html,&a) && a.count==1 && a.mark[0].kind==TB_ART_IMAGE);
        assert(a.mark[0].height==(i<2?121u:i==6?32u:0u));
        assert(((a.mark[0].picture_flags&TB_PICTURE_COVER)!=0)==(i!=1));
    }
    /* Explicit auto height has the same basis as an omitted height. The
     * last block has exactly the same style as its neighbor: its offset must
     * still be retained, with no source character inserted for the track. */
    const char *outer[]={"", "align-items:start", "align-items:center", "", ""};
    const char *item[]={"height:auto", "height:auto", "height:auto", "height:100%", "margin:1px 0"};
    for(unsigned i=0;i<sizeof(outer)/sizeof(*outer);++i){
        snprintf(html,sizeof(html),"%s<div style='display:grid;grid-template-columns:1fr 1fr;%s'>"
            "<div class=card style='%s'>%s</div><div class=card>%s</div></div>",style,outer[i],item[i],fragments[1],fragments[0]);
        assert(tb_article_read(0,html,&a) && a.pairs==1 && !a.pair[0].disabled && a.count==2);
        assert(a.mark[0].height==121 && a.mark[1].height==121);
        unsigned left=a.pair[0].child_width[0],right=a.pair[0].child_width[1];
        assert(right==((i==1 || i==2)?0:1));
        if(i)assert(left==0);
        else {
            assert(left>1 && !strncmp(a.text+left-2,"Footer",6));
            int found=0;
            for(unsigned j=0;j<a.bands;++j)found|=a.band[j].offset==left-2;
            assert(found);
        }
    }
    puts("PASS fixed image track, fit cascade, in-flow card tail, and non-stretch fallback");
}
static void grid_fixed_paint(void)
{
    const char *css="<!doctype html><style>.grid{display:grid;width:88px;height:151px;"
        "grid-template-columns:var(--col,55px);grid-template-rows:var(--rows,17px 21px 31px);"
        "row-gap:7px;align-content:space-between;background:#aa0000}"
        ".grid div{background:#118822}.last{grid-row:var(--slot,3 / 4)!important;grid-row:1/2}"
        ".second{grid-row:2;grid-column:1 / 2}</style>";
    const char *cases[]={
        "<div class=last></div><div></div><div class=second></div>",
        "<div class=last></div><div class=last></div>",
        "<div style='grid-row:1 / 3'></div>",
        "<div style='width:56px'></div>",
        "<div style='grid-area:1 / 1'></div>",
        "<div><div>Readable fallback</div></div>",
        "<div></div><div hidden>Not an item</div>",
        "<div style='height:17px;width:55px'></div>",
        "<div style='height:0'></div>",
    };
    char html[800];
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        snprintf(html,sizeof(html),"%s<div>Before</div><div class=grid>%s</div><div>After</div>",css,cases[i]);
        assert(tb_article_read(0,html,&a));
        assert(a.paint_grids==(i==0 || i==4 || i>=6?1u:0u));
        if(i==5)assert(strstr(a.text,"Readable fallback"));
        else assert(!strcmp(a.text,"Before\r\nAfter\r\n"));
        if(!a.paint_grids)continue;
        const TbPaintGrid *p=a.paint_grid;
        assert(p->at==8 && p->rows==3 && p->width==55 && p->track[0]==17 && p->track[1]==21 && p->track[2]==31 &&
               p->gap==7 && p->height==151 && p->mode==TB_ALIGN_CONTENT_BETWEEN && p->surface);
        if(!i)assert(p->n==3 && p->item[0].row==3 && p->item[1].row==1 && p->item[2].row==2);
        if(i==4)assert(p->n==1 && p->item[0].row==1);
        if(i==7)assert(p->item[0].height==17 && p->item[0].width==55);
        if(i==8)assert(!p->item[0].surface);
    }
    snprintf(html,sizeof(html),"%s<div>Before</div><div class=grid><div class=last>Source first</div>"
        "<div><span>Source</span> <a href='/next'>second</a></div><div class=second>Source third</div></div><div>After</div>",css);
    assert(tb_article_read(0,html,&a));
    assert(a.paint_grids==1 && a.count==1 && a.mark[0].kind==TB_ART_LINK);
    const TbPaintGrid *p=a.paint_grid;
    assert(p->n==3 && p->item[0].row==3 && p->item[1].row==1 && p->item[2].row==2);
    assert(p->at==p->item[0].begin && p->end==p->item[2].end && !strncmp(a.text+p->end,"After",5));
    assert(!strcmp(a.text,"Before\r\nSource first\r\nSource second\r\nSource third\r\nAfter\r\n"));
    snprintf(html,sizeof(html),"%s<div class=grid><div class=last></div><div><a href='/next'>Only row</a></div>"
        "<div class=second></div></div><div>After</div>",css);
    assert(tb_article_read(0,html,&a) && a.paint_grids==1);
    assert(!strcmp(a.text,"Only row\r\nAfter\r\n") && p->n==3 && p->end==10);
    assert(p->item[0].begin==p->item[0].end && p->item[1].begin==0 && p->item[1].end==10 &&
           p->item[2].begin==10 && p->item[2].end==10);
    const char *rejected[]={"Anonymous<div>Keep text</div>","<div><span style='font-size:30px'>Keep text</span></div>",
        "<div style='width:0'>Keep text</div>","<div>Keep text<br>Both lines</div>"};
    for(unsigned i=0;i<sizeof(rejected)/sizeof(*rejected);++i){
        snprintf(html,sizeof(html),"%s<div class=grid>%s</div>",css,rejected[i]);
        assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Keep text"));
    }
    assert(tb_article_read(0,"<p>Next document</p>",&a) && !a.paint_grids);
    puts("PASS fixed Grid paint and text ranges, cascade, row reservations, fallback and navigation reset");
}

static void grid_area_cells(void)
{
    const char *css="<!doctype html><style>.grid{display:grid;grid-template-columns:var(--t,100px 120px 99px);gap:7px 11px}"
        ".grid>div{padding:7px 9px 11px 13px;background:#118822}"
        ".a{grid-area:1/1/2/2;grid-column:2/3}.b{grid-row:1!important;grid-area:2/3/3/4}"
        ".c{grid-column:1;grid-area:2/3!important}.d{grid-area:1/1}.empty{grid-area:3/2}</style>";
    const char *main="<div class=a>Alpha</div><div class=b><a href='/next'>Bravo</a></div>"
        "<div class=c>Charlie</div><div class=d>Delta</div><div>Echo</div><div class=empty></div>";
    char html[1200];
    snprintf(html,sizeof(html),"%s<div class=grid>%s</div><div>After</div>",css,main);
    assert(tb_article_read(0,html,&a));
    assert(a.paint_grids==1 && a.count==1 && a.mark[0].kind==TB_ART_LINK && a.mark[0].offset==7);
    const TbPaintGrid *p=a.paint_grid;
    assert(!p->height && p->track[0]==100 && p->track[1]==120 && p->track[2]==99 && p->gap==7 && p->width==11);
    assert(p->n==6 && p->item[0].row==2 && p->item[1].row==3 && p->item[2].row==6 &&
           p->item[3].row==1 && p->item[4].row==4 && p->item[5].row==8 && p->item[5].begin==p->item[5].end);
    assert(p->item[0].width==(9u<<8|13u) && p->item[0].height==(11u<<8|7u) && a.margins==0);
    assert(!strcmp(a.text,"Alpha\r\nBravo\r\nCharlie\r\nDelta\r\nEcho\r\nAfter\r\n"));
    const char *bad[]={"grid-area:1/1", "grid-area:named", "grid-area:1/1/1/2", "grid-area:2/1/2/span 4",
        "grid-area:1/1/3/2", "grid-area:2/1;grid-column-end:9", "grid-area:2/1;padding:50px"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i){
        snprintf(html,sizeof(html),"%s<div class=grid><div class=d>Delta</div><div style='%s'>Keep text</div></div>",css,bad[i]);
        assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Keep text"));
    }
    assert(tb_article_read(0,"<style>.g{display:grid;grid-template-columns:repeat(3,70px)}</style>"
        "<div class=g><div>One</div><div>Two</div></div>",&a) && a.paint_grids==1);
    assert(a.paint_grid[0].track[2]==70 && a.paint_grid[0].item[1].row==2);
    puts("PASS natural three-column Grid: numeric areas, cascade, reservations, padding and readable fallback");
}

static void grid_line_cascade(void)
{
    static const struct {const char *css;unsigned slot;} cases[]={
        {"grid-row-start:1;grid-row-end:2;grid-column-start:2;grid-column-end:3",2},
        {"grid-area:2/2/3/4;grid-column-end:3",5},
        {"grid-row-start:3;grid-area:2/3;grid-column-end:4",6},
        {"grid-row-start:2!important;grid-area:1/2;grid-column-start:3",6},
        {"grid-column-end:4!important;grid-area:1/2",2},
        {"grid-row-end:3;grid-column-end:4",6},
        {"grid-row:3 / 2;grid-column:3 / 3",6},
        {"grid-row-start:+01;grid-row-end:+02;grid-column-start:002;grid-column-end:+03",2},
        {"grid-area:2/3;grid-row-end:0;grid-column-start:2px;grid-area:1/2/",6},
        {"grid-area:1/3;grid-column:2 / initial;grid-row:1 / 2 / 3",3},
        {"grid-area:2/3;grid-column-end:far-side",0},
        {"grid-area:2/3;grid-column-end:span 2;grid-column-end:4",6},
        {"grid-area:2/3;grid-column-end:span 2",0},
        {"grid-area:2/3;grid-column-end:-1",0},
        {"grid-area:2/3;grid-column-start:9999999999999",0},
        {"grid-area:2/3;grid-row:span 0",6},
        {"grid-area:2/3;grid-column-end:inherit",0},
        {"grid-area:2/3;grid-column:auto;grid-row:unset",2},
        {"grid-area:var(--area);grid-column-end:var(--end,3)",5},
        {"grid-area:var(--area);grid-row:var(--row,3 / 4);grid-column-end:var(--end,3)",8},
        {"grid-area:2/3;grid-area:var(--undefined)",2},
        {"grid-area:var(--invalid)",2},
        {"grid-area:named;grid-row:2;grid-column:3",6},
        {"grid-area:named;grid-row-start:2;grid-column-start:3",0},
        {"grid-area:2/3;grid:inherit",6},
    };
    const char *css="<!doctype html><style>.g{display:grid;grid-template-columns:repeat(3,70px);"
        "--area:2 / 2 / 3 / 4;--invalid:0/2}.first{grid-area:1/1}</style>";
    char html[960];
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        snprintf(html,sizeof(html),"%s<div class=g><div class=first>First</div><div style='%s'>Read me</div></div>",css,cases[i].css);
        assert(tb_article_read(0,html,&a) && strstr(a.text,"Read me"));
        if(cases[i].slot)assert(a.paint_grids==1 && a.paint_grid[0].n==2 && a.paint_grid[0].item[1].row==cases[i].slot);
        else assert(!a.paint_grids);
    }
    assert(tb_article_read(0,"<style>@layer early,late;"
        "@layer early{.x{grid-column-end:3!important}}@layer late{#hit{grid-column-end:4!important}}"
        ".g{display:grid;grid-template-columns:repeat(3,70px)}#hit{grid-area:1/2/2/4}</style>"
        "<div class=g><div class=x id=hit style='grid-column-end:4'>Read me</div></div>",&a));
    assert(a.paint_grids==1 && a.paint_grid[0].item[0].row==2);
    puts("PASS independent Grid lines: CSS layers, mixed shorthand, variables, rejection and implicit reset");
}

static void grid_named_lines(void)
{
    static TbArticle a;
    const char *css="<style>.g{display:grid;--columns:[card-start repeatable] 80px [repeatable] 100px "
        "[card-end right repeatable] 120px [last];grid-template-columns:var(--columns);"
        "grid-template-rows:[top] auto [lower] auto [base];--right:right / last}</style>";
    char html[4096];
    /* The valid variable shorthand participates alongside the winning column shorthand. */
    const char *valid_cells="<div style='grid-row:top / lower;grid-column:card'>Alpha</div>"
        "<div style='--place:top / right / base / last;grid-area:var(--place);grid-column:var(--right)'>Bravo</div>"
        "<div style='grid-area:lower / repeatable 1 / base / repeatable 2'>Charlie</div>"
        "<div style='grid-row-start:lower;grid-column:repeatable -2 / -1 repeatable'>Delta</div>";
    snprintf(html,sizeof(html),"%s<div class=g>%s</div>",css,valid_cells);
    assert(tb_article_read(0,html,&a) && a.paint_grids==1 && a.paint_grid[0].n==4);
    const TbPaintItem *item=a.paint_grid[0].item;
    assert(item[0].row==1 && item[0].zero==1 && item[1].row==3 && item[1].zero==4);
    assert(item[2].row==4 && !item[2].zero && item[3].row==5 && !item[3].zero);

    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:[left] 80px [right];"
        "grid-template-rows:[first] 20px [next] 30px [end];height:50px'>"
        "<div style='grid-area:next / left / end / right'>Read me</div></div>",&a));
    assert(a.paint_grids==1 && a.paint_grid[0].rows==2 && a.paint_grid[0].item[0].row==2);

    assert(tb_article_read(0,"<style>.g{display:grid}.a{grid-template-columns:[same] 80px 100px 120px}"
        ".b{grid-template-columns:80px [same] 100px 120px}.item{grid-column-start:same}</style>"
        "<div class='g a'><div class=item>First</div></div><p>Between</p>"
        "<div class='g b'><div class=item>Second</div></div>",&a));
    assert(a.paint_grids==2 && a.paint_grid[0].item[0].row==1 && a.paint_grid[1].item[0].row==2);

    const char *bad[]={"right 3", "Right", "span right", "missing", "last"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i){
        snprintf(html,sizeof(html),"%s<div class=g><div style='grid-column-start:%s'>Read me</div></div>",css,bad[i]);
        assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Read me"));
    }
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:80px 100px 120px'>"
       "<div style='grid-column-start:right'>Read me</div></div>",&a) && !a.paint_grids);
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:[a b c d e f g h i j k l m] 80px 100px 120px'>"
        "<div>Read me</div></div>",&a) && !a.paint_grids && strstr(a.text,"Read me"));

    /* Invalid shorthands must not consume the name quota of later valid rules. */
    size_t n=(size_t)snprintf(html,sizeof(html),"%s<style>.x{grid-column-start:right;",css);
    for(unsigned i=0;i<70;++i)n+=(size_t)snprintf(html+n,sizeof(html)-n,"grid-column:bad%u / 0;",i);
    snprintf(html+n,sizeof(html)-n,"}</style><div class=g><div class=x>Read me</div></div>");
    assert(tb_article_read(0,html,&a) && a.paint_grids==1 && a.paint_grid[0].item[0].row==3);
    puts("PASS Grid named lines: explicit axes, variables, repeat indices, fixed rows, scope and bounded fallback");
}

static void grid_template_areas(void)
{
    static TbArticle a;
    const char *css="<style>.g{display:grid;grid-template-columns:80px 100px 120px;gap:7px 11px;"
        "--areas:'alpha alpha bravo' 'charlie delta bravo' '... ... ...';grid-template-areas:var(--areas)}"
        ".a{grid-area:alpha}.b{grid-area:bravo}.c{grid-area:charlie}.d{grid-area:delta;grid-column-end:delta-end}</style>";
    const char *items="<div class=a>Alpha</div><div class=b>Bravo</div><div class=c>Charlie</div><div class=d>Delta</div>";
    char html[4096];
    snprintf(html,sizeof(html),"%s<div class=g>%s</div>",css,items);
    assert(tb_article_read(0,html,&a) && a.paint_grids==1 && a.paint_grid[0].n==4 && a.paint_grid[0].rows==3);
    const TbPaintItem *item=a.paint_grid[0].item;
    assert(item[0].row==1 && item[0].zero==1 && item[1].row==3 && item[1].zero==4);
    assert(item[2].row==4 && !item[2].zero && item[3].row==5 && !item[3].zero);

    const char *bad[]={"'a a a' 'a . a'", "'a a a' 'a a'", "'a a a' ''", "'a ! a'", "invalid"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i){
        snprintf(html,sizeof(html),"%s<style>.g{grid-template-areas:%s}</style><div class=g>%s</div>",css,bad[i],items);
        assert(tb_article_read(0,html,&a) && a.paint_grids==1 && a.paint_grid[0].item[1].row==3);
    }
    const char *fallback[]={"none", "inherit", "var(--missing)", "'a a a a'", "'a a a' 'a a a' 'a a a' 'a a a'"};
    for(unsigned i=0;i<sizeof(fallback)/sizeof(*fallback);++i){
        snprintf(html,sizeof(html),"%s<style>.g{grid-template-areas:%s}</style><div class=g>%s</div>",css,fallback[i],items);
        assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Bravo"));
    }
    assert(tb_article_read(0,"<style>.g{display:grid;grid-template-columns:80px [end-start] 100px 120px;"
        "grid-template-areas:'end other other'}.item{grid-column:end-start 2 / other-end}</style>"
        "<div class=g><div class=item>Read me</div></div>",&a));
    assert(a.paint_grids==1 && a.paint_grid[0].item[0].row==2 && a.paint_grid[0].item[0].zero==1);

    assert(tb_article_read(0,"<style>.g{display:grid;grid-template-columns:80px 100px 120px}"
        ".a{grid-template-areas:'hit.. .'}.b{grid-template-areas:'. hit .'}"
        ".x{grid-area:hit}</style><div class='g a'><div class=x>One</div></div><p>Between</p>"
        "<div class='g b'><div class=x>Two</div></div>",&a));
    assert(a.paint_grids==2 && a.paint_grid[0].item[0].row==1 && a.paint_grid[1].item[0].row==2);
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:80px 100px 120px'>"
        "<div style='grid-area:hit'>Read me</div></div>",&a) && !a.paint_grids);

    assert(tb_article_read(0,"<style>.g{display:grid;grid-template-columns:80px;grid-template-rows:30px 30px;"
        "height:60px;grid-template-areas:'empty' 'fixed'}</style>"
        "<div class=g><div style='grid-area:fixed'>Read me</div></div>",&a));
    assert(a.paint_grids==1 && a.paint_grid[0].height==60 && a.paint_grid[0].item[0].row==2);
    assert(tb_article_read(0,"<style>@layer old,new;"
        "@layer old{.g{grid-template-areas:'hit . .' !important}}"
        "@layer new{#target{grid-template-areas:'. hit .' !important}}"
        ".g{display:grid;grid-template-columns:80px 100px 120px}</style>"
        "<div class=g id=target><div style='grid-area:hit'>Read me</div></div>",&a));
    assert(a.paint_grids==1 && a.paint_grid[0].item[0].row==1);

    /* Distinct valid but overridden templates still occupy finite arena slots. */
    size_t length=(size_t)snprintf(html,sizeof(html),"<style>.g{display:grid;grid-template-columns:80px 100px 120px;");
    for(unsigned i=0;i<33;++i)
        length+=(size_t)snprintf(html+length,sizeof(html)-length,"grid-template-areas:'item%u . .';",i);
    snprintf(html+length,sizeof(html)-length,"}</style><div class=g><div style='grid-area:item32'>Keep text</div></div>");
    assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Keep text"));
    snprintf(html,sizeof(html),"%s<div class=g>%s</div>",css,items);
    assert(tb_article_read(0,html,&a) && a.paint_grids==1 && a.paint_grid[0].item[0].row==1);
    puts("PASS Grid template areas: rectangles, dot runs, implicit lines, cascade, variables, invalid fallback and scope");
}

static void grid_responsive_areas(void)
{
    static TbArticle a;
    const char *html="<style>.g{display:grid;grid-template-areas:'h' 'a' 'b' 'c' 'f'}"
        "@media(min-width:500px){.g{grid-template-columns:20% auto;"
        "grid-template-areas:'h h' 'a b' 'c c' 'f f'}}"
        "@media(min-width:600px){.g{grid-template-columns:120px auto 120px;gap:20px;"
        "grid-template-areas:'h h h' 'a b c' 'f f f'}}</style>"
        "<div class=g><div style='grid-area:h'>Header</div>"
        "<div style='grid-area:a'>Left</div><div style='grid-area:b'>Upper<br>Lower</div>"
        "<div style='grid-area:c'>Right</div><div style='grid-area:f'>Footer</div></div>";
    const unsigned fallback_widths[]={499,500,599};
    for(unsigned i=0;i<sizeof(fallback_widths)/sizeof(*fallback_widths);++i){
        assert(tb_article_resources(0,html,&a,NULL,NULL,fallback_widths[i]));
        assert(!a.paint_grids && strstr(a.text,"Upper") && strstr(a.text,"Lower") && strstr(a.text,"Footer"));
    }
    assert(tb_article_resources(0,html,&a,NULL,NULL,600) && a.paint_grids==1);
    const TbPaintGrid *grid=a.paint_grid;
    assert(grid->n==5 && grid->rows==3 && grid->width==20 && grid->gap==20);
    assert(grid->track[0]==120 && !grid->track[1] && grid->track[2]==120);
    assert(grid->item[1].row==4 && grid->item[2].row==5 && grid->item[3].row==6);
    const TbPaintItem *center=grid->item+2;
    assert(center->end>center->begin && memchr(a.text+center->begin,'\n',center->end-center->begin));
    assert(tb_article_resources(0,html,&a,NULL,NULL,599) && !a.paint_grids && strstr(a.text,"Footer"));
    puts("PASS responsive Grid areas: breakpoint cascade, one auto track, multiline item and readable fallback");
}

static void grid_explicit_rows(void)
{
    static TbArticle a;
    const char *before="<div style='display:grid;width:400px;row-gap:8px'>"
        "<div style='grid-row:1/2'><p>First paragraph</p></div>"
        "<div style='grid-row:6/7'>Last paragraph</div>";
    char html[1024];
    snprintf(html,sizeof(html),"%s<div style='--row:5/4;grid-row:var(--row);margin:7px 0 9px;padding:4px'>"
        "Middle link<br>Second line</div><div>Auto row</div></div>",before);
    assert(tb_article_read(0,html,&a) && a.paint_grids==1);
    const TbPaintGrid *p=a.paint_grid;
    assert(p->mode==TB_PAINT_GRID_SINGLE && p->n==4 && p->rows==6 && p->gap==8);
    assert(p->item[0].row==1 && p->item[1].row==6 && p->item[2].row==4 && p->item[3].row==2);
    assert(p->item[2].zero==7 && p->item[2].margin_bottom==9 && p->item[2].height==0x0404);
    assert(strstr(a.text,"Last paragraph")<strstr(a.text,"Middle link"));
    const char *reject[]={"1/2","2/4","8/9","span 2/5","-2/-1"};
    for(unsigned i=0;i<sizeof(reject)/sizeof(*reject);++i){
        snprintf(html,sizeof(html),"%s<div style='grid-row:%s'>Readable fallback</div></div>",before,reject[i]);
        assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Readable fallback"));
    }
    assert(tb_article_read(0,"<div style='display:grid'><div><p>Ordinary Grid text</p></div></div>",&a));
    assert(!a.paint_grids && strstr(a.text,"Ordinary Grid text"));
    puts("PASS single-column Grid: six rows, explicit reservation, bare auto placement, margins, collisions and fallback");
}

static void grid_fixed_auto_fill(void)
{
    static TbArticle a;
    char html[1024];
    const char *start="<style>.g{display:grid;--cols:repeat(auto-fill,100px);"
        "grid-template-columns:var(--cols);gap:7px 10px}</style><div class=g>"
        "<div style='grid-column:1/3'>First</div>"
        "<div style='grid-column:span 2 / 5'>Second</div>";
    snprintf(html,sizeof(html),"%s<div style='grid-area:3 / 1 / 4 / 5'>Full width</div></div>",start);
    assert(tb_article_read(0,html,&a) && a.paint_grids==1 && !a.pairs);
    const TbPaintGrid *p=a.paint_grid;
    assert(p->mode==TB_PAINT_GRID_REPEAT && p->track[0]==100 && p->width==10 && p->gap==7 && p->n==3);
    assert((p->item[0].row&3u)==0 && tb_repeat_item_lines(p->item)==(1u|(3u<<7)) &&
        tb_repeat_item_lines(p->item+1)==((TB_REPEAT_LINE_SPAN+1u)|(5u<<7)));
    assert((p->item[2].row&3u)==3 && tb_repeat_item_lines(p->item+2)==(1u|(5u<<7)));
    const char *bad[]={"grid-row:1/3","grid-column:3/34","grid-column:5 / span 7","grid-column: named / 3"};
    for(unsigned i=0;i<sizeof(bad)/sizeof(*bad);++i){
        snprintf(html,sizeof(html),"%s<div style='%s'>Readable text</div></div>",start,bad[i]);
        assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Readable text"));
    }
    assert(tb_article_read(0,"<div style='display:grid;--tracks:repeat(auto-fit,100px);grid-template-columns:var(--tracks)'>"
        "<div style='grid-column:3/span 2'>Spanning text</div><div>Readable text</div></div>",&a));
    assert(a.paint_grids==1 && !a.pairs && a.paint_grid[0].mode==TB_PAINT_GRID_REPEAT);
    assert(a.paint_grid[0].track[0]==100 && a.paint_grid[0].track[1] && tb_repeat_item_lines(a.paint_grid[0].item)==(3u|((TB_REPEAT_LINE_SPAN+1u)<<7)));
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:repeat(auto-fit,100px)'>"
        "<div style='grid-row:1/3'>Readable text</div></div>",&a) && !a.paint_grids && !a.pairs);
    static const char empty[]="<style>.g{display:grid;width:300px;column-gap:10px;"
        "grid-template-columns:repeat(auto-fit,50px);margin:7px 0 11px}.g div{height:50px;background:#008000}</style>";
    snprintf(html,sizeof(html),"%s<div class=g><div style='grid-column:3'></div><div style='grid-column:5'></div></div>",empty);
    assert(tb_article_read(0,html,&a) && !a.len && !a.bands && a.paint_grids==1);
    p=a.paint_grid;
    assert(p->at==p->end && p->n==2 && p->marks==(7|(11<<8)));
    assert(p->item[0].height==50 && p->item[0].margin_bottom && tb_repeat_item_lines(p->item)==3 && tb_repeat_item_lines(p->item+1)==5);
    snprintf(html,sizeof(html),"%s<div class=g><div>Readable text</div></div>",empty);
    assert(tb_article_read(0,html,&a) && !a.paint_grids && strstr(a.text,"Readable text"));
    static const char elastic[]="<style>.g{display:grid;width:432px;column-gap:10px;--size:80px;"
        "grid-template-columns:repeat(auto-fit,minmax(var(--size),1fr))}.tile{height:50px;background:#008000}</style>";
    snprintf(html,sizeof(html),"%s<div class=g><div class=tile style='grid-column:4'></div>"
        "<div class=tile style='grid-column:2'></div></div>",elastic);
    assert(tb_article_read(0,html,&a) && !a.len && !a.bands && !a.pairs && a.paint_grids==1);
    p=a.paint_grid;
    assert(p->mode==TB_PAINT_GRID_REPEAT && p->n==2 && p->track[0]==80 &&
        p->track[1]==(TB_PAINT_REPEAT_FIT|TB_PAINT_REPEAT_FLEX) && p->width==10);
    assert(tb_repeat_item_lines(p->item)==4 && tb_repeat_item_lines(p->item+1)==2 && p->item[0].height==50);
    snprintf(html,sizeof(html),"%s<div class=g><div>Alpha</div><div>Bravo</div></div>",elastic);
    assert(tb_article_read(0,html,&a) && !a.paint_grids && a.pairs==1 && strstr(a.text,"Alpha"));
    const char *implicit="<style>.g{display:grid;grid-template-columns:repeat(auto-fit,50px);"
        "--auto:30px;grid-auto-columns:var(--auto)}.g div{height:40px;background:green}</style>"
        "<div class=g><div style='grid-column:-7'></div><div style='grid-column:2 / -2'></div></div>";
    assert(tb_article_read(0,implicit,&a) && !a.len && !a.pairs && a.paint_grids==1);
    p=a.paint_grid;
    assert(p->track[2]==30 && tb_repeat_item_lines(p->item)==TB_REPEAT_LINE_NEGATIVE+6u);
    assert(tb_repeat_item_lines(p->item+1)==(2u|((TB_REPEAT_LINE_NEGATIVE+1u)<<7)));
    assert(tb_article_read(0,"<div style='display:grid;grid-template-columns:repeat(auto-fit,50px);grid-auto-columns:30%'>"
        "<div>Readable text</div></div>",&a) && !a.paint_grids && !a.pairs && strstr(a.text,"Readable text"));
    puts("PASS fixed and elastic repeat Grid: signed lines, implicit widths, spans, fixed-height paint and readable fallback");
}

static void grid_positioned_paint(void)
{
    static TbArticle article;
    const char *style="<style>.g{display:grid;position:relative;width:300px;"
        "grid-template-columns:repeat(auto-fit,50px)}.item{height:50px}"
        ".fill{position:absolute;--zero:0;inset:var(--zero);background:green}</style>";
    char html[768];
    snprintf(html,sizeof(html),"%s<div class=g><div class=item style='grid-column:3'>"
        "<div class=fill style='grid-column:3/4'></div></div></div>",style);
    assert(tb_article_read(0,html,&article) && !article.len && !article.pairs && article.paint_grids==1);
    const TbPaintGrid *grid=article.paint_grid;
    assert(grid->n==2 && (grid->track[1]&TB_PAINT_REPEAT_POSITIONED));
    assert(grid->item[0].margin_bottom==TB_REPEAT_PAINT_HEIGHT);
    assert(grid->item[1].margin_bottom==TB_REPEAT_PAINT_OVERLAY && grid->item[1].surface);
    assert(tb_repeat_item_lines(grid->item+1)==(3u|(4u<<7)));
    const char *rejected[]={"position:fixed","inset:0 1px","inset-inline-end:2px;inset:0","top:2px;inset:0","grid-row:2","z-index:-1"};
    for(unsigned i=0;i<sizeof(rejected)/sizeof(*rejected);++i){
        snprintf(html,sizeof(html),"%s<div class=g><div class=item><div class=fill style='%s'></div></div></div>"
            "<p>Readable after grid</p>",style,rejected[i]);
        assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Readable after grid"));
    }
    snprintf(html,sizeof(html),"%s<div class=g><div class=item style='position:relative'>"
        "<div class=fill></div></div></div><p>Readable after grid</p>",style);
    assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Readable after grid"));
    snprintf(html,sizeof(html),"%s<div class=g><div class=fill></div><div class=item style='position:relative'></div></div>"
        "<p>Readable after grid</p>",style);
    assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Readable after grid"));
    snprintf(html,sizeof(html),"%s<div class=g><div class=item><div class=fill>Readable overlay text</div></div></div>",style);
    assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Readable overlay text"));
    puts("PASS repeat Grid positioning: proper containing block, all-zero inset and readable fallback");
}

static void grid_vertical_repeat(void)
{
    static TbArticle article;
    char html[768];
    const char *style="<style>.g{display:grid;position:relative;width:70px;height:300px;"
        "row-gap:10px;grid-template-columns:50px;--rows:repeat(auto-fit,50px);grid-template-rows:var(--rows)}"
        ".fill{position:absolute;inset:0;background:green}</style>";
    snprintf(html,sizeof(html),"%s<div class=g><div style='grid-row:3;background:red'>"
        "<div class=fill style='grid-row:3/4'></div></div><div style='grid-row:-2'></div></div>",style);
    assert(tb_article_read(0,html,&article) && !article.len && !article.pairs && article.paint_grids==1);
    const TbPaintGrid *grid=article.paint_grid;
    assert(grid->mode==TB_PAINT_GRID_REPEAT_ROWS && grid->n==3 && grid->gap==10 && grid->height==300);
    assert(grid->width==50 && grid->track[0]==50 && grid->track[1]==(TB_PAINT_REPEAT_FIT|TB_PAINT_REPEAT_POSITIONED));
    assert(!grid->item[0].margin_bottom && grid->item[1].margin_bottom==TB_REPEAT_PAINT_OVERLAY);
    assert(article.surface[grid->item[1].surface-1].parent!=grid->item[0].surface);
    assert(tb_repeat_item_lines(grid->item+1)==(3u|(4u<<7)));
    const char *rejected[]={"position:fixed","inset:0 1px","grid-column:2","z-index:-1"};
    for(unsigned i=0;i<sizeof(rejected)/sizeof(*rejected);++i){
        snprintf(html,sizeof(html),"%s<div class=g><div><div class=fill style='%s'></div></div></div>"
            "<p>Readable after grid</p>",style,rejected[i]);
        assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Readable after grid"));
    }
    snprintf(html,sizeof(html),"%s<div class=g><div>Readable grid text</div></div>",style);
    assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Readable grid text"));
    const char *modes[]={"auto-fit","auto-fill"};
    for(unsigned i=0;i<2;++i){
        snprintf(html,sizeof(html),"%s<div class=g style='--rows:repeat(%s,minmax(40px, 1fr));"
            "margin:12px 0 17px'><div style='background:green'></div></div>",style,modes[i]);
        assert(tb_article_read(0,html,&article) && !article.len && article.paint_grids==1);
        assert(grid->mode==TB_PAINT_GRID_REPEAT_ROWS && grid->track[0]==40 && grid->n==1);
        assert(grid->track[1]==(TB_PAINT_REPEAT_POSITIONED|TB_PAINT_REPEAT_FLEX|(i?0:TB_PAINT_REPEAT_FIT)));
        assert(grid->marks==(12u|(17u<<8)));
    }
    snprintf(html,sizeof(html),"%s<div class=g style='--rows:repeat(auto-fit,minmax(40px,2fr))'>"
        "<div>Readable unsupported tracks</div></div>",style);
    assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Readable unsupported tracks"));
    puts("PASS repeat Grid rows: fixed and flexible templates, margins, signed lines and readable fallback");
}

static void grid_spans(void)
{
    const char *css="<style>.g{display:grid;grid-template-columns:80px 100px 120px;gap:7px 11px;--far:span 2}</style>";
    const char *cases[][4]={
        {"grid-area:1/1/2/3","grid-row:1/3;grid-column:3","",""},
        {"grid-row:1;grid-column:span 2/3","grid-row-end:var(--far);grid-row-start:1;grid-column:3","",""},
        {"grid-column:span 2/span 3","grid-row:3/span 2;grid-column:3","",""},
        {"grid-column:span 2","grid-row:span 2/3;grid-column:3","grid-area:2/2",""},
        {"grid-column:span 2","grid-row:3/1;grid-column:3","",""},
    };
    char html[960];
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        snprintf(html,sizeof(html),"%s<div class=g><div style='%s'>Alpha</div><div style='%s'>Beta</div>"
            "<div style='%s'>Gamma</div><div style='%s'>Delta</div></div>",css,cases[i][0],cases[i][1],cases[i][2],cases[i][3]);
        assert(tb_article_read(0,html,&a) && !strcmp(a.text,"Alpha\r\nBeta\r\nGamma\r\nDelta\r\n"));
        if(i==2){assert(!a.paint_grids);continue;}
        const TbPaintItem *p=a.paint_grid[0].item;
        assert(a.paint_grids==1 && a.paint_grid[0].n==4);
        assert(p[0].row==1 && p[0].zero==1 && p[1].row==3 && p[1].zero==4);
        assert(p[2].row==(i==3?5:4) && p[3].row==(i==3?4:5));
    }
    snprintf(html,sizeof(html),"%s<div class=g><div>First</div><div style='grid-row:span 3;grid-column:span 2'>Tall</div>"
        "<div>Last</div></div>",css);
    assert(tb_article_read(0,html,&a) && a.paint_grids==1);
    assert(a.paint_grid[0].item[1].row==2 && a.paint_grid[0].item[1].zero==9 && a.paint_grid[0].item[2].row==4);
    puts("PASS natural Grid spans: numeric/keyword axes, sparse placement, reservations and bounds");
}

static void grid_axis_placement(void)
{
    static const struct { const char *style[6];unsigned slot[6]; } cases[]={
        {{"grid-column:1/span 2","grid-row:1/span 2;grid-column:3","grid-row:2;grid-column:1","grid-area:2/2"}, {1,3,4,5}},
        {{"","grid-column:3","grid-column:1","grid-row:1;grid-column:span 2","grid-area:1/1","grid-area:2/2"}, {4,6,7,2,1,5}},
        {{"","grid-row:1/span 2","grid-row:1","grid-area:2/1","grid-row-end:3"}, {1,2,3,4,6}},
        {{"grid-column:1/span 2","grid-column:2","grid-column:1"}, {1,5,7}},
        {{"grid-column:span 2","grid-column:3","grid-row:span 2;grid-column:2","grid-column:3"}, {1,3,5,6}},
        {{"grid-column:1/span 2","grid-column:1"}, {1,4}},
        {{"grid-row:1;grid-column:span 2","grid-area:1/2"}, {0}}, /* Would add an implicit column. */
        {{"grid-column:3;grid-row:span 2","grid-column:3;grid-row:span 2"}, {0}}, /* Would add a fourth row. */
        {{"grid-row:3/span 2",""}, {0}},
    };
    const char *css="<style>.g{display:grid;grid-template-columns:repeat(3,90px)}</style><div class=g>";
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        char html[1024],*end=html;
        end+=sprintf(end,"%s",css);
        unsigned n=0;
        for(;n<6 && cases[i].style[n];++n)end+=sprintf(end,"<div style='%s'>Item %u</div>",cases[i].style[n],n);
        sprintf(end,"</div><p>Kept after grid</p>");
        assert(tb_article_read(0,html,&a) && strstr(a.text,"Item 0\r\nItem 1\r\n") && strstr(a.text,"Kept after grid"));
        if(!cases[i].slot[0]){assert(!a.paint_grids);continue;}
        assert(a.paint_grids==1 && a.paint_grid[0].n==n);
        for(unsigned k=0;k<n;++k)assert(a.paint_grid[0].item[k].row==cases[i].slot[k]);
    }
    puts("PASS fixed-axis Grid: row priority, independent row cursors, same/backward columns, bounded fallback");
}

static void grid_media(void)
{
    static TbArticle article;
    const char *html = "<style>img{max-width:100%}p{margin:0 0 1em 0}"
        "@media(min-width:500px){.media{display:grid;grid-template-columns:fit-content( 200px ) 1fr;"
        "grid-template-rows:1fr auto;grid-template-areas:'picture body' 'picture foot';grid-gap:20px;margin-bottom:4em}"
        ".flip{grid-template-columns:1fr fit-content(250px);grid-template-areas:'body picture' 'foot picture'}"
        ".picture{grid-area:picture}.body{grid-area:body}.foot{grid-area:foot}}</style>"
        "<div class=media><div class=picture><img src='one.png' alt='Picture one'></div>"
        "<div class=body><p>Text beside the picture.</p></div><div class=foot>A footer.</div></div>"
        "<div class='media flip'><div class=picture><img src='two.png' alt=''></div>"
        "<div class=body><p>Text on the other side.</p></div><div class=foot></div></div>"
        "<p>Kept after grids.</p>";
    assert(tb_article_read(0,html,&article) && article.paint_grids==2 && article.count==2);
    for(unsigned i=0;i<2;++i){
        const TbPaintGrid *grid=article.paint_grid+i;
        assert(grid->mode==TB_PAINT_GRID_MEDIA && grid->rows==2 && grid->n==3 && grid->marks==i+1);
        assert(grid->track[i]==200+50*i && !grid->track[1-i] && grid->track[2]==1);
        assert(grid->gap==20 && grid->width==20 && grid->item[0].row==1+i && grid->item[0].zero==4);
        assert(grid->item[1].row==2-i && grid->item[2].row==5-i);
    }
    assert(strstr(article.text,"Kept after grids."));
    assert(tb_article_navigate(0,html,&article,NULL,NULL,480,0,0,0,NULL));
    assert(!article.paint_grids && article.count==2 && strstr(article.text,"Text beside the picture."));
}

static void grid_media_auto_items(void)
{
    static TbArticle article;
    const char *style="<style>.media{display:grid;grid-template-columns:fit-content(120px) 1fr;"
        "grid-template-areas:'photo copy' 'photo foot';gap:12px}"
        ".right{grid-template-columns:1fr fit-content(120px);grid-template-areas:'copy photo' 'foot photo'}"
        ".photo{grid-area:photo}.copy{grid-area:copy}.foot{grid-area:foot}</style>";
    const char *fixed="<div class=photo><img src='one.png' alt='Photo'></div>"
        "<div class=copy>Copy text</div><div class=foot>Footer text</div>";
    const char *extra="<div>First auto item</div><div>Second auto item</div>";
    char html[1536];
    for(unsigned flip=0;flip<2;++flip){
        /* Even source-early auto items must wait for the three named cells. */
        snprintf(html,sizeof(html),"%s<div class='media%s'>%s%s</div>",style,flip?" right":"",extra,fixed);
        assert(tb_article_read(0,html,&article) && article.paint_grids==1 && article.count==1);
        const TbPaintGrid *grid=article.paint_grid;
        assert(grid->n==5 && grid->rows==2 && grid->item[0].row==7 && grid->item[1].row==8);
        assert(grid->item[2].row==1+flip && grid->item[2].zero==4);
        assert(grid->item[3].row==2-flip && grid->item[4].row==5-flip);
    }
    snprintf(html,sizeof(html),"%s<div class=media>%s%s<div>Out of rows</div></div>",style,fixed,extra);
    assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Out of rows"));
    snprintf(html,sizeof(html),"%s<div class=media>%s<div style='grid-column:1'>Partial axis</div></div>",style,fixed);
    assert(tb_article_read(0,html,&article) && !article.paint_grids && strstr(article.text,"Partial axis"));
    puts("PASS two-column media Grid sparse placement, mirroring, capacity and partial-axis fallback");
}

static void grid_media_nested(void)
{
    static TbArticle article;
    const char *style="<style>.media{display:grid;grid-template-columns:fit-content(160px) 1fr;"
        "grid-template-rows:1fr auto;grid-template-areas:'photo copy' 'photo foot';gap:12px}"
        ".inner{grid-template-columns:fit-content(76px) 1fr}"
        ".photo{grid-area:photo}.copy{grid-area:copy}.foot{grid-area:foot}</style>";
    const char *prefix="<div class=media><a class=photo><img src='large.png' alt='Outer photo'></a>"
        "<div class=copy>Outer text</div><div class=foot></div>";
    const char *inner="<div class='media inner'><a class=photo><img src='small.png' alt='Inner photo'></a>"
        "<div class=copy>Inner text</div><div class=foot></div></div>";
    char html[2048];
    snprintf(html,sizeof(html),"%s%s%s</div><p>After nested grids</p>",style,prefix,inner);
    assert(tb_article_read(0,html,&article) && article.paint_grids==2 && article.count==2);
    const TbPaintGrid *outer=article.paint_grid,*child=outer+1;
    assert(outer->n==3 && outer->marks==1 && child->n==3 && child->marks==2);
    assert(outer->end==child->at && outer->tail_box && outer->tail_box==child->box);
    assert(article.box[child->box-1].parent==outer->box && strstr(article.text,"After nested grids"));

    snprintf(html,sizeof(html),"%s%s%s<p>Additional outer item</p></div>",style,prefix,inner);
    assert(tb_article_read(0,html,&article) && article.paint_grids==2);
    assert(outer->n==3 && outer->tail_box==child->box && child->n==4 && child->tail_peer);
    const TbPaintItem *peer=child->item+3;
    assert(peer->row==3 && peer->begin==child->item[2].end && peer->end==child->end);
    assert(strstr(article.text+peer->begin,"Additional outer item")==article.text+peer->begin);

    snprintf(html,sizeof(html),"%s%s<div><a href='next'>First item</a></div>%s</div>",style,prefix,inner);
    assert(tb_article_read(0,html,&article) && article.paint_grids==2);
    assert(outer->n==3 && outer->tail_right && child->n==4 && child->tail_peer==TB_GRID_PEER_FIRST);
    assert(outer->end==child->at && child->item[0].row==3 && child->item[0].end==child->item[1].begin);
    assert(article.mark[child->marks-1].kind==TB_ART_IMAGE);

    snprintf(html,sizeof(html),"%s%s%s<div>First peer</div><div>Second peer</div></div>",style,prefix,inner);
    assert(tb_article_read(0,html,&article) && article.paint_grids==1 && !article.paint_grid[0].tail_peer);
    assert(strstr(article.text,"First peer") && strstr(article.text,"Second peer"));
    puts("PASS nested media Grid, contiguous peer slot and extra sibling fallback");
}

static void viewport_grid(void)
{
    const struct { const char *style,*before,*inside,*after;int valid; } cases[]={
        {"", "", "", "", 1},
        {"", "", "<div hidden>Hidden item</div>", "", 1},
        {"section{height:auto}", "", "", "", 0},
        {"section{height:75%}", "", "", "", 0},
        {"section{padding-bottom:1px}", "", "", "", 0},
        {".grid{min-height:75%}", "", "", "", 0},
        {".grid{grid-template-rows:auto 1fr auto auto}", "", "", "", 0},
        {"footer{order:-1}", "", "", "", 0},
        {"footer{height:60px}", "", "", "", 0},
        {"", "Intro", "", "", 0},
        {"", "", "Anonymous", "", 0},
        {"", "", "<div>Extra item</div>", "", 0},
        {"", "", "", "After", 0},
    };
    char html[800];
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        snprintf(html,sizeof(html),"<!doctype html><style>html,body,section{height:100%%;margin:0}"
            ".grid{display:grid;min-height:var(--height,100%%);grid-template-rows:var(--rows,auto 1fr auto)}"
            "main{background:#dedede}%s</style><body><section>%s<div class=grid>"
            "<header>Top</header><main>Middle</main>%s<footer>Bottom</footer></div>%s</section></body>",
            cases[i].style,cases[i].before,cases[i].inside,cases[i].after);
        assert(tb_article_read(0,html,&a));
        assert(!!a.viewport_tail==cases[i].valid);
        if(a.viewport_tail){
            assert(!strncmp(a.text+a.viewport_tail-1,"Bottom",6) && a.viewport_surface==1);
            assert(a.bands>=2 && a.band[a.bands-1].offset==a.viewport_tail-1u);
        }
    }
    puts("PASS viewport Grid ownership, cascading height basis, child order and footer offset");
}
static void viewport_flex(void)
{
    const struct { const char *style,*inside;int valid; } cases[]={
        {"", "", 1},
        {"main{flex:var(--fill,auto);min-height:auto}", "<aside hidden>Hidden</aside>", 1},
        {"main{flex:1}", "", 1},
        {"main{flex-grow:2}footer{flex:none}header{flex-grow:initial}", "", 1},
        {"main{max-height:40px;max-height:var(--cap,none)}", "", 1},
        {"main{flex-grow:0}", "", 0},
        {"main{flex-grow:initial}", "", 0},
        {"main{flex-grow:.75}", "", 0},
        {"main{flex-grow:calc(0.5)}", "", 0},
        {"main{flex-basis:0px}", "", 0},
        {"main{max-height:var(--cap,40px)}", "", 0},
        {"main{overflow:hidden}", "", 0},
        {"header{flex-grow:1}", "", 0},
        {"footer{flex-grow:1}", "", 0},
        {"footer{order:-1}", "", 0},
        {"footer{margin-top:auto}", "", 0},
        {"section{max-height:75%}", "", 0},
        {".flex{flex-direction:column-reverse}", "", 0},
        {".flex{flex-wrap:wrap}", "", 0},
        {".flex{row-gap:8px}", "", 0},
        {"", "Anonymous", 0},
        {"", "<article>Extra</article>", 0},
    };
    char html[950];
    for(unsigned i=0;i<sizeof(cases)/sizeof(*cases);++i){
        snprintf(html,sizeof(html),"<!doctype html><style>html,body,section{height:100%%;margin:0}"
            ".flex{display:flex;flex-direction:column;min-height:100%%;align-items:stretch}"
            "main{background:#dedede;flex-grow:1}%s</style><body><section><div class=flex>"
            "<header>Top</header><main>Middle</main>%s<footer>Bottom</footer></div></section></body>",
            cases[i].style,cases[i].inside);
        assert(tb_article_read(0,html,&a));
        assert(!!a.viewport_tail==cases[i].valid);
        if(a.viewport_tail){
            assert(!strncmp(a.text+a.viewport_tail-1,"Bottom",6) && a.viewport_surface==1);
            assert(a.bands>=2 && a.band[a.bands-1].offset==a.viewport_tail-1u);
        }
    }
    puts("PASS viewport Flex growth, winning factors and height guards, natural fallback and tail offset");
}
static void column_check(const char *html,int expected_x,int expected_w,unsigned count)
{
    int x=0,w=600;assert(tb_article_read(0,html,&a));assert(a.columns==count);
    for(unsigned i=0;i<a.columns;++i)tb_css_column(a.column+i,&x,&w);
    assert(x==expected_x && w==expected_w);
}
static void mixed_columns(void)
{
    assert(tb_article_read(0,"<body><header>H</header><main style='width:400px;margin:0 auto'>"
        "<p>M</p><section style='width:50%'><em>N</em></section><div hidden>no</div>"
        "<p>R</p></main><footer>F</footer></body>",&a));
    assert(!a.band_overflow && a.bands==5 && a.boxes==2);
    const char *letters="HMNRF";const unsigned ids[]={0,1,2,1,0};
    for(unsigned j=0;j<5;++j){assert(a.text[a.band[j].offset]==letters[j]);assert(a.band[j].box==ids[j]);}
    assert(a.box[1].parent==1 && a.columns==0);
    strcpy(source,"<body>");
    for(unsigned i=0;i<300;++i)strcat(source,i&1?"<div style='width:90px'>n</div>":"<div style='width:80px'>w</div>");
    strcat(source,"<div style='display:grid;grid-template-columns:1fr 1fr'>"
        "<div>Left after the first 300 blocks</div><div>Right after the first 300 blocks</div></div></body>");
    assert(tb_article_read(0,source,&a) && !a.band_overflow && a.boxes==4 && a.bands==302);
    for(unsigned i=0;i<300;++i)assert(a.band[i].box==1+(i&1));
    assert(a.band[300].box==3 && a.band[301].box==4);
    assert(a.pairs==1 && a.pair[0].n==2 && !a.pair[0].disabled);
    strcpy(source,"<body>");for(unsigned i=0;i<TB_ART_BANDS+3;++i)strcat(source,"<div style='width:90px'>n</div><p>w</p>");
    strcat(source,"<footer>tail</footer></body>");assert(tb_article_read(0,source,&a) && a.band_overflow && strstr(a.text,"tail") && !a.columns);
    strcpy(source,"<body>");
    size_t used=strlen(source);
    for(unsigned i=0;i<TB_ART_BOXES+1u;++i)
        used+=(size_t)sprintf(source+used,"<div style='width:%upx'>entry</div>",i+10);
    strcpy(source+used,"<footer>After unique boxes</footer></body>");
    assert(tb_article_read(0,source,&a) && a.boxes==TB_ART_BOXES && a.band_overflow &&
           strstr(a.text,"After unique boxes"));
    puts("PASS mixed widths: UTF-8 offsets, box reuse, dedicated Grid items and both capacity fallbacks");
}
static void column_tests(void)
{
    column_check("<body style='width:400px'><p style='width:50%;padding:0 20px;margin:auto;box-sizing:border-box'>Box</p></body>",120,160,2);
    column_check("<body style='width:400px;box-sizing:border-box'><p style='width:50%;padding:0 20px;margin:auto'>Default child</p></body>",100,200,2);
    column_check("<body style='width:400px'><p style='max-width:50%;padding:0 5%;margin:auto;box-sizing:border-box'>Limited</p></body>",120,160,2);
    column_check("<body style='width:400px'><p style='width:auto;padding:0 20px;box-sizing:border-box'>Auto</p></body>",20,360,2);
    column_check("<body style='width:401px'><main style='margin:0 3% 0 10%;padding:0 4% 0 5%'>Body</main></body>",60,313,2);
    column_check("<body style='width:401px'><main style='margin-left:10%;padding-left:5%;margin-right:3%;padding-right:4%'>Body</main></body>",60,313,2);
    column_check("<body style='width:401px'><main style='width:100px;margin:0 auto;padding:0 10%'>Centered</main></body>",150,100,2);
    column_check("<body style='width:401px'><main style='margin:0 60%;padding:0 20%'>Fallback</main></body>",0,401,2);
    column_check("<head><style>body{margin:0 10px}.page{width:50%;max-width:240px;margin:0 auto;padding:0 8px 0 24px}</style></head>"
        "<body><main class=page><p>A</p><div style='width:32px'>B</div></main><aside hidden>X</aside></body>",188,240,2);
    column_check("<body style='margin:0 12px'><p style='width:90px'>part</p><p>Sibling</p></body>",12,576,1);
    column_check("<body><main style='width:99px'></main><div style='width:72px'>Text</div></body>",0,72,1);
    column_check("<body><p style='width:120px'>Text</p><br></body>",0,600,0);
    column_check("<body><span style='width:77px'>inline</span></body>",0,600,0);
    column_check("<head><style>main{padding-left:9px !important;margin-left:30px}</style></head><body>"
        "<main style='padding:0 2px; margin:0 auto 0 invalid; width:100px'>Text</main></body>",39,100,1);
    column_check("<body style='width:100px;margin-left:auto;margin-right:10px'>Right</body>",490,100,1);
    column_check("<body style='width:12px;padding-left:4000px'>No invalid rect</body>",0,600,1);
    column_check("<body style='width:500000000000px;padding-left:-12px;max-width:3bad'>Default</body>",0,600,0);
    column_check("<body style='width:500000000000px;padding-left:-12px;max-width:3em'>Limit</body>",0,60,1);
    puts("PASS content-box widths, percentages, max-width, shorthand cascade, shared ancestor, overflow fallback");
}
/* Compare legal offsets in the actual units consumed by the two native EDITs.
 * 0x81,0x40 is one GBK character with an ASCII-looking trail. */
static void check_breaks(const void *text,int n,int wide,const int offsets[],unsigned count,int space)
{
    assert(tb_break_prepare(text,n,wide));
    int previous=0;
    unsigned next_boundary=0;
    for(int at=0;at<n;){
        int start=at;
        unsigned glyph;
        unsigned flags=tb_break_scan(text,&at,n,wide,&previous,&glyph);
        if(flags&TB_BREAK_SCAN_BOUNDARY){
            assert(next_boundary<count && offsets[next_boundary++]==start);
        }
        assert((flags&TB_BREAK_SCAN_SPACE)!=0 ? start==space : start!=space);
        assert(!(flags&TB_BREAK_SCAN_UNCLASSIFIED));
        if(start==0)assert(at==(wide?1:2));
    }
    assert(next_boundary+1==count && offsets[next_boundary]==n);
    for(int at=0;at<=n;++at){
        int l=0,r=n;
        for(unsigned j=0;j<count;++j){int k=offsets[j];if(k<=at && k<n)l=k;if(k>at && k<r)r=k;}
        assert(tb_break_query(text,at,n,TB_BREAK_LEFT,wide)==l);
        assert(tb_break_query(text,at,n,TB_BREAK_RIGHT,wide)==r);
        assert(tb_break_query(text,at,n,TB_BREAK_DELIMITER,wide)==(at==space));
    }
}
static void reader_symbols(void)
{
    uint16_t dst[24],pair[4];
#define READ(u) tb_reader_alias_utf8(u,sizeof(u)-1,dst,24)
    assert(READ("a? 123") == 6 && dst[1]=='?' && dst[5]=='3');
    assert(READ("A\xc2\xb6" "B") == 3 && dst[0]=='A' && dst[1]>=0xe000 && dst[2]=='B');
    assert(READ("\xc2\xa9\xef\xb8\x8f\xc2\xae") == 2 && dst[0]>=0xe000 && dst[1]>=0xe000 && dst[0]!=dst[1]);
    assert(READ("\xe2\x93\x92\xe2\x80\xaf\xe2\x80\xa7\xc2\xa0") == 4);
    assert(dst[0]>=0xe000 && dst[2]>=0xe000 && dst[0]!=dst[2]);
    assert(dst[1]==TB_READER_NNBSP && dst[3]==TB_READER_NBSP);
    assert(READ("#\xef\xb8\x8f\xe2\x83\xa3#\xe2\x83\xa3") == 2 && dst[0]==dst[1] && dst[0]>=0xe000);
    assert(READ("*\xe2\x83\xa3" "1\xe2\x83\xa3") == 2 && dst[0]!=dst[1]);
    assert(READ("\xf0\x9f\x87\xba\xf0\x9f\x87\xb8\xf0\x9f\x87\xaf\xf0\x9f\x87\xb5") == 2 && dst[0]!=dst[1]);
    /* Invalid AA is grouped as two regional letters, never shifted into AU. */
    assert(READ("\xf0\x9f\x87\xa6\xf0\x9f\x87\xa6\xf0\x9f\x87\xba\xf0\x9f\x87\xb8") == 3 && dst[0]==dst[1]);
    assert(READ("\xf0\x9f\x8f\xb4\xf3\xa0\x81\xa7\xf3\xa0\x81\xa2\xf3\xa0\x81\xa5\xf3\xa0\x81\xae\xf3\xa0\x81\xa7\xf3\xa0\x81\xbf") == 1);
    assert(READ("\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x92\xbb") == 2);
    memcpy(pair,dst,2*sizeof(*dst));
    assert(READ("\xf0\x9f\x91\xa9\xf0\x9f\x92\xbb") == 2 && !memcmp(pair,dst,2*sizeof(*dst)));
    assert(READ("\xf0\x9f\x91\xa9\xe2\x80\x8d\xe2\x99\x80\xef\xb8\x8f") == 2);
    assert(READ("\xf0\x9f?x") == 4 && dst[0]=='?' && dst[1]=='?' && dst[2]=='?' && dst[3]=='x');
    assert(!tb_reader_alias_utf8("xy",2,dst,1));
    assert(READ("\xf0\x9f\xab\xbf") == 1 && dst[0]=='?');
#undef READ
    const unsigned char ansi[]={0x81,0x40,0xa6,0x9c,0x81,0x41,0x81,0x42};
    const uint16_t wide[]={0x4e02,0x202f,0x4e03,0x4e04};
    const int ao[]={0,6,8},wo[]={0,3,4};
    check_breaks(ansi,8,0,ao,3,-1);check_breaks(wide,4,1,wo,3,-1);
    puts("PASS bounded reader symbol aliases, matched sequences, malformed fallback, and non-breaking spaces");
}
static void chinese_breaks(void)
{
    const uint16_t w[]={0x4e02,0x4e2d,0x3002,0x201d,0xff08,0x6587,0xff09,' ','a','b',0xd840,0xdc00,0xff0c};
    const int wo[]={0,1,4,8,10,13};
    const unsigned char a[]={0x81,0x40,0xd6,0xd0,0xa1,0xa3,0xa1,0xb1,0xa3,0xa8,0xce,0xc4,0xa3,0xa9,' ','a','b'};
    const int ao[]={0,2,8,15,17};
    check_breaks(w,13,1,wo,6,7);check_breaks(a,17,0,ao,5,14);
    /* Different length (= paragraph slice), hard break before a user-authored
     * punctuation-only paragraph, and non-CJK fast path. */
    assert(tb_break_query(a+2,3,6,TB_BREAK_LEFT,0)==0);
    const uint16_t hard[]={0x4e2d,'\r','\n',0x3002};assert(tb_break_prepare(hard,4,1));
    assert(tb_break_query(hard,3,4,TB_BREAK_LEFT,1)==3);
    assert(!tb_break_prepare("No punctuation",14,0));
    const uint16_t english[]={'I','t',0x2019,'s'};assert(!tb_break_prepare(english,4,1));
    static unsigned char full[TB_BREAK_MAX];memset(full,'x',sizeof(full));
    full[0]=0x81;full[1]=0x40;
    full[TB_BREAK_MAX-2]=0xa1;full[TB_BREAK_MAX-1]=0xa3;
    assert(tb_break_prepare(full,TB_BREAK_MAX,0));
    assert(tb_break_query(full,TB_BREAK_MAX-1,TB_BREAK_MAX,TB_BREAK_LEFT,0)==2);
    assert(tb_break_query(full,2,TB_BREAK_MAX,TB_BREAK_RIGHT,0)==TB_BREAK_MAX);
    puts("PASS Chinese native soft-break maps: UTF-16/CP936, punctuation chains, pairs, spaces, explicit CRLF and capacity");
}
static void long_selector_keys(void)
{
    const char *html="<style>"
        ".ArchiveRepositoryOwnerLayoutContentLongName{color:green}"
        ".ArchiveRepositoryOwnerLayoutContentLongName:where([data-pick]){color:purple}"
        ".ArchiveRepositoryOwnerLayoutContentLongName[data-pick]{color:blue}"
        ".ArchiveRepositoryOwnerLayoutContentLongName:where([data-pick][data-ready]){color:orange}"
        ".ArchiveRepositoryOwnerLayoutContentLongName.OtherRepositoryIdentifierLongName"
        "#InvalidCompoundWithThreeNonattributeKeys{display:none}"
        ".OtherRepositoryIdentifierLongName#RepositoryDetailsUniqueIdentifierExpanded[data-state]{color:red}"
        ".UtilityRepositoryIconIdentifierExtended\\:hover{color:navy}"
        "p,:where([data-state],.bad){display:none}"
        "</style><p class=ArchiveRepositoryOwnerLayoutContentLongName>Long class match</p>"
        "<p class=ArchiveRepositoryOwnerLayoutContentLongNamePlus>Prefix only</p>"
        "<p class=archiveRepositoryOwnerLayoutContentLongName>Case only</p>"
        "<p class=ArchiveRepositoryOwnerLayoutContentLongName data-pick data-ready>Where specificity</p>"
        "<p class=OtherRepositoryIdentifierLongName id=RepositoryDetailsUniqueIdentifierExpanded data-state>Long composite</p>"
        "<p class=UtilityRepositoryIconIdentifierExtended:hover>Escaped colon</p>";
    assert(tb_article_read(0,html,&a));
    assert(at_color("Long class match")==0xff008000u);
    assert(at_color("Where specificity")==0xff0000ffu);
    assert(at_color("Long composite")==0xffff0000u && at_color("Escaped colon")==0xff000080u);
    assert(!at_color("Prefix only") && !at_color("Case only"));

    char key[TB_CSS_KEY_MAX+2];
    memset(key,'x',sizeof(key));
    key[TB_CSS_KEY_MAX]=0;
    size_t size=(size_t)sprintf(source,"<style>.%s,:where([data-bad],p){display:none}",key);
    for(unsigned i=0;i<TB_CSS_KEY_BYTES/TB_CSS_KEY_MAX;++i){
        (void)sprintf(key,"key%03u",i);
        key[6]='x';
        size+=(size_t)sprintf(source+size,".%s{color:green}",key);
    }
    strcpy(key,"key000");
    key[6]='x';
    size+=(size_t)sprintf(source+size,".overflow{display:none}.ok{color:red}</style>"
        "<p class=%s>Maximum key</p><p class=overflow>Capacity fallback</p><p class=ok>Remaining pool</p>",key);
    for(unsigned i=1;i<TB_CSS_KEY_BYTES/TB_CSS_KEY_MAX;++i){
        (void)sprintf(key,"key%03u",i);
        key[6]='x';
        size+=(size_t)sprintf(source+size,"<span class=%s></span>",key);
    }
    assert(size<sizeof(source) && tb_article_read(0,source,&a));
    assert(at_color("Maximum key")==0xff008000u && strstr(a.text,"Capacity fallback"));
    assert(at_color("Remaining pool")==0xffff0000u);
    assert(tb_article_read(0,"<style>.overflow{color:blue}</style><p class=overflow>Reset pool</p>",&a));
    assert(at_color("Reset pool")==0xff0000ffu);
    puts("PASS long class and ID keys, where attribute specificity, pool capacity, rollback and reset");
}

static void cascade_layers(void)
{
    assert(tb_article_read(0,
        "<style>@layer base,components;"
        "@layer components{.normal{color:green}.force{color:blue!important}"
        ".var{--tone:blue!important;color:var(--tone)}.open{color:blue}}"
        "@layer base{#normal{color:red}#force{color:green!important}"
        ".var{--tone:green!important}#plain{color:red}}"
        "</style><style>@layer components{.open{color:green}}"
        "@layer{.anonymous{color:blue}}@layer{.anonymous{color:green}}"
        "@layer Components{.sensitive{color:blue}}@layer components{.sensitive{color:red}}"
        "@layer components{.sensitive{color:red}}"
        "@media (min-width:900px){@layer responsive{"
        "@media (max-width:1100px){.media{color:green}}}}"
        "@layer base{ @layer unsupported{.skip{display:none}} }"
        "@layer foo.bar{.skip{display:none}}"
        "@layer invalid,; @layer check{.atomic{color:green}} @layer invalid{.atomic{color:blue}}"
        ".plain{color:green}.force{color:red!important}"
        "</style><p id=normal class=normal>Normal layer</p>"
        "<p id=force class=force>Important layer</p>"
        "<p class=force style='color:navy!important'>Inline important layer</p>"
        "<p id=plain class=plain>Unlayered winner</p>"
        "<p class=normal style='color:navy'>Inline normal layer</p>"
        "<p class=var>Variable priority</p><p class=open>Reopened layer</p>"
        "<p class=anonymous>Anonymous layer</p><p class=sensitive>Case-sensitive layer</p>"
        "<p class=media>Layer in media</p><p class=skip>Unsupported layer text</p>"
        "<p class=atomic>Invalid order atomic</p>",&a));
    assert(at_color("Normal layer")==0xff008000u && at_color("Important layer")==0xff008000u);
    assert(at_color("Inline important layer")==0xff000080u && at_color("Inline normal layer")==0xff000080u);
    assert(at_color("Unlayered winner")==0xff008000u && at_color("Variable priority")==0xff008000u);
    assert(at_color("Reopened layer")==0xff008000u && at_color("Anonymous layer")==0xff008000u);
    assert(at_color("Case-sensitive layer")==0xff0000ffu && at_color("Layer in media")==0xff008000u);
    assert(strstr(a.text,"Unsupported layer text") && at_color("Invalid order atomic")==0xff0000ffu);
    strcpy(source,"<style>");
    for(unsigned i=0;i<TB_CSS_LAYERS;++i)strcat(source,"@layer{.irrelevant{display:none}}");
    strcat(source,"@layer extra{.text{display:none}}.text{color:green}</style><p class=text>Capacity fallback</p>");
    assert(tb_article_read(0,source,&a) && at_color("Capacity fallback")==0xff008000u);
    assert(tb_article_read(0,"<style>@layer extra{p{color:blue}}</style><p>Layer reset</p>",&a));
    assert(at_color("Layer reset")==0xff0000ffu);
    puts("PASS author cascade layers, source registration, normal and important priority, variables, media and bounded reset");
}

/* Optional local capture. Apply the same raw-byte and single-resource limits
 * as the worker, without making the parser test depend on network access. */
static unsigned captured_bytes,captured_count;
static char captured_css[TB_CSS_BYTES+1];
static TbCssSource captured_sheet(void *ctx,const char *parent,const char *url,int anonymous,int more_external)
{
    (void)parent;
    (void)more_external;
    const char *name=strrchr(url,'/');char path[180];(void)ctx;(void)anonymous;
    if(!name || strlen(++name)>100 || strspn(name,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789._-")!=strlen(name))return (TbCssSource){0};
    snprintf(path,sizeof(path),"build/bitlxc-css/%s",name);FILE *f=fopen(path,"rb");if(!f)return (TbCssSource){0};
    fseek(f,0,SEEK_END);long size=ftell(f);rewind(f);
    if(size<=0 || (unsigned long)size>TB_CSS_RESOURCE_BYTES || (unsigned long)size>TB_CSS_BYTES-captured_bytes){fclose(f);return (TbCssSource){0};}
    char *dst=captured_css+captured_bytes;size_t n=fread(dst,1,(size_t)size,f);fclose(f);
    captured_bytes+=(unsigned)n;++captured_count;printf(" CSS %s\n",name);
    return (TbCssSource){dst,tb_css_clean(dst,dst,n),NULL};
}
static void repository_capture(void)
{
    FILE *f=fopen("build/bitlxc-repro.html","rb");if(!f)return;
    static char html[2*1024*1024+1];size_t n=fread(html,1,sizeof(html)-1,f);fclose(f);html[n]=0;
    assert(tb_article_resources(0,html,&a,captured_sheet,NULL,1024));
    unsigned imgs=0;for(unsigned k=0;k<a.count;++k)if(a.mark[k].kind==TB_ART_IMAGE){++imgs;printf(" IMG %.120s\n",a.mark[k].value);}
    printf("repository replay: sheets=%u bytes=%u pairs=%u bands=%u overflow=%d marks=%u images=%u passive=%d truncated=%d\n",captured_count,captured_bytes,a.pairs,a.bands,a.band_overflow,a.count,imgs,a.passive,a.truncated);
    for(const char *s=a.text;(s=strstr(s,"About"))!=NULL;s+=5){
        unsigned pos=(unsigned)(s-a.text),k=0;while(k+1<a.bands && a.band[k+1].offset<=pos)++k;
        printf(" About at %u, box ancestry:",pos);for(unsigned b=a.band[k].box;b;b=a.box[b-1].parent)printf(" %u",b);puts("");
    }
    for(unsigned i=0;i<a.pairs;++i){const TbFlexPair *p=a.pair+i;
        printf(" group %u: parent=%u disabled=%u wrap=%u gap=%u/%u full=%x fixed=%u items",i+1,p->parent_pair,p->disabled,p->wrap,p->gap,p->row_gap,p->full_items,p->fixed_height);
        for(unsigned j=0;j<p->n;++j){const TbColumn *b=&a.box[p->item[j]-1].value;
            printf(" %u[b=%u,g=%u,w=%u,min=%u,max=%u,child=%u,pad=%u/%u,margin=%u/%u]",p->item[j],p->flex[j].basis,p->flex[j].grow,b->width,p->flex[j].min_width,p->flex[j].max_width,p->child_width[j],b->pl,b->pr,b->ml,b->mr);}
        puts("");
    }
}
static void html_entities(void)
{
    static const char exact[]={'&','a','m','p'};
    unsigned char buf[TB_ENTITY_UTF8_MAX];unsigned n=0;
    assert(!tb_html_entity(exact,sizeof(exact),buf,&n));
    assert(!tb_html_entity("&rsquo;",6,buf,&n));
    assert(!tb_html_entity("&#xD800;",8,buf,&n));
    assert(!tb_html_entity("&#x110000;",10,buf,&n));
    assert(!tb_html_entity("&NewLine;",9,buf,&n));
    assert(tb_html_entity("&#128;",6,buf,&n)==6 && n==3 && !memcmp(buf,"\xe2\x82\xac",3));
    assert(tb_html_entity("&#xf17c/",8,buf,&n)==7 && n==3 && !memcmp(buf,"\xef\x85\xbc",3));
    assert(tb_html_entity("&#169x",6,buf,&n)==5 && n==2 && !memcmp(buf,"\xc2\xa9",2));
    assert(tb_html_entity("&#169abc",8,buf,&n)==5 && n==2 && !memcmp(buf,"\xc2\xa9",2));
    assert(!tb_html_entity("&#abc;",6,buf,&n));
    assert(tb_html_entity("&nLt;",5,buf,&n)==5 && n==6);
    assert(tb_html_entity("&CounterClockwiseContourIntegral;",33,buf,&n)==33 && n==3);
    assert(tb_article_read(0,"<p>&lsquo;don&rsquo;t&rdquo; &NotEqualTilde; &copy; &mdash; &AMP; &absent; &copy x"
        " <a href='/p?x=&plus;&amp;y=&sol;'>link</a><pre>&#x2014;</pre>",&a));
    assert(strstr(a.text,"\xe2\x80\x98" "don" "\xe2\x80\x99" "t" "\xe2\x80\x9d"
           " \xe2\x89\x82\xcc\xb8 \xc2\xa9 \xe2\x80\x94 & &absent; &copy x"));
    assert(strstr(a.text,"\xe2\x80\x94") && has_mark(0,"/p?x=+&y=/"));
    puts("PASS terminated HTML entities: punctuation, long and paired names, numeric bounds, raw unknowns, link attributes");
    assert(tb_article_read(0,"<p>Choose <label title='  POSIX &amp; friends  '> &#xf17c/&#xf179 </label> then "
        "<a href='/platform' aria-label='Open platform' title='Wrong name'>&#61818</A> end.</p>"
        "<p><label title='Not the content'>Real text &#xf17a;</label> "
        "<label title='Keep nested'><i>&#xf17a;</i></label> "
        "<label title='Raw platform'>\xef\x85\xba</label> "
        "<label title='Outside private use'>&#xf900;</label></p>"
        "<label title='Hidden icon' hidden>&#xf17a;</label>"
        "<label title='Invisible replacement' style='visibility:hidden'>&#xf17a;</label>"
        "<pre><label title='Leave code intact'>&#xf17a;</label></pre>",&a));
    assert(strstr(a.text,"Choose POSIX & friends then Open platform end."));
    assert(has_mark(TB_ART_LINK,"/platform") && at_link("Open platform"));
    assert(strstr(a.text,"Real text \xef\x85\xba") && strstr(a.text,"Raw platform") && strstr(a.text,"\xef\xa4\x80"));
    assert(!strstr(a.text,"Not the content") && !strstr(a.text,"Keep nested") && !strstr(a.text,"Hidden icon") &&
           !strstr(a.text,"Leave code intact") && !strstr(a.text,"Outside private use"));
    assert(at_flags("Invisible replacement")&TB_RUN_INVISIBLE);
    puts("PASS bounded icon labels: author text, raw and numeric glyphs, links, hidden and nested content");
}
static void static_task_checks(void)
{
    assert(tb_article_read(0,"<ul><li><input type=checkbox disabled checked>Done"
        "<li><input type=CHECKBOX disabled> <a href='/read'>Open task</a>"
        "<li><input type=checkbox checked>Editable"
        "<li><input type=radio checked disabled>Radio"
        "<li><input type=checkbox checked disabled hidden>Hidden"
        "<li><input type=checkbox checked disabled style='display:none'>CSS hidden</ul>"
        "<p>Prefix <label><input type=checkbox checked=false disabled>Boolean</label></p>",&a));
    assert(strstr(a.text,"[x] Done") && strstr(a.text,"[ ] Open task") && strstr(a.text,"Prefix [x] Boolean"));
    assert(!strstr(a.text,"[x] Editable") && !strstr(a.text,"[x] Radio") &&
           !strstr(a.text,"[x] Hidden") && !strstr(a.text,"[x] CSS hidden"));
    assert(a.count==1 && a.mark[0].kind==TB_ART_LINK && !strcmp(a.mark[0].value,"/read"));
    unsigned links=0;
    unsigned begin=(unsigned)(strstr(a.text,"Open task")-a.text);
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].link){
        ++links;assert(a.run[i].begin==begin && a.run[i].end==begin+sizeof("Open task")-1);
    }
    assert(links==1);
    puts("PASS disabled task checkboxes retain state with no control or link geometry changes");
}
static void fragment_targets(void)
{
    char decoded[TB_ART_FRAGMENT_MAX+1];
    assert(tb_article_fragment_decode("Rear%20gate",decoded) && !strcmp(decoded,"Rear gate"));
    assert(tb_article_fragment_decode("A%2bB+%3f",decoded) && !strcmp(decoded,"A+B+?"));
    assert(!tb_article_fragment_decode("zero%00name",decoded));
    assert(!tb_article_fragment_decode("literal%unescaped",decoded));
    assert(tb_article_read(0,"<a name='Rear gate'></a><p>Earlier</p><p>"
        "<a href='&#35;Rear%20gate'>Back</a><a href='#duel'>Forward</a>"
        "<a href='#hide'>Hidden</a><a href='#not-a'>Not an anchor</a></p>"
        "<a name='duel'><!-- empty --></a><i id='duel'>Preferred ID</i>"
        "<template><a name=hide>Inert</a></template><a hidden name=hide></a>"
        "<span name=not-a>Not a named anchor</span><a name=unused></a>",&a));
    assert(has_mark(TB_ART_NAMED_SECTION,"Rear gate") && has_mark(TB_ART_NAMED_SECTION,"duel"));
    assert(has_mark(TB_ART_SECTION,"duel") && has_mark(TB_ART_LINK,"#Rear%20gate"));
    assert(!has_mark(TB_ART_NAMED_SECTION,"hide") && !has_mark(TB_ART_NAMED_SECTION,"unused") &&
           !has_mark(TB_ART_NAMED_SECTION,"not-a"));
    assert(tb_article_read(0,"<p id=duel>New page</p><a name='Rear gate'></a>",&a));
    assert(!has_mark(TB_ART_SECTION,"duel") && !has_mark(TB_ART_NAMED_SECTION,"Rear gate"));
    puts("PASS local fragment demand, decoded and case-preserving targets, inert nodes and reset");
}

static int alias_fixture(void *ctx,const char *href)
{
    ++*(unsigned *)ctx;
    return !strncmp(href,"same#",5);
}
static int marked_local(const char *href)
{
    for(unsigned k=0;k<a.count;++k)
        if(a.mark[k].kind==TB_ART_LINK && !strcmp(a.mark[k].value,href))return a.mark[k].local_target;
    return 0;
}
static void same_document_fragments(void)
{
    unsigned probes=0;
    TbArticleNavigation nav={.same_doc=alias_fixture,.ctx=&probes};
    const char *source="<a href='same&num;entity'>Entity</a><a href='same&#35;Old%20name'>Named</a>"
        "<a href='same#'>Top</a><a href='same#missing'>Missing</a><a href='other#x'>External</a>"
        "<a href='same?plain=1&amp;x=2'>No fragment</a><span id=entity>Target</span>"
        "<a name='Old name'></a><p>Named target</p>";
    assert(tb_article_navigate(0,source,&a,NULL,NULL,1024,0,0,0,&nav));
    assert(marked_local("same#entity") && marked_local("same#Old%20name") && marked_local("same#"));
    assert(marked_local("same#missing") && !marked_local("other#x") && !marked_local("same?plain=1&x=2"));
    assert(has_mark(TB_ART_SECTION,"entity") && has_mark(TB_ART_NAMED_SECTION,"Old name"));
    assert(probes==9); /* no comparator visit for the nonfragment link or top prepass */
    char html[4096];unsigned n=0;
    for(unsigned i=0;i<12;++i)n+=(unsigned)sprintf(html+n,"<a href='same#alias%u'>Jump</a>",i);
    n+=(unsigned)sprintf(html+n,"<a href='#literal'>Literal jump</a><span id=literal>Literal target</span>");
    for(unsigned i=0;i<12;++i)n+=(unsigned)sprintf(html+n,"<span id=alias%u>Target</span>",i);
    assert(tb_article_navigate(0,html,&a,NULL,NULL,1024,0,0,0,&nav));
    assert(has_mark(TB_ART_SECTION,"literal") && has_mark(TB_ART_SECTION,"alias7") &&
           !has_mark(TB_ART_SECTION,"alias8"));
    assert(tb_article_navigate(0,"<a href='same#late'>Before base</a><base href='/else/'>"
        "<span id=late>Target</span><a href='same#late'>After base</a>",&a,NULL,NULL,1024,0,0,0,&nav));
    assert(!marked_local("same#late"));
    assert(tb_article_read(0,source,&a) && !marked_local("same#entity") && !has_mark(TB_ART_SECTION,"entity"));
    puts("PASS same-document alias demand, entity hashes, bounded keys, base fallback and reset");
}

static void multicol_lists(void)
{
    const char *plain="<div style='width:520px'><div><ul style='margin:0'><li>Alpha<li>Beta<li>Gamma<li>Delta</ul></div></div><p>After</p>";
    const char *columns="<style>.catalogue{columns:15em auto;column-gap:20px;font-size:16px}.catalogue ul{margin:0}</style>"
        "<div style='width:520px'><div class=catalogue><ul><li>Alpha<li>Beta<li>Gamma<li>Delta</ul></div></div><p>After</p>";
    assert(tb_article_read(0,columns,&a));
    const TbMulticol *m=a.multi;
    assert(a.multicol==1 && m->n==4 && m->width==240 && m->count==0 && m->gap==20);
    assert(m->end>m->last && a.text[m->end-1]=='\n');
    int start=0,split=0,end=0;
    for(unsigned i=0;i<a.bands;++i){
        start|=a.band[i].offset==m->first;split|=a.band[i].offset==m->cut2;end|=a.band[i].offset==m->end;
    }
    assert(start && split && end);
    char text[128];strcpy(text,a.text);
    assert(tb_article_read(0,plain,&a) && !a.multicol && !strcmp(text,a.text));
    assert(tb_article_read(0,"<style>ul{columns:3 12rem;column-width:30px!important;--lanes:2;column-count:var(--lanes);column-gap:normal}</style>"
        "<ul style='font-size:18px;column-width:31px'><li>Alpha<li hidden>Hidden<li>Beta<li>Gamma</ul>",&a));
    assert(a.multicol==1 && m->width==30 && m->count==2 && m->gap==18 && m->n==3 && !strstr(a.text,"Hidden"));
    assert(tb_article_read(0,"<style>ul{columns:3 12rem;columns:2 3}</style><ul style='gap:0'><li>Alpha<li>Beta</ul>",&a));
    assert(a.multicol==1 && m->width==192 && m->count==3 && m->gap==0);
    assert(tb_article_read(0,"<style>ul{columns:2;columns:auto}</style><ul><li>One<li>Two</ul>",&a) && !a.multicol);
    assert(tb_article_read(0,"<ul style='columns:2'><li>One<ul><li>Nested</li></ul><li>Two</ul>"
        "<div style='columns:2'><ul><li>Three<li>Four</ul>Outside</div>"
        "<ul style='columns:2'><li>Five<li style='column-span:all'>Six</ul>"
        "<ul style='height:300px;columns:2'><li>Seven<li>Eight</ul>",&a));
    assert(a.multicol==3 && !m[0].n && !m[1].n && !m[2].n && strstr(a.text,"Nested") && strstr(a.text,"Eight"));
    assert(tb_article_read(0,"<ul style='columns:2'><li>One<br>Two</li><li></li><li>Three</li></ul>", &a));
    assert(a.multicol==1 && !m->n && strstr(a.text,"Two"));
    assert(tb_article_read(0,"<ul style='columns:2'><li>One</li><li>Two<br>Three</li></ul>", &a));
    assert(a.multicol==1 && !m->n && strstr(a.text,"Three"));
    char html[18000];unsigned bytes=(unsigned)sprintf(html,"<ul style='columns:2'>");
    for(unsigned i=1;i<=306;++i)bytes+=(unsigned)sprintf(html+bytes,"<li>Label %03u",i);
    strcpy(html+bytes,"</ul><p>After catalogue</p>");
    assert(tb_article_read(0,html,&a) && a.multicol==1 && m->n==306 && a.bands<=7);
    assert(!memcmp(a.text+m->cut2+4,"Label 154",9) && !memcmp(a.text+m->cut3[0]+4,"Label 103",9));
    assert(!memcmp(a.text+m->cut3[1]+4,"Label 205",9) && strstr(a.text,"After catalogue"));
    bytes=(unsigned)sprintf(html,"<ul style='columns:2'>");
    for(unsigned i=0;i<420;++i)bytes+=(unsigned)sprintf(html+bytes,"<li>Long directory row %03u name",i);
    strcpy(html+bytes,"</ul><p>After byte budget</p><ul style='columns:2'><li>Next A<li>Next B</ul>");
    assert(tb_article_read(0,html,&a) && a.multicol==2 && !m->n && m[1].n==2 && strstr(a.text,"After byte budget"));
    tb_markdown_read("# Next source",&a);assert(!a.multicol);
    puts("PASS multicol cascade, neutral geometry, exact cuts for 306 rows, fallback, byte budget and reset");
}

static void late_arrival_fragment(void)
{
    char html[TB_ART_TEXT+2048];
    const char *open="<style>main{width:500px} main>div{width:320px} "
                     "h2{font-size:28px} .hidden{display:none}</style>"
                     "<body><section style='width:250px'>Earlier box</section><main><div><p>Opening prose ";
    size_t offset=strlen(open);
    memcpy(html,open,offset);
    memset(html+offset,'x',TB_ART_TEXT);
    offset+=TB_ART_TEXT;
    strcpy(html+offset,"</p><div class=hidden><h2 id='late chapter'>Hidden match</h2></div>"
                       "<h2 id='late chapter'>Appendix heading</h2><p>Following prose</p></div></main></body>");
    assert(tb_article_page(0,html,&a,NULL,NULL,1024,0,"late%20chapter"));
    assert(a.fragment_at==0 && !a.truncated && !strstr(a.text,"Opening prose"));
    assert(!strncmp(a.text,"Appendix heading",16) && strstr(a.text,"Following prose"));
    assert(a.bands && a.band[0].font_size==28 && a.band[0].box);
    const TbBox *box=a.box+a.band[0].box-1;
    assert(a.boxes==2 && box->value.width==321 && box->parent==1);
    assert(!a.box[0].parent && a.box[0].value.width==501);
    assert(tb_article_page(0,html,&a,NULL,NULL,1024,0,"unknown"));
    assert(a.fragment_at==-1 && a.truncated && strstr(a.text,"Opening prose"));
    strcpy(html+offset,"</p><h2 id=empty></h2></div></main></body>");
    assert(tb_article_page(0,html,&a,NULL,NULL,1024,0,"empty"));
    assert(a.fragment_at==-1 && a.truncated && strstr(a.text,"Opening prose"));
    puts("PASS late arrival, ordinary ancestor geometry, hidden duplicates, and empty-range fallback");
}

static void bounded_reading_windows(void)
{
    static char html[90000];
    const char *head="<style>main{width:580px}p{font-size:17px}.hidden{display:none}</style><main>";
    size_t used=strlen(head);
    memcpy(html,head,used);
    for(unsigned i=0;i<620;++i)
        used+=(unsigned)sprintf(html+used,"<p>Paragraph %03u. %s %s</p>",i,
            "The first half stays in the original source order.","The second half remains attached to this paragraph.");
    strcpy(html+used,"<p class=hidden>Hidden at the end</p></main>");
    TbArticleNavigation nav={.reading_windows=1};
    unsigned next=0,part=0,seen=0;
    do{
        nav.range_at=next;
        assert(tb_article_navigate(0,html,&a,NULL,NULL,1024,0,0,0,&nav));
        assert(a.range_at==next && a.len<=TB_ART_TEXT && !strstr(a.text,"Hidden at the end"));
        assert(a.bands && a.band[0].font_size==17 && a.band[0].box);
        assert(a.box[a.band[0].box-1].value.width==581);
        const char *line=a.text;
        while((line=strstr(line,"Paragraph "))!=NULL){
            char expected[180];
            snprintf(expected,sizeof(expected),"Paragraph %03u. %s %s",seen++,
                "The first half stays in the original source order.","The second half remains attached to this paragraph.");
            assert(!strncmp(line,expected,strlen(expected)));
            line+=strlen(expected);
        }
        assert(++part<6 && (!a.next_range || a.next_range>next));
        assert(!!a.next_range==!!a.truncated);
        next=a.next_range;
    }while(next);
    assert(part==3 && seen==620);
    nav.range_at=1;
    assert(!tb_article_navigate(0,html,&a,NULL,NULL,1024,0,0,0,&nav));
    puts("PASS three reading windows share complete paragraphs, author styles and exact source boundaries");
}

static void painted_reading_windows(void)
{
    static char html[80000];
    strcpy(html,"<!doctype html><style>body{display:flex;flex-direction:column;row-gap:0;background:#cde8de}"
        "header{background:#102030} main{width:620px;background:#e8edf4}"
        "article{padding-left:31px;background:#514539}</style><body>"
        "<header>Before the paper</header><main><article>");
    size_t used=strlen(html);
    for(unsigned i=0;i<340;++i)
        used+=(size_t)sprintf(html+used,"<p>Paragraph %03u. %0132u</p>",i,i);
    strcpy(html+used,"<h2 id='appendix'>Later heading</h2></article></main></body>");
    TbArticleNavigation nav={.reading_windows=1};
    assert(tb_article_navigate(0,html,&a,NULL,NULL,1024,0,0,0,&nav));
    assert(a.truncated && a.next_range && a.surfaces==4 && !a.band_overflow);
    const char *boundary=html+a.next_range;
    assert(!strncmp(boundary,"<p>Paragraph ",13) && !strstr(a.text,boundary+3));
    unsigned part=a.next_range;
    unsigned before=0;
    for(const char *p=a.text;(p=strstr(p,"Paragraph "))!=NULL;p+=10)++before;
    nav.range_at=part;
    assert(tb_article_navigate(0,html,&a,NULL,NULL,1024,0,0,0,&nav));
    for(unsigned mode=0;mode<2;++mode){
        assert(!a.truncated && !a.band_overflow && a.surfaces==3 && a.boxes==2 && a.bands);
        assert(a.surface[0].parent==0 && a.surface[0].box==0 && a.surface[0].color==0xffcde8deu);
        assert(a.surface[1].parent==1 && a.surface[1].box==(TB_SURFACE_OWN_BOX|1u) && a.surface[1].color==0xffe8edf4u);
        assert(a.surface[2].parent==2 && a.surface[2].box==(TB_SURFACE_OWN_BOX|2u) && a.surface[2].color==0xff514539u);
        assert(a.band[0].box==2 && a.band[0].surface==3);
        if(mode){assert(a.fragment_at==0 && !strstr(a.text,"Paragraph "));break;}
        assert(a.range_at==part && !strncmp(a.text,boundary+3,14));
        for(const char *p=a.text;(p=strstr(p,"Paragraph "))!=NULL;p+=10){
            unsigned number;
            assert(sscanf(p,"Paragraph %u",&number)==1 && number==before++);
        }
        assert(before==340 && strstr(a.text,"Later heading"));
        nav=(TbArticleNavigation){.arrival="appendix"};
        assert(tb_article_navigate(0,html,&a,NULL,NULL,1024,0,0,0,&nav));
    }
    puts("PASS painted reading windows and late anchor preserve the active box and matte chains");
}

static void arrival_fragment(void)
{
    const char *source="<p>Start of arrival</p><a name='page%20one'></a><p>Raw name</p>"
        "<span id='page one'>Decoded ID</span><div hidden id='missing'>Hidden</div>";
    assert(tb_article_page(0,source,&a,NULL,NULL,1024,0,"page%20one"));
    assert(a.fragment_at>=0 && !strncmp(a.text+a.fragment_at,"Raw name",8));
    assert(tb_article_page(0,source,&a,NULL,NULL,1024,0,"page%20%6Fne"));
    assert(a.fragment_at>=0 && !strncmp(a.text+a.fragment_at,"Decoded ID",10));
    assert(tb_article_page(0,source,&a,NULL,NULL,1024,0,"missing") && a.fragment_at==-1);
    assert(tb_article_page(0,"<p>Front</p><span id='caf&#233;'>Coffee</span><a name='caf&#233;'>Later</a>",
        &a,NULL,NULL,1024,0,"caf%C3%A9"));
    assert(a.fragment_at>=0 && !strncmp(a.text+a.fragment_at,"Coffee",6));
    assert(tb_article_page(0,"<p>Front</p><a name=dup>Named</a><i id=dup>Preferred ID</i><span id=dup>Repeat</span>",
        &a,NULL,NULL,1024,0,"dup"));
    assert(a.fragment_at>=0 && !strncmp(a.text+a.fragment_at,"Preferred ID",12));
    assert(tb_article_page(0,"<details><summary>Control</summary><span id=inner>Content</span></details>",
        &a,NULL,NULL,1024,1,"inner") && a.fragment_at==-1);
    assert(tb_article_page(0,"<details open><summary>Control</summary><span id=inner>Content</span></details>",
        &a,NULL,NULL,1024,1,"inner") && a.fragment_at>=0);
    assert(tb_article_read(0,source,&a) && a.fragment_at==-1);
    tb_markdown_read("# New document",&a);assert(a.fragment_at==-1);
    puts("PASS incoming raw/decoded fragments, name fallback, duplicate and hidden targets, replay reset");
}

static void content_links_reserve(void)
{
    static char html[40000];
    size_t used=(size_t)sprintf(html,"<nav>");
    for(unsigned i=0;i<72;++i)
        used+=(size_t)sprintf(html+used,"<p><a href='/n%u'>Menu %u</a></p>",i,i);
    used+=(size_t)sprintf(html+used,"</nav><div role=navigation><a href='/side'>Sidebar</a></div>"
        "<main><p><a href='/read'>Read full text</a></p><a href='#late'>Skip</a><h2 id=late>Late</h2></main>");
    assert(used<sizeof(html) && tb_article_read(0,html,&a));
    assert(has_mark(TB_ART_LINK,"/n63") && !has_mark(TB_ART_LINK,"/n64") && !has_mark(TB_ART_LINK,"/side"));
    assert(strstr(a.text,"Menu 71") && strstr(a.text,"Sidebar"));
    assert(has_mark(TB_ART_LINK,"/read") && has_mark(TB_ART_LINK,"#late") && has_mark(TB_ART_SECTION,"late"));
    unsigned count=0;
    for(unsigned i=0;i<a.count;++i)if(a.mark[i].nav_link){assert(a.mark[i].kind==TB_ART_LINK);++count;}
    assert(count==64);

    /* Unacceptable long links do not use any extra slots or bytes, and a
     * small later landmark link can still use the remaining slice. */
    memset(html,'x',sizeof(html));
    const char start[]="<div role=navigation><a href='/";
    memcpy(html,start,sizeof(start)-1);used=sizeof(start)-1;
    for(unsigned i=0;i<3;++i){
        used+=8000;
        const char *tail=i<2?"'>Long</a><a href='/":"'>Long</a><a href='/small'>Short</a></div><a href='/read'>Main</a>";
        memcpy(html+used,tail,strlen(tail));used+=strlen(tail);
    }
    html[used]=0;
    assert(used<sizeof(html) && tb_article_read(0,html,&a));
    assert(a.count==4 && a.mark[0].nav_link && a.mark[1].nav_link && a.mark[2].nav_link && !a.mark[3].nav_link);
    assert(!strcmp(a.mark[2].value,"/small") && !strcmp(a.mark[3].value,"/read"));
    assert(a.ref_used==2*8002+7+6);
    puts("PASS landmark link reserve: slots, bytes, visible fallback, section target and main links");
}

static void link_run_pressure(void)
{
    static char html[18000];
    size_t used=0;
    for(unsigned i=0;i<TB_ART_RUNS;++i){
        const char *span=i==TB_ART_RUNS-2?"<a href='/early'><b>X</b><code>Y</code></a>z":"<b>X</b>y";
        size_t bytes=strlen(span);
        memcpy(html+used,span,bytes);
        used+=bytes;
    }
    html[used]=0;
    assert(tb_article_read(0,html,&a) && a.runs==TB_ART_RUNS && !a.run_pressure);
    strcpy(html+used," <nav><a href='/guide'><b>Late</b><code> guide</code></a>z"
                     "<a href='#target'>Jump chapter</a></nav><h2 id=target>Destination</h2>");
    used=strlen(html);
    strcpy(html+used,"<style>.late-hidden{visibility:hidden}</style><span class=late-hidden>Hidden sentinel</span>");
    assert(tb_article_read(0,html,&a) && a.run_pressure && a.runs<TB_ART_RUNS);
    assert(a.run[0].flags&TB_RUN_BOLD);
    unsigned linked=0;
    for(unsigned i=1;i<a.runs;++i)assert(a.run[i-1].begin<=a.run[i].begin && a.run[i-1].end<=a.run[i].begin);
    const char *labels[]={"XY","Late guide","Jump chapter"};
    const char *hrefs[]={"/early","/guide","#target"};
    for(unsigned i=0;i<a.runs;++i){
        const TbTextRun *run=a.run+i;
        assert(!i || a.run[i-1].end<=run->begin);
        if(!run->link)continue;
        assert(linked<3 && !strcmp(a.mark[run->link-1].value,hrefs[linked]));
        const size_t bytes=strlen(labels[linked]);
        assert((size_t)(run->end-run->begin)==bytes && !memcmp(a.text+run->begin,labels[linked],bytes));
        ++linked;
    }
    assert(linked==3 && has_mark(TB_ART_SECTION,"target"));
    assert(at_flags("Hidden sentinel")&TB_RUN_INVISIBLE);
    tb_markdown_read("# Reset",&a);
    assert(!a.run_pressure);
    assert(tb_article_read(0,"<b>Bold</b>",&a) && !a.run_pressure && a.runs==1 && a.run[0].flags==TB_RUN_BOLD);
    puts("PASS full run pool retains late links, exact ranges, styled prefix and reset");
}

static void image_replacement(void)
{
    const char *html="<div style='margin-bottom:9px'><a href='/open'>"
        "<img src='/pic.svg' alt=' \tSun&nbsp; &amp;  &#x96EA;\nMap '></a></div>"
        "<img alt='No &lt;source&gt;'><p>Next paragraph</p>";
    assert(tb_article_read(0,html,&a));
    assert(a.count==2 && a.mark[0].kind==TB_ART_LINK && a.mark[1].kind==TB_ART_IMAGE);
    const TbArticleMark *m=a.mark+1;
    const char label[]="Sun & \xE9\x9B\xAA Map";
    assert(m->owner==1 && m->alt_end-m->offset==sizeof(label)-1);
    assert(!memcmp(a.text+m->offset,label,sizeof(label)-1) && !memcmp(a.text+m->alt_end,"\r\n",2));
    assert(strstr(a.text,"No <source>") && strstr(a.text,"Next paragraph"));
    unsigned linked=0;for(unsigned i=0;i<a.runs;++i)
        if(a.run[i].begin==m->offset && a.run[i].end==m->alt_end && a.run[i].link==1)++linked;
    assert(linked==1);
    char bounded[1024]="<img src='/limit' alt='";size_t n=strlen(bounded);
    memset(bounded+n,'A',511);n+=511;
    strcpy(bounded+n,"\xE9\x9B\xAA'><p>Still in the preview</p>");
    assert(tb_article_read(0,bounded,&a) && a.count==1 && !a.truncated);
    m=a.mark;
    assert(m->alt_end-m->offset==511 && !memcmp(a.text+m->alt_end,"\r\n",2));
    assert(strstr(a.text,"Still in the preview"));
    assert(tb_article_read(0,"<a href='/open'><img src='/empty.png' alt=''></a>"
        "<a href='/other'><img src='/space.png' alt=' &nbsp; '></a><img src='/plain.png' alt=''>",&a));
    assert(a.count==5 && a.mark[1].owner==1 && a.mark[3].owner==3);
    assert(a.mark[1].alt_end-a.mark[1].offset==17 && a.mark[3].alt_end-a.mark[3].offset==17);
    assert(a.mark[4].alt_end==a.mark[4].offset && !a.mark[4].owner);
    assert(a.runs==2 && a.run[0].link==1 && a.run[1].link==3);
    puts("PASS bounded image replacement, encoded whitespace, linked span and source row");
}
static void image_dimensions(void)
{
    assert(tb_article_read(0,
        "<p style='width:50px;height:50px'>"
        "<img src=a width='  80px' height=10%>"
        "<img src=b width=10% height=7 style='height:20%'>"
        "<img src=c width='20.9px' height=10% style='height:auto'>"
        "<img src=d width=55 height=9 style='width:0;height:0%'></p>"
        "<p><img src=e width=-1 height=10%>"
        "<img src=f width=99999 height='+1'>"
        "<img src=g width='10.5%' height=17 style='height:10%'></p>"
        "<p style='height:50px;box-sizing:border-box;padding:10px'>"
        "<img src=h height=50%></p>", &a));
    const unsigned widths[]={81,TB_CSS_PERCENT+10,21,1,0,0,TB_CSS_PERCENT+10,0};
    const unsigned heights[]={6,11,TB_CSS_AUTO,1,0,0,0,0};
    assert(a.count==8);
    for(unsigned i=0;i<a.count;++i){
        assert(a.mark[i].kind==TB_ART_IMAGE && a.mark[i].width==widths[i] && a.mark[i].height==heights[i]);
    }
    puts("PASS HTML image dimensions, percentage height basis, CSS precedence and bounded fallback");
}
static void image_context(void)
{
    const char *html="<nav><a href='/go'><span><img src='nav.png' alt='Go'></span></a>"
        "<img src='nav-plain.png'></nav>"
        "<table><tr><td width=25><span><img src='cell.png'></span></td>"
        "<td style='width:2rem'><img src='relative.png'></td>"
        "<td width=33><img src='wide.png'></td>"
        "<td width=5%><img src='percent.png'></td>"
        "<td width=25><table><tr><td><img src='nested.png'></td></tr></table></td></tr></table>"
        "<p><img src='body.png'></p>";
    const unsigned flags[]={TB_PICTURE_NAV_LINK,0,TB_PICTURE_NARROW_CELL,TB_PICTURE_NARROW_CELL,0,0,0,0};
    assert(tb_article_read(0,html,&a));
    unsigned n=0;
    for(unsigned i=0;i<a.count;++i)if(a.mark[i].kind==TB_ART_IMAGE){
        assert(n<sizeof(flags)/sizeof(*flags) && a.mark[i].picture_flags==flags[n]);
        ++n;
    }
    assert(n==sizeof(flags)/sizeof(*flags));
    assert(tb_article_read(0,"<p><img src='new.png'></p>",&a) && a.count==1 && !a.mark[0].picture_flags);
    puts("PASS picture fetch hints: linked nav, explicit narrow cells, nested and navigation reset");
}
static void inline_picture_boundaries(void)
{
    const char *src="<p><img src='a' alt='a' width=32 height=32> \n<a href='/target'><img src='b' alt='b' width=32 height=32></a>"
        "<br><img src='c' alt='c' width=32 height=32><br><br><img src='d' alt='d' width=32 height=32>"
        "Words<img src='e' alt='e'><img src='f' alt='f' style='display:block'><img src='g' alt='g'>"
        "<img src='hidden' style='display:none'><img src='h' alt='h'></p>";
    assert(tb_article_read(0,src,&a));
    assert(strstr(a.text,"a\r\nb\r\nc\r\n\r\nd\r\nWords\r\ne\r\nf\r\ng\r\nh\r\n"));
    unsigned n=0;
    for(unsigned i=0;i<a.count;++i)if(a.mark[i].kind==TB_ART_IMAGE){
        assert(n<8 && a.mark[i].picture_flags==(n==1?(TB_PICTURE_JOIN|TB_PICTURE_SPACE):0));
        ++n;
    }
    assert(n==8);
    puts("PASS inline picture hints and first/second explicit break ownership");
}
static void float_menus(void)
{
    static const char html[]="<!doctype html><style>.menu{list-style-type:none;padding:0;margin:0;overflow:hidden}"
        ".menu>li{float:left}.menu>li.last{float:right}.menu>li.off{display:none}"
        ".menu>li>a{display:block;padding:0 12px;background-color:#20445f;color:white}</style>"
        "<div><ul class=menu><li><a href=/a>Menu Alpha</a><li><a href=/b>Menu Beta</a>"
        "<li class=last><a href=/c>Menu Lookup</a><li class=off>Hidden</ul></div><p>After the menu</p>";
    assert(tb_article_read(0,html,&a));
    assert(a.pairs==1 && a.pair[0].menu && !a.pair[0].disabled && a.pair[0].n==3 && a.pair[0].menu_right);
    assert(!strstr(a.text,"Hidden") && strstr(a.text,"Menu Alpha\r\nMenu Beta\r\nMenu Lookup"));
    assert(a.bands>=4);
    for(unsigned i=0;i<3;++i)assert(a.band[i].box==a.pair[0].item[i]);
    assert(tb_article_read(0,"<style>ul{overflow:hidden;list-style:none}li{float:var(--side,left);float:bad-keyword}"
        "li.end{float:right}li.next{clear:both}</style><ul><li>One<li class=end>Two<li class=next>Three</ul>",&a));
    assert(a.pairs==1 && a.pair[0].disabled && strstr(a.text,"One\r\nTwo\r\nThree"));
    assert(tb_article_read(0,"<style>ul{overflow:auto hidden;list-style:none}li{float:var(--side,left);float:bad-keyword}"
        "li.end{--side:right}</style><ul><li>One<li class=end>Two</ul>",&a));
    assert(a.pairs==1 && !a.pair[0].disabled && a.pair[0].menu_right);
    assert(tb_article_read(0,"<style>ul{overflow:hidden;overflow-y:clip;list-style:none}li{float:left}</style>"
        "<ul><li>Source one<li>Source two</ul>",&a));
    assert(!a.pairs && strstr(a.text,"Source one") && strstr(a.text,"Source two"));
    assert(tb_article_read(0,"<p><a href=/go style='font-size:20px;padding:0.7ex 1.4ex'>Inset</a></p>",&a));
    assert(a.runs==1 && a.run[0].pad_left==14 && a.run[0].pad_right==14);
    char many[4600]="<style>ul{overflow:hidden;list-style:none}li{float:left}</style><ul>";
    for(unsigned i=0;i<320;++i)strcat(many,"<li>Plain");
    strcat(many,"</ul><p style='width:140px'>After the long list</p>");
    assert(tb_article_read(0,many,&a) && a.pairs==1 && a.pair[0].disabled && a.pair[0].n==TB_FLEX_ITEMS);
    assert(!a.band_overflow && a.boxes<=TB_FLEX_ITEMS+2 && strstr(a.text,"After the long list"));
    puts("PASS bounded floated menu plans, optional list ends, cascade, ex padding, long-list box budget and readable rejection");
}
static void selector_pool(void)
{
    static char html[24000];
    assert(tb_article_read(0,"<style>div > section > span > i {--unused:purple}"
        ".tree > section span > i[data-value]{color:red}"
        ".tree .start + span ~ b{color:blue}"
        ".box span+span .leaf{font-weight:bold}"
        ".wrapper b{color:green} body div p b{color:red}"
        "#ident{color:purple} .a.b[data-x][data-y][data-z] .c.d[data-x][data-y][data-z] "
        ".e.f[data-x][data-y][data-z] .g.h[data-x][data-y][data-z]{color:red}"
        ".stay, body div section span i{display:none}</style>"
        "<div class=tree><section><p><span><i data-value>Exact four</i></span></p>"
        "<span><b><i data-value>Wrong depth</i></b></span>"
        "<u class=start></u><span></span><em></em><b>Mixed four</b></section>"
        "<section><span></span><b>New parent</b></section></div>"
        "<div class=box><span></span><span><i class=leaf>Sibling descendant</i></span></div>"
        "<div class=wrapper><p><b>Class beats tags</b></p></div>"
        "<div class='a b' data-x data-y data-z><div class='c d' data-x data-y data-z>"
        "<div class='e f' data-x data-y data-z><b id=ident class='g h' data-x data-y data-z>Id beats classes</b></div></div></div>"
        "<p class=stay>Five not salvaged</p>",&a));
    assert(at_color("Exact four")==0xffff0000u && !at_color("Wrong depth"));
    assert(at_color("Mixed four")==0xff0000ffu && !at_color("New parent"));
    assert(at_flags("Sibling descendant")&TB_RUN_BOLD);
    assert(at_color("Class beats tags")==0xff008000u && at_color("Id beats classes")==0xff800080u);
    assert(strstr(a.text,"Five not salvaged"));

    strcpy(html,"<style>");size_t n=strlen(html);
    for(unsigned i=0;i<(TB_CSS_PREFIX_CAP-1)/3;++i)
        n+=(size_t)sprintf(html+n,"html body div span{color:red}");
    strcpy(html+n,".rolled[data-test], div span span{display:none}"
        ".edge+p{color:blue}.after{color:green}</style><div><span>Pool front</span></div>"
        "<div class=edge></div><p>Last prefix</p><p class='rolled after' data-test>After atomic reject</p>");
    assert(tb_article_read(0,html,&a));
    assert(at_color("Pool front")==0xffff0000u && at_color("Last prefix")==0xff0000ffu);
    assert(at_color("After atomic reject")==0xff008000u);
    assert(tb_article_read(0,"<style>.edge + p{color:red} div section span i{color:blue}</style>"
        "<div class=edge></div><hr><p>Adjacent expired</p><p>Bounded fresh</p>",&a));
    assert(!at_color("Adjacent expired") && !at_color("Bounded fresh"));
    puts("PASS four-step selector pool, specificity tuples, prefix capacity, atomic rollback and axis isolation");
}
static void block_surfaces(void)
{
    assert(tb_article_read(0,"<body><section style='background-color:#123451'>Outer text"
        "<div style='display:none;background-color:red'>Unseen</div>"
        "<div style='background-color:transparent'>Parent shows through</div>"
        "<section style='background-color:#e8cc96;padding-left:12px'>Inner text"
        "<img src='/mark.png' alt='Image replacement'></section><div>Outer again</div>"
        "</section><div>Uncolored sibling</div></body>",&a));
    assert(a.surfaces==2 && !a.band_overflow);
    assert(a.surface[0].color==0xff123451u && a.surface[0].parent==0);
    assert(a.surface[1].color==0xffe8cc96u && a.surface[1].parent==1 &&
           (a.surface[1].box&TB_SURFACE_OWN_BOX));
    assert(band_at("Outer text")->surface==1 && band_at("Parent shows through")->surface==1);
    assert(band_at("Inner text")->surface==2 && band_at("Outer again")->surface==1);
    assert(!band_at("Uncolored sibling")->surface && a.count==1 && a.mark[0].surface==2);
    unsigned n=0;
    for(unsigned i=0;i<TB_ART_SURFACES+7;++i)
        n+=(unsigned)sprintf(source+n,"<div style='background-color:#123451'>Card %u</div>",i);
    strcpy(source+n,"<p>After paint budget</p>");
    assert(tb_article_read(0,source,&a) && a.surfaces==TB_ART_SURFACES && !a.band_overflow);
    assert(band_at("Card 63")->surface==64 && !band_at("Card 64")->surface);
    assert(!band_at("After paint budget")->surface);
    assert(tb_article_read(0,"<p>New page</p>",&a) && !a.surfaces && !band_at("New page")->surface);
    puts("PASS block paint ancestry, replacement mark, 64-slot budget and navigation reset");
}
static void expect_padding(const char *word,unsigned left,unsigned right)
{
    unsigned box=band_at(word)->box;
    assert(box && a.box[box-1].value.pl==left+1 && a.box[box-1].value.pr==right+1);
}
static void computed_padding(void)
{
    assert(tb_article_read(0,"<style>:root{font-size:16px;--space:.25rem;--sides:4px 9px 6px 13px}"
        "@layer base{.mixed{padding:var(--sides);padding-left:calc(1rem + 2px)!important}}"
        ".mixed{padding-left:40px!important;padding-right:min(15px, 2rem)}"
        "</style><div class=mixed>Layered inset</div>"
        "<div style='padding:calc(var(--space) * 4)'>Computed inset</div>"
        "<div style='padding:var(--absent, 2px 7px 3px 11px)'>Fallback inset</div>"
        "<div style='padding:2px calc(16px / 2) 3px max(5px, 1rem)'>Four inset</div>"
        "<div style='padding:10px;padding:calc(3px / 0)'>Invalid literal</div>"
        "<div style='padding:10px;padding:var(--absent)'>Invalid computed</div>"
        "<div style='padding:7px;padding:1px 2px 3px 4px 5px'>Too many insets</div>"
        "<div style='padding:0 calc(10% + 2px) 0 calc(10% + 1rem)'>Containing width inset</div>",&a));
    expect_padding("Layered inset",18,15);
    expect_padding("Computed inset",16,16);
    expect_padding("Fallback inset",11,7);
    expect_padding("Four inset",16,8);
    expect_padding("Invalid literal",10,10);
    expect_padding("Invalid computed",0,0);
    expect_padding("Too many insets",7,7);
    unsigned box=band_at("Containing width inset")->box;
    assert(box);
    int x=0,width=300;
    tb_css_column(&a.box[box-1].value,&x,&width);
    assert(x==46 && width==222);
    puts("PASS computed padding shorthand, layer importance, side override and invalid values");
}
static void oklch_colors(void)
{
    assert(tb_article_read(0,"<style>:root{--fill:oklch(65% 37.5% .125turn);--hue:-100grad}"
        "@layer theme{.tone{color:oklch(.6 .12 245deg)!important}}.tone{color:red!important}"
        ".card{background-color:var(--fill);color:oklch(80% .07 var(--hue) / 100%)}"
        ".card a{border-color:OKLCH(.7 .08 120 / 1);border-width:1px}"
        "</style><p class=tone>Layered tone</p>"
        "<div class=card>Painted tone <a href='/sample'>Border tone</a></div>"
        "<div style='color:oklch(.8 .07 4.71238898rad)'>Radian tone</div>"
        "<p style='color:oklch(.65 -.12 0)'>Neutral tone</p>"
        "<p style='color:oklch(.9 .4 250)'>Clipped tone</p>"
        "<p style='color:oklch(.5 .12 45.5)'>Fractional tone</p>"
        "<p style='color:oklch(-15% 0 0)'>Black tone</p>"
        "<p style='color:oklch(150% 0 0)'>White tone</p>"
        "<p>Untinted sibling</p>",&a));
    assert(at_color("Layered tone")==0xff3786c3u && at_color("Painted tone")==0xffacbcecu);
    assert(at_color("Radian tone")==0xffacbcecu && at_color("Neutral tone")==0xff8f8f8fu);
    assert(at_color("Clipped tone")==0xff00d4ffu && at_color("Fractional tone")==0xff99491fu);
    assert(at_color("Black tone")==0xff000000u && at_color("White tone")==0xffffffffu);
    assert(a.surfaces==1 && a.surface[0].color==0xffd86d38u && !at_color("Untinted sibling"));
    const char *border=strstr(a.text,"Border tone");
    assert(border);
    unsigned at=(unsigned)(border-a.text),painted=0;
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].begin<=at && at<a.run[i].end){
        assert(a.run[i].border_color==0xff98a66du);painted=1;
    }
    assert(painted);
    assert(tb_article_read(0,"<style>.miss{background-color:var(--fill)}</style>"
        "<div class=miss>New page tone</div>"
        "<p style='color:blue;color:oklch(.6 .12 245 / .6)'>Alpha invalid</p>"
        "<p style='color:blue;color:oklch(.6 .12 245 / 0.9999999999)'>Alpha near one</p>"
        "<p style='color:blue;color:oklch(.6 .12 245px)'>Bad angle</p>"
        "<p style='color:blue;color:oklch(.6 .12 245) junk'>Bad tail</p>"
        "<p style='color:blue;color:oklch(.6 .12+245)'>Bad separator</p>"
        "<p style='color:blue;color:oklch(.6,.12,245)'>Bad comma</p>"
        "<p style='color:blue;color:oklch(.6 .12 var(--missing))'>Computed invalid tone</p>",&a));
    assert(!a.surfaces && !at_color("New page tone") && !at_color("Computed invalid tone"));
    assert(at_color("Alpha invalid")==0xff0000ffu && at_color("Alpha near one")==0xff0000ffu);
    assert(at_color("Bad angle")==0xff0000ffu && at_color("Bad tail")==0xff0000ffu);
    assert(at_color("Bad separator")==0xff0000ffu && at_color("Bad comma")==0xff0000ffu);
    puts("PASS opaque OKLCh colors, fixed reference RGB, cascade and fallback");
}
static void document_host_selector(void)
{
    assert(tb_article_read(0,"<style>@layer theme{:root,:host{--card:#8d54ff;--space:.25rem}}"
        ":host{color:red;--card:red}:host, .near{background-color:var(--card);padding:calc(var(--space) * 4)}"
        ".unknown,:host,:made-up{color:red}.off,:host(){color:blue}"
        "</style><div class=near>Painted tile</div><div class='unknown off'>Unaffected tile</div>",&a));
    assert(a.surfaces==1 && a.surface[0].color==0xff8d54ffu && !at_color("Painted tile"));
    assert(!at_color("Unaffected tile") && !band_at("Unaffected tile")->surface);
    expect_padding("Painted tile",16,16);
    puts("PASS inert document :host arms preserve supported selectors and reject malformed groups");
}
static void theme_selector_keys(void)
{
    assert(tb_article_read(0,"<style>html{--win:#123456}:where(:root),[data-theme=light]{--tone:blue;--win:red}"
        "div:where(:root){--tone:orange} :where(:root)>body .wrap{color:var(--tone)}"
        ".normal{color:var(--win)}.normal,.only\\/50{font-weight:bold}"
        ".only\\/50{color:#345612}.A\\:B{color:#159159}.a\\:b{color:orange}"
        "#\\32 5{color:#245824}.tag\\2b x  > .item{color:#741852}"
        ".tag\\00002b x + .neighbor{color:#154824}"
        ".dot\\.[title]:where([data-ok]){color:#998877}"
        ".comma\\,class{color:#445533}.brace\\{key{color:#662244}"
        ".ordinary,.never\\263a{color:red}.ordinary,.bogus:where(:future){color:red}"
        ".ordinary,.bad\\110000{color:red}.ordinary,.bad\\20 name{color:red}"
        "</style><p class=normal>Cascade win</p><div><p class=wrap>Root var</p></div>"
        "<p class='only/50'>Slash key</p><p class='A:B'>Case key</p><p id='25'>Digit id</p>"
        "<div class='tag+x'><p class=item>Hex delimiter child</p></div><p class=neighbor>Hex neighbor</p>"
        "<p class='dot.' data-ok title=valid>Dot attribute</p><p class='comma,class'>Comma key</p>"
        "<p class='brace{key'>Brace key</p><p class=ordinary>Invalid group kept inert</p>",&a));
    assert(at_color("Cascade win")==0xff123456u && (at_flags("Cascade win")&TB_RUN_BOLD));
    assert(at_color("Root var")==0xff0000ffu && at_color("Slash key")==0xff345612u);
    assert(at_color("Case key")==0xff159159u && at_color("Digit id")==0xff245824u);
    assert(at_color("Hex delimiter child")==0xff741852u && at_color("Hex neighbor")==0xff154824u);
    assert(at_color("Dot attribute")==0xff998877u && at_color("Comma key")==0xff445533u);
    assert(at_color("Brace key")==0xff662244u && !at_color("Invalid group kept inert"));
    assert(tb_article_read(0,"<html class=chosen><style>html{--x:red}:where(:root).chosen{--x:blue}"
        "p{color:var(--x)}div:root,.ordinary{font-weight:bold}.ordinary:where(:root){color:red}"
        "</style><p class=ordinary>Chosen root</p>",&a));
    assert(at_color("Chosen root")==0xff0000ffu && (at_flags("Chosen root")&TB_RUN_BOLD));
    assert(tb_article_read(0,"<style>.only\\/50{color:var(--tone,green)}</style>"
        "<p class='only/50'>Navigation reset tone</p>",&a));
    assert(at_color("Navigation reset tone")==0xff008000u);
    puts("PASS zero-specificity root theme, normalized ASCII escapes and atomic invalid groups");
}
static unsigned disclosure_for(const char *word)
{
    const char *p=strstr(a.text,word);assert(p);unsigned at=(unsigned)(p-a.text);
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].begin<=at && a.run[i].end>at && a.run[i].link){
        const TbArticleMark *m=a.mark+a.run[i].link-1;
        if(m->kind==TB_ART_DISCLOSURE)return m->owner;
    }
    return 0;
}
static void native_details(void)
{
    const char *doc="<p>Lead</p><details><p>Before label <a href='/one'>Inside link</a></p>"
        "<summary><b>Outer</b></summary>Plain inside<img src='/hidden.png'>"
        "<details><summary>Inner</summary><p>Deep prose</p></details></details>"
        "<details open=false><summary>Boolean attribute</summary><p>Visible prose</p></details>"
        "<details><div><summary>Not direct</summary></div><p>Synthetic body</p></details><p>Tail</p>";
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,0,0));
    assert(a.disclosures==4 && disclosure_for("Outer")==1 && disclosure_for("Boolean attribute")==3 && disclosure_for("Details")==4);
    assert(!strstr(a.text,"Inner") && !strstr(a.text,"Plain inside") && !strstr(a.text,"Before label") && !strstr(a.text,"Not direct"));
    assert(!has_mark(TB_ART_LINK,"/one") && !has_mark(TB_ART_IMAGE,"/hidden.png"));
    assert(strstr(a.text,"Visible prose") && strstr(a.text,"Tail"));
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,1|4|8,0));
    assert(a.disclosures==4 && disclosure_for("Inner")==2 && strstr(a.text,"Plain inside") && strstr(a.text,"Before label"));
    assert(has_mark(TB_ART_LINK,"/one") && has_mark(TB_ART_IMAGE,"/hidden.png"));
    assert(!strstr(a.text,"Deep prose") && !strstr(a.text,"Visible prose") && strstr(a.text,"Synthetic body"));
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,3,0) && strstr(a.text,"Deep prose"));
    assert(tb_article_disclosures("<style>.invisible{display:none}</style><details><p>Recover earlier</p>"
        "<summary class=invisible>Hidden label</summary><p>Recover later</p></details>",&a,NULL,NULL,1024,0,0));
    assert(!a.disclosures && !strstr(a.text,"Hidden label") && strstr(a.text,"Recover earlier") && strstr(a.text,"Recover later"));
    assert(tb_article_disclosures("<details hidden><summary>Secret label</summary>Private words</details>"
        "<details><summary>Public label</summary>Public words</details>",&a,NULL,NULL,1024,0,0));
    assert(a.disclosures==2 && disclosure_for("Public label")==2 && !strstr(a.text,"Private words"));
    strcpy(source,"<body>");
    for(unsigned i=0;i<TB_ART_DISCLOSURES;++i)strcat(source,"<details><summary>Label</summary>Closed body</details>");
    strcat(source,"<details><summary>Over budget</summary>Readable overflow</details></body>");
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,0,0));
    assert(a.disclosures==TB_ART_DISCLOSURES && !strstr(a.text,"Closed body") && strstr(a.text,"Readable overflow"));
    puts("PASS native disclosure order, Boolean open, inert assets and readable fallback");
}
static void responsive_search_disclosure(void)
{
    const char *css="<style>#entry,.unrelated{display:none}"
        "@media(min-width:1200px){#entry{display:flex}#tool{display:none}}</style>";
    const char *button="<div><button id=tool type=button aria-label='Open &amp; search' "
        "aria-controls=entry aria-expanded=false><svg><circle/></svg></button></div>";
    const char *panel="<div><div id=entry><form action=/find><input type=search name=q "
        "placeholder='Find a package'></form></div></div>";
    snprintf(source,sizeof(source),"%s<details><summary>Earlier details</summary>Earlier body</details>"
             "<header>%s%s</header><details><summary>Later details</summary>Later body</details>"
             "<p class=unrelated>Unrelated hidden text</p>",css,button,panel);
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,0,0));
    assert(a.disclosures==3 && disclosure_for("Open & search")==2 && disclosure_for("Later details")==3);
    assert(!strstr(a.text,"Find a package") && !strstr(a.text,"Unrelated hidden text"));
    uint32_t changed,touched;
    assert(tb_article_toggle(&a,2,&changed,&touched) && changed==2 && touched==2);
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,changed,touched));
    assert(strstr(a.text,"Find a package") && !strstr(a.text,"Unrelated hidden text") && has_mark(TB_ART_SEARCH,"0/find"));
    assert(disclosure_for("Earlier details")==1 && disclosure_for("Later details")==3);
    assert(tb_article_toggle(&a,2,&changed,&touched) && !changed && touched==2);
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,changed,touched) && !strstr(a.text,"Find a package"));
    assert(tb_article_disclosures(source,&a,NULL,NULL,1280,0,0));
    assert(strstr(a.text,"Find a package") && !strstr(a.text,"Open & search"));
    assert(tb_article_resources(0,source,&a,NULL,NULL,1024));
    assert(!strstr(a.text,"Open & search") && !strstr(a.text,"Find a package"));

    snprintf(source,sizeof(source),"%s<header>%s%s</header><div hidden id='&#101;ntry'>Duplicate</div><p>End</p>",css,button,panel);
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,1,1));
    assert(!a.disclosures && !strstr(a.text,"Open & search") && !strstr(a.text,"Find a package"));
    snprintf(source,sizeof(source),"%s<header>%s</header><header>%s</header><p>End</p>",css,button,panel);
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,1,1));
    assert(!disclosure_for("Open & search") && !strstr(a.text,"Find a package"));
    snprintf(source,sizeof(source),"%s<header>%s<div hidden>%s</div></header><p>End</p>",css,button,panel);
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,1,1));
    assert(!disclosure_for("Open & search") && !strstr(a.text,"Find a package"));
    snprintf(source,sizeof(source),"<header>%s%s</header><p>End</p>",button,panel);
    assert(tb_article_disclosures(source,&a,NULL,NULL,1024,1,1));
    assert(!disclosure_for("Open & search") && strstr(a.text,"Find a package"));
    puts("PASS responsive search toggle, stable details slots, wide layout and unrelated hidden content");
}
static void disclosure_open_css(void)
{
    const char *doc="<style>"
        ".value,.empty,.inside,.sibling,.unrelated{display:none}"
        "#panel[open=false] .value{display:block} #panel[open=''] .empty{display:block}"
        "#panel[open][data-mode=kept] > .inside{display:block}"
        "#panel[open] + .sibling{display:block}"
        "#witness[open=literal] + .unrelated{display:block}</style>"
        "<details id=panel data-mode=kept OPEN=false open=duplicate><summary>Label</summary>"
        "<p class=value>Authored value</p><p class=empty>Empty value</p><p class=inside>Nested effect</p></details>"
        "<p class=sibling>Sibling effect</p><div id=witness open=literal>Ordinary element</div>"
        "<p class=unrelated>Unrelated markup stays literal</p>";
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,0,0));
    assert(strstr(a.text,"Authored value") && !strstr(a.text,"Empty value") && strstr(a.text,"Nested effect"));
    assert(strstr(a.text,"Sibling effect") && strstr(a.text,"Unrelated markup stays literal"));
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,1,1));
    assert(!strstr(a.text,"Authored value") && !strstr(a.text,"Empty value") && !strstr(a.text,"Nested effect"));
    assert(!strstr(a.text,"Sibling effect") && strstr(a.text,"Unrelated markup stays literal"));
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,0,1));
    assert(!strstr(a.text,"Authored value") && strstr(a.text,"Empty value") && strstr(a.text,"Nested effect"));
    assert(strstr(a.text,"Sibling effect") && strstr(a.text,"Unrelated markup stays literal"));
    puts("PASS live disclosure open CSS: authored, removed, canonical empty, adjacent and descendants");
}
static void disclosure_names(void)
{
    const char *doc="<style>.only{display:none}details[open]+.only{display:block}</style>"
        "<div><details name=pick open><summary>First item</summary>First body</details>"
        "<p class=only>First style</p></div>"
        "<template><details name=pick open><summary>Ignorable</summary></details></template>"
        "<div><details name=pic&#107; open=false><summary>Second item</summary>Second body</details>"
        "<p class=only>Second style</p></div>"
        "<details name=Pick open><summary>Case group</summary>Different case</details>"
        "<details name='' open><summary>No group</summary>Unrelated body</details>";
    uint32_t changed,touched;
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,0,0));
    assert(a.disclosures==4 && a.disclosure_open==13 && a.disclosure_changed==2 && a.disclosure_touched==2);
    assert(strstr(a.text,"First body") && strstr(a.text,"First style") && !strstr(a.text,"Second body") && !strstr(a.text,"Second style"));
    assert(a.disclosure_group[0] && a.disclosure_group[0]==a.disclosure_group[1] && a.disclosure_group[0]!=a.disclosure_group[2]);
    assert(!a.disclosure_group[3] && !tb_article_toggle(&a,5,&changed,&touched));
    assert(tb_article_toggle(&a,2,&changed,&touched) && changed==1 && touched==3);
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,changed,touched));
    assert(a.disclosure_open==14 && !strstr(a.text,"First body") && !strstr(a.text,"First style"));
    assert(strstr(a.text,"Second body") && strstr(a.text,"Second style") && strstr(a.text,"Different case") && strstr(a.text,"Unrelated body"));
    assert(tb_article_toggle(&a,2,&changed,&touched) && changed==3 && touched==3);
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,changed,touched));
    assert(a.disclosure_open==12 && !strstr(a.text,"First body") && !strstr(a.text,"Second body"));
    assert(tb_article_toggle(&a,1,&changed,&touched) && changed==2 && touched==3);
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,changed,touched));
    assert(a.disclosure_open==13 && strstr(a.text,"First body") && !strstr(a.text,"Second body"));
    puts("PASS named disclosure: parser order, entity keys, case, CSS, replacement and none open");
}
static void disclosure_group_limits(void)
{
    char key[65],doc[4096];
    memset(key,'a',64);key[64]=0;
    int n=snprintf(doc,sizeof(doc),
        "<div hidden><details name='%.*s' open><summary>Hidden winner</summary></details></div>"
        "<details name='%.*s' open><summary>Visible peer</summary>Visible body</details>"
        "<details name='%s' open><summary>Oversize first</summary>First large name</details>"
        "<details name='%s' open><summary>Oversize second</summary>Second large name</details>",63,key,63,key,key,key);
    assert(n>0 && (size_t)n<sizeof(doc));
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,0,0));
    assert(a.disclosures==4 && a.disclosure_open==13 && !strstr(a.text,"Visible body"));
    assert(a.disclosure_group[0] && a.disclosure_group[0]==a.disclosure_group[1]);
    assert(!a.disclosure_group[2] && !a.disclosure_group[3]);
    assert(strstr(a.text,"First large name") && strstr(a.text,"Second large name"));
    uint32_t changed,touched;
    assert(tb_article_toggle(&a,2,&changed,&touched) && tb_article_disclosures(doc,&a,NULL,NULL,1024,changed,touched));
    assert(a.disclosure_open==14 && strstr(a.text,"Visible body") && !strstr(a.text,"Hidden winner"));
    doc[0]=0;
    for(unsigned i=0;i<TB_ART_DISCLOSURES;++i){
        char panel[100];
        n=snprintf(panel,sizeof(panel),"<details name=g%u open><summary>Group %u</summary></details>",i,i);
        assert(n>0 && (size_t)n<sizeof(panel));strcat(doc,panel);
    }
    strcat(doc,"<details name=g0 open><summary>Overflow</summary>Readable overflow</details>");
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,0,0));
    assert(a.disclosures==32 && a.disclosure_open==UINT32_MAX && a.disclosure_group[31]==32);
    assert(strstr(a.text,"Readable overflow") && tb_article_toggle(&a,32,&changed,&touched));
    assert(changed==UINT32_C(0x80000000) && touched==changed);
    puts("PASS disclosure group limits, hidden peer, length and the 32nd bit");
}
static void disclosure_open_pseudo(void)
{
    const char *doc="<style>.marker,.raw,.malformed,.specific{display:none}"
        "dialog:open + .marker,details:OPEN + .marker,select:open + .marker{display:block}"
        ":open[data-kept=yes] ~ .raw{display:block}"
        ":open-more + .malformed,:open() + .malformed{display:block}"
        "details.group + p.specific{display:none} :open + p.specific{display:block}"
        "div:open + .marker{display:block}</style>"
        "<details name=grp class=group data-kept=yes open=false><summary>First label</summary>First body</details>"
        "<p class=marker>First marker</p><p class=malformed>Malformed matched</p><p class=raw>Attribute marker</p>"
        "<details name=grp class=group open><summary>Second label</summary>Second body</details>"
        "<p class=marker>Second marker</p><div open>Not a disclosure</div><p class=marker>False marker</p>"
        "<details class=group open><summary>Other label</summary>Other body</details><p class=specific>Wrong weight</p>";
    uint32_t changed,touched;
    assert(tb_article_disclosures(doc,&a,NULL,NULL,1024,0,0));
    assert(strstr(a.text,"First marker") && strstr(a.text,"Attribute marker") && !strstr(a.text,"Second marker"));
    assert(!strstr(a.text,"Malformed matched") && !strstr(a.text,"False marker") && !strstr(a.text,"Wrong weight"));
    assert(tb_article_toggle(&a,2,&changed,&touched) && tb_article_disclosures(doc,&a,NULL,NULL,1024,changed,touched));
    assert(!strstr(a.text,"First marker") && !strstr(a.text,"Attribute marker") && strstr(a.text,"Second marker"));
    assert(tb_article_toggle(&a,2,&changed,&touched) && tb_article_disclosures(doc,&a,NULL,NULL,1024,changed,touched));
    assert(!strstr(a.text,"First marker") && !strstr(a.text,"Second marker"));
    assert(tb_article_toggle(&a,1,&changed,&touched) && tb_article_disclosures(doc,&a,NULL,NULL,1024,changed,touched));
    assert(strstr(a.text,"First marker") && strstr(a.text,"Attribute marker"));
    tb_markdown_read("No disclosures on this page",&a);
    assert(!a.disclosures && !a.disclosure_open && !a.disclosure_changed && !a.disclosure_touched);
    puts("PASS :open on native details, specificity, attribute and sibling composition, and Markdown reset");
}
int main(void)
{
    native_details();
    responsive_search_disclosure();
    disclosure_open_pseudo();
    disclosure_names();
    disclosure_group_limits();
    disclosure_open_css();
    block_surfaces();
    computed_padding();
    author_tab_sizes();
    oklch_colors();
    document_host_selector();
    theme_selector_keys();
    font_relative_dimensions();
    selector_pool();
    float_menus();
    image_replacement();image_dimensions();
    image_context();
    inline_picture_boundaries();
    fragment_targets();
    same_document_fragments();
    multicol_lists();
    arrival_fragment();
    late_arrival_fragment();
    bounded_reading_windows();
    painted_reading_windows();
    content_links_reserve();
    link_run_pressure();
    static_task_checks();
    html_entities();
    assert(tb_article_read(0,"<body><table><thead><tr style='font-size:8px'><th>Name</th></tr></thead></table><a role='button' href='/go'>Act</a> <a href='/file'>File</a></body>",&a));
    assert(a.table_rows==1 && a.table_row[0].font==16);
    unsigned buttons=0,plain_links=0;
    for(unsigned i=0;i<a.runs;++i)if(a.run[i].link){
        if(a.run[i].flags&TB_RUN_BUTTON){++buttons;assert(a.run[i].pad_left && a.run[i].pad_right);}
        else ++plain_links;
    }
    assert(buttons==1 && plain_links==1);
    cascade_layers();
    attribute_css();
    long_selector_keys();
    sibling_css();
    document_structure();
    closed_navigation();
    flex_bases();
    flex_empty_clear();
    long_preview_keeps_rail();
    flex_constraints();
    flex_wrapped_full_row();flex_flow_wrap();grid_fixed_paint();grid_area_cells();grid_line_cascade();grid_named_lines();grid_template_areas();grid_responsive_areas();grid_explicit_rows();grid_fixed_auto_fill();grid_positioned_paint();grid_vertical_repeat();grid_spans();grid_axis_placement();
    flex_three_columns();
    grid_tracks();reader_select_limits();reader_text_fields();reader_search_limits();natural_image_modes();image_positions();image_track();grid_media();grid_media_auto_items();grid_media_nested();viewport_grid();viewport_flex();
    {
        static TbArticle ref;
        assert(tb_article_read(0,"<body><table><thead><tr><th>A</th><th>B</th></tr></thead><tbody><tr><td>C</td><td>D</td></tr><tr><td>E</td><td>F</td></tr></tbody></table></body>",&ref));
        assert(tb_article_read(0,"<body><table><thead><tr><th>A<th>B<tbody><tr><td>C<td>D<tr><td>E<td>F</table></body>",&a));
        assert(a.table_rows==3 && a.table_rows==ref.table_rows && !strcmp(a.text,ref.text));
        assert(!memcmp(a.table_row,ref.table_row,a.table_rows*sizeof(*a.table_row)));
        assert(a.runs==ref.runs && !memcmp(a.run,ref.run,a.runs*sizeof(*a.run)));
    }
    assert(tb_article_read(0,"<body><table style='width:420px;font-size:16px'><tr><th colspan='3'>Title<tr><td colspan='2'>Left<td>Right</table>"
        "<table><tr><td rowspan='0'>Vertical<td>Note</table>"
        "<table><tr><td><table><tr><td><table><tr><td>Nested</table></table><td>Outer</table>"
        "<table><tr><td colspan='99'>Wide<td>End</table><table><tr><td colspan='0'>Zero<td>Ordinary</table></body>",&a));
    assert(a.table_rows==6 && a.table_row[0].box && a.table_row[0].font==16);
    assert(a.table_row[0].group==a.table_row[1].group && a.table_row[0].box==a.table_row[1].box);
    assert(a.table_row[0].header && a.table_row[0].cells==1 && tb_table_span(a.table_row+0,0)==3);
    assert(a.table_row[1].cells==2 && tb_table_span(a.table_row+1,0)==2 && tb_table_span(a.table_row+1,1)==1);
    assert(!a.table_row[2].unsupported && a.table_row[3].unsupported && a.table_row[4].unsupported);
    assert(a.table_vspans==1 && a.table_vspan[0].key==2*TB_TABLE_COLS && a.table_vspan[0].height==0);
    assert((a.table_row[2].flags&(TB_ROW_SECTION|TB_ROW_VSPAN))==(TB_ROW_SECTION|TB_ROW_VSPAN));
    assert(!a.table_row[5].unsupported && tb_table_span(a.table_row+5,0)==1 && strstr(a.text,"Nested"));
    assert(tb_article_read(0,"<table><tr><td rowspan='2'>First<td>Short<tr><td>Next"
        "<tbody><tr><td rowspan='256'>Clipped<td>Same<tbody><tr><td>New<td rowspan='257'>Over</table>",&a));
    assert(a.table_rows==4 && a.table_vspans==2 && !a.table_row[2].unsupported && a.table_row[3].unsupported);
    assert(a.table_vspan[0].height==2 && a.table_vspan[1].height==256 && a.table_vspan[1].key==2*TB_TABLE_COLS);
    assert(a.table_row[0].flags==3 && a.table_row[1].flags==0 && a.table_row[2].flags==3 && a.table_row[3].flags==3);
    char vertical_budget[4096]="<table>";
    for(unsigned i=0;i<TB_TABLE_VSPANS+1;++i)strcat(vertical_budget,"<tr><td rowspan='2'>A<td>B");
    strcat(vertical_budget,"</table>");
    assert(tb_article_read(0,vertical_budget,&a) && a.table_vspans==TB_TABLE_VSPANS);
    assert(!a.table_row[TB_TABLE_VSPANS-1].unsupported && a.table_row[TB_TABLE_VSPANS].unsupported);
    assert(tb_article_read(0,"<style>@media(min-width:501px){.compact{display:none}}"
        "@media(max-width:500px){.wide{display:none}}</style><body><table>"
        "<tr style='font-size:14px'><td class='compact' colspan='2'>Hidden<td class='wide'>"
        "<div style='width:40px;font-size:32px'><div><a href='/doc'>dir/main.c</a></div></div><div></div>"
        "<td><div>&nbsp;</div><td style='display:block'><div>Ready</div>"
        "<tr><td><div>First block</div><div>Second block</div><td>Elsewhere"
        "</table><table><tr><td>A<td>Last<br></table>"
        "<table><tr><td><pre>A\nB</pre><td>Note</table></body>",&a));
    assert(a.table_rows==4 && a.table_row[0].cells==3 && tb_table_span(a.table_row+0,0)==1);
    assert(!a.table_row[0].unsupported && !strstr(a.text,"Hidden"));
    const char *cells="dir/main.c \t   \t Ready";
    assert(a.table_row[0].end-a.table_row[0].begin==(int)strlen(cells));
    assert(!memcmp(a.text+a.table_row[0].begin,cells,strlen(cells)));
    assert(a.runs && a.run[0].link && a.run[0].begin==a.table_row[0].begin && a.run[0].end==a.run[0].begin+10);
    for(unsigned i=0;i<a.bands;++i)
        assert(a.band[i].offset<=a.table_row[0].begin || a.band[i].offset>=a.table_row[0].end);
    assert(strstr(a.text,"First block\r\nSecond block \t Elsewhere"));
    assert(a.table_row[2].unsupported && a.table_row[3].unsupported);
    assert(tb_article_read(0,"<p>Caption</p><table style='width:490px;font-size:16px'>"
        "<tr><td></td><td><a href='/reference'>Module</a></td><td>Description</td></tr>"
        "<tr style='font-size:18px'><td></td><td></td><td>Later cell</td></tr></table><p>After</p>",&a));
    assert(a.table_rows==2 && a.table_row[0].cells==3 && a.table_row[1].font==18);
    unsigned row_bands=0;
    for(unsigned i=0;i<a.bands;++i){
        unsigned at=a.band[i].offset;
        assert(!at || a.text[at-1]=='\n');
        for(unsigned r=0;r<2;++r)
            if(at==a.table_row[r].begin){
                assert(a.band[i].box==a.table_row[r].box && a.band[i].font_size==a.table_row[r].font);
                ++row_bands;
            }
    }
    assert(row_bands==2 && !memcmp(a.text+a.table_row[0].begin," \t Module",9));
    assert(tb_article_read(0,"<style>thead,tr{padding:var(--pad,16px)}tbody{padding:5px 0}</style>"
        "<table style='width:420px;padding-left:8px'><thead><tr><th>Name</th><th>Title</th></tr></thead>"
        "<tbody><tr><td>File</td><td>Details</td></tr></tbody></table>",&a));
    assert(a.table_rows==2 && a.table_row[0].box && a.table_row[0].box==a.table_row[1].box);
    assert(a.box[a.table_row[0].box-1].value.pl==9 && !a.pad_paints);
    static char budget_table[32000];
    const char *row_html="<tr><td></td><td>Item</td><td>Description</td></tr>";
    unsigned at=(unsigned)sprintf(budget_table,"<h1>Start</h1><table style='width:490px'>");
    for(unsigned i=0;i<TB_TABLE_ROWS;++i){
        memcpy(budget_table+at,row_html,strlen(row_html));at+=(unsigned)strlen(row_html);
    }
    const char *tail_html="</table><p>Final marker</p>";
    strcpy(budget_table+at,tail_html);
    assert(tb_article_read(0,budget_table,&a) && a.table_rows==TB_TABLE_ROWS && !a.table_row[0].unsupported);
    strcpy(budget_table+at,row_html);strcpy(budget_table+at+strlen(row_html),tail_html);
    assert(tb_article_read(0,budget_table,&a) && a.table_rows==TB_TABLE_ROWS && !a.table_row[0].unsupported);
    assert(a.long_table.group==1 && a.long_table.rows==257 && a.long_table.cols==3 && !a.long_table.bad);
    assert(!memcmp(a.text+a.long_table.end-11,"Description",11));
    assert(strstr(a.text,"Final marker"));
    strcpy(budget_table+at,"<tr><td></td><td colspan='2'>Meaningful span</td></tr>");
    strcat(budget_table,tail_html);
    assert(tb_article_read(0,budget_table,&a) && a.long_table.bad && strstr(a.text,"Meaningful span"));
    strcpy(budget_table+at,"<tr><td><img src='data.png' alt='Meaningful image'></td><td>Item</td><td>Note</td></tr>");
    strcat(budget_table,tail_html);
    assert(tb_article_read(0,budget_table,&a) && a.long_table.bad && a.count==1 && strstr(a.text,"Meaningful image"));
    strcpy(budget_table+at,"<tr><td><img src='control.png' style='display:none' alt='Control'></td><td>Item</td><td>Note</td></tr>");
    strcat(budget_table,tail_html);
    assert(tb_article_read(0,budget_table,&a) && !a.long_table.bad && !a.count && !strstr(a.text,"Control"));
    for(unsigned i=TB_TABLE_ROWS;i<TB_LONG_TABLE_ROWS;++i){
        memcpy(budget_table+at,row_html,strlen(row_html));at+=(unsigned)strlen(row_html);
    }
    strcpy(budget_table+at,tail_html);
    assert(tb_article_read(0,budget_table,&a) && !a.long_table.bad && a.long_table.rows==TB_LONG_TABLE_ROWS);
    strcpy(budget_table+at,row_html);strcpy(budget_table+at+strlen(row_html),tail_html);
    assert(tb_article_read(0,budget_table,&a) && a.long_table.bad && a.long_table.rows==TB_LONG_TABLE_ROWS);
    assert(strstr(a.text,"Final marker"));
    for(unsigned i=0;i<a.bands;++i)
        assert(!a.band[i].offset || a.text[a.band[i].offset-1]=='\n');
    puts("PASS table row boundary before separators and exact row quota");
    tb_markdown_read("| A | B |\n| --- | --- |\n| C | D |\n",&a);
    assert(a.table_rows==2 && a.bands==1 && a.band[0].font_size==TB_READER_FONT_SIZE && !a.long_table.group);
    assert(tb_article_read(0,"<table><tr><td>name?<td><div>\xc2\xa0</div><td>&#160;</table><p>A\xc2\xa0" "B &nbsp; C &#xA0; D</p>",&a));
    assert(strstr(a.text,"name? \t   \t ") && strstr(a.text,"A B") && !strstr(a.text,"\xc2\xa0"));
    chinese_breaks();
    reader_symbols();author_css();visual_clipping();document_selector_filter();custom_properties();demand_variables();math_layout_sizes();responsive_media();typography();relative_typography();block_margin_reset();ancestors();column_tests();mixed_columns();
    char pad[12];memset(pad,'x',sizeof(pad));
    for(unsigned off=0;off<4;++off)for(unsigned n=0;n<=8;++n){assert(tb_article_ascii(pad+off,n));
        for(unsigned k=0;k<n;++k){pad[off+k]=(char)0x80;assert(!tb_article_ascii(pad+off,n));pad[off+k]='x';}}
    assert(tb_article_read(0,"<body><header>Menu</header><nav><a href='/a'>One</a> <a href='/b'>Two</a></nav><main><h2>Head</h2><dl><dt>Term<dd><p>Meaning <code>id</code></p><dt>Next</dl><ol><li>A<li>B</ol><pre>x  y\n z</pre><footer>Foot</footer></main></body>",&a));
    assert(strstr(a.text,"Menu\r\nOne Two\r\n\r\nHead") && strstr(a.text,"Term\r\n    Meaning id") && strstr(a.text,"  1. A\r\n  2. B") && strstr(a.text,"x  y\r\n z") && strstr(a.text,"Foot"));
    unsigned char roles[TB_ART_TEXT]={0};
    for(unsigned k=0;k<a.runs;++k)for(unsigned j=a.run[k].begin;j<a.run[k].end;++j)roles[j]=(unsigned char)(a.run[k].flags|(a.run[k].link?4:0));
    assert(roles[strstr(a.text,"Head")-a.text]==TB_RUN_BOLD && roles[strstr(a.text,"Next")-a.text]==TB_RUN_BOLD && roles[strstr(a.text,"Meaning")-a.text]==0 && roles[strstr(a.text,"id")-a.text]==TB_RUN_CODE && roles[strstr(a.text,"Two")-a.text]==4);
    assert(tb_article_read(0,"<body><br><br>a  b<br><br>c</body>",&a) && !strcmp(a.text,"\r\n\r\na b\r\n\r\nc"));
    strcpy(source,"<body>");memset(source+6,'z',TB_ART_TEXT-1);strcpy(source+6+TB_ART_TEXT-1,"\xe4\xb8\xad</body>");
    assert(tb_article_read(0,source,&a) && a.truncated && a.len==TB_ART_TEXT-1);
    strcpy(source,"<body>");memset(source+6,'z',TB_ART_TEXT);
    strcpy(source+6+TB_ART_TEXT,"tail<blockquote style='font-size:32px'>Outside the preview</blockquote></body>");
    assert(tb_article_read(0,source,&a) && a.truncated && a.len==TB_ART_TEXT);
    assert(a.bands==1 && a.band[0].offset==0 && !strstr(a.text,"Outside the preview"));
    strcpy(source,"<body><p>");memset(source+9,'z',TB_ART_TEXT);
    strcpy(source+9+TB_ART_TEXT,"</p><blockquote style='font-size:32px'>Boundary quote</blockquote></body>");
    assert(tb_article_read(0,source,&a) && a.truncated && a.len==TB_ART_TEXT && a.bands==1);
    strcpy(source,"<pre>");memset(source+5,'z',TB_ART_TEXT-3);
    strcpy(source+5+TB_ART_TEXT-3,"\n</pre><span style='font-size:32px'>\xe9\x9b\xaa</span>");
    assert(tb_article_read(0,source,&a) && a.truncated && a.len==TB_ART_TEXT-1 && a.bands==1);
    assert(tb_article_read(0,"<body>A <a href='next?a=1&amp;b=2'>B</a></body>",&a));
    assert(a.runs==1 && a.run[0].begin==2 && a.run[0].end==3 && has_mark(TB_ART_LINK,"next?a=1&b=2"));
    unsigned blog=tb_article_profile("WWW.RUANYIFENG.COM","/blog/2026/11/unseen.html");
    assert(blog && !tb_article_profile("www.ruanyifeng.com.example","/blog/fixture") && !tb_article_profile("ruanyifeng.com","/other"));
    assert(tb_article_read(blog,"<nav>MENU</nav><h1 id='page-title'>One</h1><div id='main-content'><p>A   B</p><pre>  x\n    &lt;x&gt;</pre><ul><li>C</li></ul><img src='x.png'><div id='comments'>junk</div></div>",&a));
    assert(!strstr(a.text,"MENU") && !strstr(a.text,"junk") && strstr(a.text,"One\r\n\r\nA B"));
    assert(strstr(a.text,"  x\r\n    <x>") && strstr(a.text,"  - C") && has_mark(TB_ART_IMAGE,"x.png"));
    assert(tb_article_read(blog,"<div class='entry-content'><h2 id='two'>Different</h2><a href='next.html'>Next</a></div>",&a));
    assert(has_mark(TB_ART_SECTION,"two") && has_mark(TB_ART_LINK,"next.html"));
    assert(!tb_article_read(blog,"<p>Unknown template</p>",&a));
    assert(tb_article_read(0,"<!-- <article>bad</article> --><ARTICLE>OK<script>var s='<img src=x>';</script><base href='/a'></ARTICLE>",&a) && !a.passive && !a.count);
    assert(tb_article_read(0,"<article>literal <",&a) && !strcmp(a.text,"literal <"));
    strcpy(source,"<article>");
    for(unsigned i=0;i<TB_ART_MARKS+1;++i) strcat(source,"<a href='x'>x</a>");
    strcat(source,"<h2 id='late'>Heading</h2><img src='late.png'></article>");
    assert(tb_article_read(0,source,&a) && has_mark(TB_ART_SECTION,"late") && has_mark(TB_ART_IMAGE,"late.png"));
    strcpy(source,"<article>");memset(source+9,'z',32000);strcpy(source+32009,"</article>");
    assert(tb_article_read(0,source,&a) && a.truncated && a.len<=TB_ART_TEXT);
    snapshot("build/site-mdn-ws.html","developer.mozilla.org","/zh-CN/docs/Web/API/WebSocket","WebSocket","binaryType");
    snapshot("build/site-mdn-es.html","developer.mozilla.org","/zh-CN/docs/Web/API/EventSource","EventSource","readyState");
    snapshot("build/site-wiki-98.html","zh.wikipedia.org","/wiki/Windows_98","Windows 98","Intel 80486");
    TbHome h;char url[TB_ADDRESS_LIMIT+1];
    const char *sample="<body><nav><a href='/news'><span>News</span></a></nav><img src='/small'><img class=logo src='/color' width=90><form action='/find'><input name=lang type=hidden value='a&amp;b'><input name=q type=search><input type=submit value=Find></form></body>";
    assert(tb_home_read(sample,&h) && h.count==1 && !strcmp(h.link[0].label,"News") && !strcmp(h.logo,"/color") && h.logo_width==90);
    assert(tb_home_query(&h,"https://example.test/find?old=1","a +&",0,url) && !strcmp(url,"https://example.test/find?lang=a%26b&q=a+%2B%26"));
    assert(!tb_home_query(&h,"https://example.test",source,0,url));
    const char *choices="<body><a href='/'>Home</a><img src=logo.png><form action=search>"
        "<select name=s><option value=d selected>Documentation<option selected value='c&amp;d'>Change Log</select>"
        "<input name=q><button type=submit>Go</button></form></body>";
    assert(tb_home_read(choices,&h) && h.options==2 && h.selected==1 && h.choice==0 && h.query==1);
    assert(!strcmp(h.option[1].label,"Change Log") && !strcmp(h.option[1].value,"c&d"));
    assert(tb_home_query(&h,"https://example.test/search","two words",1,url));
    assert(!strcmp(url,"https://example.test/search?s=c%26d&q=two+words"));
    assert(!tb_home_query(&h,"https://example.test/search","abc",2,url));
    assert(!tb_home_read("<body><a href='/'>Home</a><img src=logo.png><form><input name=q>"
                         "<select multiple name=s><option value=d>Both</select></form></body>",&h));
    assert(!tb_home_read("<body><a href='/'>Home</a><img src=logo.png><form><input name=q>"
                         "<select name=s><option value=d disabled>Disabled</select></form></body>",&h));
    assert(!tb_home_read("<body><a href='/'>X</a><img src=x><form method=post><input name=q></form></body>",&h));
    assert(!tb_home_read("<body><img src=x><a href='/'>X</a><form><input name=q><input name=p type=password></form></body>",&h));
    assert(!tb_home_read("<body><img src=x><a href='/'>X</a><form><input name=q><input type=submit formaction='else'></form></body>",&h));
    FILE *b=fopen("build/site-baidu-http.html","rb");
    if(b) {static char page[1048577];size_t count=fread(page,1,sizeof(page),b);fclose(b);assert(count<sizeof(page));page[count]=0;
        int ok=tb_home_read(page,&h);printf("home read=%d fields=%u count=%u action=%s logo=%s\n",ok,h.fields,h.count,h.action,h.logo);assert(ok && !strcmp(h.action,"/s") && !strcmp(h.field[h.query].name,"wd") && strstr(h.logo,"PCtm"));
        assert(tb_home_query(&h,"http://www.baidu.com/s","x",0,url));printf("Baidu snapshot: %u links, %u fields, %u px, URL %u bytes\n",h.count,h.fields,h.logo_width,(unsigned)strlen(url));}
    repository_capture();puts("PASS search landing and article profiles"); return 0;
}
