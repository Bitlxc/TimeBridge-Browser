#ifndef TB_READER_SYMBOLS_H
#define TB_READER_SYMBOLS_H
#include <stdint.h>
/* Fixed CP936 user glyphs. Keep the generated font and decoder synchronized.
 * U+E700/U+E701 round-trip as A69B/A69C on this path. */
#define TB_READER_NBSP 0xe700u
#define TB_READER_NNBSP 0xe701u
#define TB_READER_NBSP_ANSI 0xa69bu
#define TB_READER_NNBSP_ANSI 0xa69cu
int tb_reader_alias_utf8(const char *src,int bytes,uint16_t *dst,int cap);
#endif
