#ifndef TB_SEARCH_HOME_H
#define TB_SEARCH_HOME_H
#include "browser_state.h"
#define TB_HOME_LINKS 8
#define TB_HOME_FIELDS 16
#define TB_HOME_OPTIONS 8
#define TB_SEARCH_INITIAL 128
#define TB_READER_SEARCHES 4
typedef struct {
    char action[TB_ADDRESS_LIMIT+1], logo[TB_ADDRESS_LIMIT+1], submit[64]; unsigned logo_width, count, fields, query;
    struct {char url[TB_ADDRESS_LIMIT+1],label[80];} link[TB_HOME_LINKS];
    struct {char name[40],value[128];} field[TB_HOME_FIELDS];
    unsigned options, choice, selected;
    struct {char label[128],value[128];} option[TB_HOME_OPTIONS];
} TbHome;
/* Recognize a static one-query GET form, never manufacture site content. */
int tb_home_read(const char *html,TbHome *h);
#define TB_SEARCH_FIXED_COUNT 4u
#define TB_SEARCH_FIXED_BYTES 256u
typedef struct {
    unsigned size, query_offset;
    char bytes[TB_SEARCH_FIXED_BYTES]; /* consecutive NUL-terminated names and values */
} TbSearchFields;
int tb_search_query(const char *action,const char *name,const char *utf8,
                    const TbSearchFields *fields,char out[TB_ADDRESS_LIMIT+1]);
int tb_home_query(const TbHome *h,const char *action,const char *utf8,unsigned selected,char out[TB_ADDRESS_LIMIT+1]);
#endif
