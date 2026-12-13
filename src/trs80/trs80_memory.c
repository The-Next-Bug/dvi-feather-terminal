// The TRS-80's memory: what the Z80 sees in its 64 pages (z80pack/simmem.h).

#include "trs80_internal.h"

#include <string.h>

#include "sim.h"
#include "simdefs.h"
#include "simmem.h"

#define PAGE_SIZE (1u << MEM_PAGE_BITS)
#define PAGE(addr) ((addr) >> MEM_PAGE_BITS)

uintptr_t mem_rd[MEM_PAGES], mem_wr[MEM_PAGES];

static uint8_t *rom, *ram;
static unsigned ram_size;
static uint8_t lost[PAGE_SIZE]; // written to, never read: the ROM's writes

BYTE mem_device_read(WORD addr) {
	(void)addr;
	return 0xff;
}

// The pages of addresses from .. to - 1: `memory` read there and, if
// writable, written.
static void map_pages(uint32_t from, uint32_t to, uint8_t *memory, bool writable) {
	for (uint32_t addr = from; addr < to; addr += PAGE_SIZE) {
		mem_rd[PAGE(addr)] = (uintptr_t)(memory + (addr - from)) - addr;
		mem_wr[PAGE(addr)] = writable ? mem_rd[PAGE(addr)] : (uintptr_t)lost - addr;
	}
}

void trs80_memory_init(const trs80_config_t *config) {
	rom = config->rom;
	ram = config->ram;
	ram_size = config->ram_kb * 1024u;
	map_pages(0, TRS80_ROM_SIZE, rom, false);
	map_pages(TRS80_ROM_SIZE, 0x10000, ram + TRS80_ROM_SIZE, true);
}

void trs80_memory_clear(void) {
	memset(ram, 0, ram_size);
}
