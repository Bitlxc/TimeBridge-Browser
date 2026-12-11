#ifndef TB_FAAD_PROBE_ALLOC_H
#define TB_FAAD_PROBE_ALLOC_H
#include <stddef.h>
void *tb_faad_probe_alloc(size_t size);
void tb_faad_probe_free(void *ptr);
#endif
