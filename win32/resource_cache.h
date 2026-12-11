#ifndef TB_RESOURCE_CACHE_H
#define TB_RESOURCE_CACHE_H
#include <stddef.h>

#define TB_RESOURCE_TAG_MAX 127u
#define TB_RESOURCE_KEY_SIZE 32u

enum { TB_RESOURCE_CSS, TB_RESOURCE_IMAGE };
typedef struct {
    unsigned length,charset,image;
    char etag[TB_RESOURCE_TAG_MAX+1];
} TbResourceMeta;

int tb_resource_tag(const char *tag);
int tb_resource_read(unsigned kind,const unsigned char key[TB_RESOURCE_KEY_SIZE],
                     TbResourceMeta *meta,unsigned char *body,unsigned cap);
void tb_resource_store(unsigned kind,const unsigned char key[TB_RESOURCE_KEY_SIZE],
                       const TbResourceMeta *meta,const unsigned char *body);
void tb_resource_remove(unsigned kind,const unsigned char key[TB_RESOURCE_KEY_SIZE]);
#endif
