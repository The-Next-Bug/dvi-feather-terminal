/*
 * z80pack memory for the TRS-80 (trs80_memory.c): 64 pages of 1 KB, the size
 * of its keyboard and its video page, each entry a page's address less the
 * Z80's, so that the Z80's address added to it is the byte's. One table for
 * reads and one for writes: writes to the ROM go to a page nobody reads. A
 * page read as 0 is a device (the keyboard). Less code than the CP/M
 * machine's two compares, and fewer instructions a read (docs/ideas/trs80.md).
 */

#ifndef SIMMEM_INC
#define SIMMEM_INC

#include <stdint.h>

#include "sim.h"
#include "simdefs.h"

#define MEM_PAGE_BITS 10
#define MEM_PAGES (65536u >> MEM_PAGE_BITS)

extern uintptr_t mem_rd[MEM_PAGES], mem_wr[MEM_PAGES];

/* A read of a page that is 0 in mem_rd. */
extern BYTE mem_device_read(WORD addr);

static inline void memwrt(WORD addr, BYTE data)
{
	*(BYTE *) (mem_wr[addr >> MEM_PAGE_BITS] + addr) = data;
}

static inline BYTE memrdr(WORD addr)
{
	uintptr_t page = mem_rd[addr >> MEM_PAGE_BITS];

	return page ? *(const BYTE *) (page + addr) : mem_device_read(addr);
}

/* simcore.c's error report. */
static inline BYTE getmem(WORD addr) { return memrdr(addr); }

#endif /* !SIMMEM_INC */
