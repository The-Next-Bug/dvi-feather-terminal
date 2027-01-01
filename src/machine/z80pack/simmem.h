/*
 * z80pack memory for the terminal's Z80 machine (machine.c): picosim's
 * banked memory (z80pack, Copyright (C) 2024 by Udo Munk, Copyright (C)
 * 2024-2025 by Thomas Eberhardt, MIT license). Bank 0 is 64 KB; the
 * other banks (machine.c: MACHINE_BANKS in SRAM, then machine_extra_banks's,
 * e.g. in PSRAM) replace its lower SEGSIZ bytes when selected (MMU port
 * 64), the rest is common. The top 256 bytes hold the boot ROM and ignore
 * writes.
 *
 * Every access goes through a table of four 16 KB pages, the last one common:
 * a bank switch is three pointers. 13.7 KB less code than picosim's compares,
 * as this is inlined in hundreds of opcodes, and fewer instructions (bd
 * jey.6). The TRS-80's table (src/trs80/z80pack) has smaller pages, for its
 * video and keyboard: 48 to change for each bank switch here.
 */

#ifndef SIMMEM_INC
#define SIMMEM_INC

#include "sim.h"
#include "simdefs.h"

#ifndef MACHINE_BANKS
#define MACHINE_BANKS 2
#endif
#define NUMSEG MACHINE_BANKS
#define SEGSIZ 49152
#define ROM_PAGE 0xff00

#define MEM_PAGE_BITS 14
#define MEM_PAGES (65536 >> MEM_PAGE_BITS)

extern BYTE bnk0[65536];
/* By page: the start of the bank it is in (not the page's own), which the
   whole address indexes. */
extern BYTE *mem_bank[MEM_PAGES];

static inline void memwrt(WORD addr, BYTE data)
{
	if (addr < ROM_PAGE) {
		mem_bank[addr >> MEM_PAGE_BITS][addr] = data;
	}
}

static inline BYTE memrdr(WORD addr)
{
	return mem_bank[addr >> MEM_PAGE_BITS][addr];
}

/* DMA devices and the simulation frame see the same memory. */
static inline void dma_write(WORD addr, BYTE data) { memwrt(addr, data); }
static inline BYTE dma_read(WORD addr) { return memrdr(addr); }
static inline void putmem(WORD addr, BYTE data) { memwrt(addr, data); }
static inline BYTE getmem(WORD addr) { return memrdr(addr); }

#endif /* !SIMMEM_INC */
