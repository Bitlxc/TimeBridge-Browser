#ifndef TB_READER_BREAK_H
#define TB_READER_BREAK_H
#include <stdint.h>
/* Native EDIT indices: bytes on Chinese Win9x, UTF-16 units on Unicode EDIT. */
#define TB_BREAK_MAX 60000
enum { TB_BREAK_LEFT, TB_BREAK_RIGHT, TB_BREAK_DELIMITER };
#define TB_BREAK_WORDS ((TB_BREAK_MAX+32)/32)
typedef struct {
    uint32_t breaks[TB_BREAK_WORDS],spaces[TB_BREAK_WORDS];
    int indexed,encoding;
} TbBreakMap;
/* Scan one native glyph, starting with offset zero for each text run. */
enum { TB_BREAK_SCAN_BOUNDARY=1, TB_BREAK_SCAN_SPACE=2, TB_BREAK_SCAN_HARD=4,
       TB_BREAK_SCAN_UNCLASSIFIED=8 };
unsigned tb_break_scan(const void *text,int *offset,int units,int wide,int *previous,unsigned *glyph);
int tb_break_map_prepare(TbBreakMap *map,const void *text,int units,int wide);
int tb_break_boundary(const TbBreakMap *map,int at);
int tb_break_map_query(const TbBreakMap *map,const void *text,int at,int units,int action,int wide);
int tb_break_prepare(const void *text,int units,int wide);
int tb_break_query(const void *text,int at,int units,int action,int wide);
#endif
