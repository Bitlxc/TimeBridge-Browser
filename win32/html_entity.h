#ifndef TB_HTML_ENTITY_H
#define TB_HTML_ENTITY_H
#include <stddef.h>

#define TB_ENTITY_UTF8_MAX 6u
/* Decode one HTML character reference beginning at '&'. Numeric references
 * may omit the semicolon; named references require it. cap bounds
 * access for attributes; use (size_t)-1 for NUL-terminated document text.
 * Zero means no substitution. UI reading fallback keeps NBSP as a space
 * and does not emit control characters. The result is not NUL-terminated. */
size_t tb_html_entity(const char *s,size_t cap,unsigned char bytes[TB_ENTITY_UTF8_MAX],unsigned *size);
#endif
