// The 68020's memory pages (lib/musashi/m68kmem.h).

#include "m68k.h"

const uint8_t *m68k_read_page[M68K_PAGES];
uint8_t *m68k_write_page[M68K_PAGES];
