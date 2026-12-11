#include "package.h"
#include "../demo/reading_font.h"
#include <windows.h>
#include <stdio.h>
#include <string.h>
/* Wrapper in the transport archive, compiled with its mbedTLS configuration. */
int tb_asset_sha256(const unsigned char *data,size_t length,unsigned char digest[32]);

enum { SPRITES=64, WORDS=4096, LINKS=64, ROWS=16384, CACHE_SLOTS=32, ASSET_MAX=65535 };
typedef struct { unsigned short x,y,right,bottom; char ref[256]; } Link;
typedef struct { const unsigned char *position; size_t left; } Input;
/* One published scene and one worker-owned candidate. A failed transfer
 * never modifies the layout, link targets or pixels currently on screen. */
typedef struct {
    TbFolioScene scene;
    FolioSprite sprites[SPRITES];
    FolioWord words[WORDS];
    char base[TB_ADDRESS_LIMIT+1];
    Link links[LINKS];
    unsigned link_count;
    uint32_t rows[ROWS], offsets[SPRITES+1];
    unsigned char raster[TB_WEB_CAP], hashes[SPRITES][32];
} PageBank;
static PageBank banks[2];
static unsigned active;
static TbWebPage asset;
static unsigned char cache_keys[CACHE_SLOTS][32], occupied[CACHE_SLOTS];
static char cache_dir[MAX_PATH-12];
static unsigned victim;
/* Keep a small working set even when the temporary directory is read-only. */
static struct {
    unsigned char key[32], bytes[ASSET_MAX];
    unsigned length;
} recent[8];
static unsigned next_recent;
static void remember(const unsigned char key[32])
{
    unsigned i=next_recent++ % 8;
    memcpy(recent[i].key,key,32);
    memcpy(recent[i].bytes,asset.body,asset.length);
    recent[i].length=asset.length;
}

static const unsigned char *take(Input *in,size_t length)
{
    const unsigned char *p=in->position;
    if (length>in->left) return NULL;
    in->position+=length; in->left-=length;
    return p;
}
static unsigned short u16(const unsigned char *p) { return (unsigned short)(p[0]+256u*p[1]); }
static int reject(TbWebPage *p,const char *reason)
{
    lstrcpynA(p->error,reason,sizeof(p->error)); return 0;
}
static void filename(char *out,unsigned slot) { sprintf(out,"%s\\%02u.cache",cache_dir,slot); }
static void init_cache(void)
{
    unsigned i;
    char path[MAX_PATH];
    DWORD length;
    if (cache_dir[0]) return;
    length=GetTempPathA(sizeof(path),path);
    if (!length || length+32>=sizeof(path)) return;
    strcat(path,"TimeBridge-Pages-v1");
    if (!CreateDirectoryA(path,NULL) && GetLastError()!=ERROR_ALREADY_EXISTS) return;
    strcpy(cache_dir,path);
    for (i=0;i<CACHE_SLOTS;++i) {
        FILE *f;
        filename(path,i); f=fopen(path,"rb");
        if (f) { occupied[i]=fread(cache_keys[i],1,32,f)==32; fclose(f); }
    }
}
static int verified(const unsigned char key[32])
{
    unsigned char actual[32];
    return asset.length<=ASSET_MAX && !tb_asset_sha256((unsigned char *)asset.body,asset.length,actual) && !memcmp(actual,key,32);
}
static int cached(const unsigned char key[32])
{
    unsigned i;
    for (i=0;i<8;++i) {
        if (recent[i].length && !memcmp(recent[i].key,key,32)) {
            asset.length=recent[i].length;
            memcpy(asset.body,recent[i].bytes,asset.length);
            return 1;
        }
    }
    for (i=0;i<CACHE_SLOTS;++i) if (occupied[i] && !memcmp(cache_keys[i],key,32)) {
        char path[MAX_PATH]; FILE *f;
        filename(path,i); f=fopen(path,"rb");
        if (f) {
            if (!fseek(f,32,SEEK_SET)) {
                asset.length=(unsigned)fread(asset.body,1,ASSET_MAX+1u,f);
                if (!ferror(f) && verified(key)) { fclose(f); remember(key); return 1; }
            }
            fclose(f);
        }
        occupied[i]=0;
    }
    return 0;
}
static void store(const unsigned char key[32])
{
    unsigned i; char path[MAX_PATH]; FILE *f; int complete;
    if (!cache_dir[0]) return;
    for (i=0;i<CACHE_SLOTS && occupied[i];++i) {}
    if (i==CACHE_SLOTS) i=victim++ % CACHE_SLOTS;
    filename(path,i); f=fopen(path,"wb"); if (!f) return;
    occupied[i]=0;
    complete=fwrite(key,1,32,f)==32 && fwrite(asset.body,1,asset.length,f)==asset.length;
    if (!fclose(f) && complete) { memcpy(cache_keys[i],key,32); occupied[i]=1; }
}
static int fetch_asset(TbWebPage *p,const unsigned char *key,int (*cancel)(void *),void *ctx)
{
    static const char hex[]="0123456789abcdef";
    char ref[72]="res/"; unsigned i;
    for (i=0;i<32;++i) { ref[4+2*i]=hex[key[i]>>4]; ref[5+2*i]=hex[key[i]&15]; }
    strcpy(ref+68,".b");
    if (!tb_web_resolve(p->url,ref,asset.url)) return reject(p,"Asset URL too long");
    if (!tb_web_asset(&asset,cancel,ctx)) return reject(p,asset.error);
    if (!verified(key)) return reject(p,"Page asset checksum mismatch");
    return 1;
}
static int valid_row(const unsigned char *p,const unsigned char *end,unsigned width)
{
    while (p<end) {
        unsigned cmd=*p++, n=cmd&63, bytes;
        if (!cmd) return 1;
        if (!n || cmd>=192 || n>width) return 0;
        width-=n; bytes=cmd<64?0:cmd<128?1:n;
        if ((size_t)(end-p)<bytes) return 0;
        p+=bytes;
    }
    return 0;
}
static int install_sprite(PageBank *out,FolioSprite *s,unsigned *raster_used,unsigned *row_count)
{
    const unsigned char *base=(unsigned char *)asset.body;
    unsigned header=8u+2u*s->h, y, bytes;
    if (asset.length<header || memcmp(base,s->role==3?"TBC1":"TBM1",4) || u16(base+4)!=s->w || u16(base+6)!=s->h) return 0;
    bytes=asset.length-header;
    if (bytes>sizeof(out->raster)-*raster_used || s->h>ROWS-*row_count) return 0;
    s->row=(uint16_t)*row_count;
    for (y=0;y<s->h;++y) {
        unsigned offset=u16(base+8+2*y);
        if (offset>=bytes) return 0;
        if (s->role==3) {
            if (4u*s->w>bytes-offset) return 0;
        } else if (!valid_row(base+header+offset,base+asset.length,s->w)) return 0;
        out->rows[(*row_count)++]=*raster_used+offset;
    }
    memcpy(out->raster+*raster_used,base+header,bytes); *raster_used+=bytes;
    return 1;
}
static void columns(PageBank *out,int left,int right)
{
    if (out->scene.left>left) out->scene.left=left;
    if (out->scene.right<right) out->scene.right=right;
}
int tb_package_load(TbWebPage *p,int (*cancel)(void *),void *context,TbAssetProgress progress)
{
    PageBank *out=&banks[1-active];
    const PageBank *old=&banks[active];
    Input in={(unsigned char *)p->body,p->length};
    const unsigned char *h=take(&in,14), *b;
    int i;
    unsigned raster_used=0,row_count=0;
    if (!h || (memcmp(h,"TBP1",4) && memcmp(h,"TBP2",4)) || u16(h+4)!=1024) return reject(p,"Unsupported page package");
    out->scene=(TbFolioScene){u16(h+6),1024,0,u16(h+8),u16(h+10),out->sprites,out->words,out->rows,out->raster};
    out->link_count=u16(h+12);
    if (out->scene.height<648 || out->scene.height>32767 || out->scene.sprite_count>SPRITES || out->scene.word_count>WORDS || out->link_count>LINKS)
        return reject(p,"Page layout exceeds limits");
    for (i=0;i<out->scene.sprite_count;++i) {
        FolioSprite *s=&out->sprites[i];
        if (!(b=take(&in,41))) return reject(p,"Incomplete sprite record");
        *s=(FolioSprite){u16(b),u16(b+2),u16(b+4),u16(b+6),0,b[8]};
        if (!s->w || !s->h || s->x+s->w>1024 || s->y+s->h>out->scene.height || s->role>(h[3]=='2'?3:2)) return reject(p,"Invalid sprite geometry");
        memcpy(out->hashes[i],b+9,32); columns(out,s->x,s->x+s->w);
    }
    for (i=0;i<out->scene.word_count;++i) {
        FolioWord *w=&out->words[i]; unsigned width=0,j,n;
        if (!(b=take(&in,6))) return reject(p,"Incomplete word");
        w->x=u16(b); w->y=u16(b+2); w->role=b[4]; n=b[5];
        if (!n || !(b=take(&in,n+1)) || b[n]) return reject(p,"Invalid word length");
        w->text=(const char *)b;
        for (j=0;j<n;++j) {
            if (b[j]<33 || b[j]>126) return reject(p,"Unsupported glyph");
            width+=(unsigned)tb_reading_advance(b[j]);
        }
        if (w->role>=3 || w->x+width>1024 || w->y+TB_READING_GLYPH_H>out->scene.height || (i && w->y<out->words[i-1].y)) return reject(p,"Invalid word geometry");
        columns(out,w->x,w->x+(int)width);
    }
    strcpy(out->base,p->url);
    for (i=0;i<(int)out->link_count;++i) {
        Link *l=&out->links[i]; unsigned n;
        if (!(b=take(&in,9))) return reject(p,"Incomplete link");
        l->x=u16(b); l->y=u16(b+2); l->right=u16(b+4); l->bottom=u16(b+6); n=b[8];
        if (l->x>=l->right || l->right>1024 || l->y>=l->bottom || l->bottom>out->scene.height || !n || !(b=take(&in,n+1)) || b[n] || memchr(b,0,n)) return reject(p,"Invalid link");
        char resolved[TB_ADDRESS_LIMIT+1];
        if (!tb_web_resolve(p->url,(const char *)b,resolved)) return reject(p,"Invalid page link URL");
        memcpy(l->ref,b,n+1);
    }
    if (in.left || out->scene.left>=out->scene.right) return reject(p,"Invalid page layout");
    progress(0,(unsigned)out->scene.sprite_count,0);
    init_cache();
    for (i=0;i<out->scene.sprite_count;++i) {
        int hit;
        if (cancel(context)) return reject(p,"Cancelled");
        /* Reuse verified bytes directly, even if a large live page exceeds
         * the separate RAM/disk asset caches. Row offsets are bank-local. */
        FolioSprite *dest=&out->sprites[i];
        int j;
        out->offsets[i]=raster_used;
        for (j=0;j<old->scene.sprite_count;++j) {
            const FolioSprite *src=&old->sprites[j];
            if ((src->role==3)==(dest->role==3) && src->w==dest->w && src->h==dest->h && !memcmp(old->hashes[j],out->hashes[i],32)) {
                unsigned start=old->offsets[j], size=old->offsets[j+1]-start, y;
                if (size>sizeof(out->raster)-raster_used || dest->h>ROWS-row_count)
                    return reject(p,"Page raster exceeds limits");
                memcpy(out->raster+raster_used,old->raster+start,size);
                dest->row=(uint16_t)row_count;
                for (y=0;y<dest->h;++y) out->rows[row_count++]=raster_used+(old->rows[src->row+y]-start);
                raster_used+=size;
                break;
            }
        }
        if (j<old->scene.sprite_count) { progress((unsigned)i+1,(unsigned)out->scene.sprite_count,1); continue; }
        hit=cached(out->hashes[i]);
        if (!hit && !fetch_asset(p,out->hashes[i],cancel,context)) return 0;
        if (!install_sprite(out,&out->sprites[i],&raster_used,&row_count)) return reject(p,"Invalid page raster");
        if (!hit) { remember(out->hashes[i]); store(out->hashes[i]); }
        progress((unsigned)i+1,(unsigned)out->scene.sprite_count,hit);
    }
    out->offsets[out->scene.sprite_count]=raster_used;
    return 1;
}
const TbFolioScene *tb_package_scene(void) { return &banks[active].scene; }
int tb_package_hit(int x,int y)
{
    const Link *links=banks[active].links;
    unsigned i;
    for (i=0;i<banks[active].link_count;++i) if (x>=links[i].x && x<links[i].right && y>=links[i].y && y<links[i].bottom) return (int)i;
    return -1;
}
const char *tb_package_target(int index) {
    static char resolved[TB_ADDRESS_LIMIT+1];
    return tb_web_resolve(banks[active].base,banks[active].links[index].ref,resolved)?resolved:NULL;
}


void tb_package_commit(void) { active=1-active; tb_folio_select(&banks[active].scene); }

/* Called immediately after publication, before the retired bank is reused. */
void tb_package_repaint(uint32_t *view,int origin,HWND window)
{
    const PageBank *old=&banks[1-active], *now=&banks[active];
    int i, count=old->scene.sprite_count;
    if (count<now->scene.sprite_count) count=now->scene.sprite_count;
    for (i=0;i<count;++i) {
        const FolioSprite *a=i<old->scene.sprite_count ? old->sprites+i : NULL;
        const FolioSprite *b=i<now->scene.sprite_count ? now->sprites+i : NULL;
        int same_bounds=a && b && a->x==b->x && a->y==b->y && a->w==b->w && a->h==b->h;
        if (same_bounds && a->role==b->role && !memcmp(old->hashes[i],now->hashes[i],32)) continue;
        if (a && !same_bounds) tb_folio_patch(view,origin,a,window);
        if (b) tb_folio_patch(view,origin,b,window);
    }
}
