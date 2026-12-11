#ifndef TB_PACKAGE_H
#define TB_PACKAGE_H
#include <windows.h>
#include "web.h"
#include "folio.h"
typedef void (*TbAssetProgress)(unsigned ready,unsigned total,int cached);
int tb_package_load(TbWebPage *manifest, int (*cancel)(void *), void *context,TbAssetProgress progress);
void tb_package_commit(void);
void tb_package_repaint(uint32_t *view,int origin,HWND window);
const TbFolioScene *tb_package_scene(void);
int tb_package_hit(int x,int y);
const char *tb_package_target(int index);
#endif
