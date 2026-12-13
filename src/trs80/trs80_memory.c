// The TRS-80's memory: what the Z80 sees in its 64 pages (z80pack/simmem.h),
// by the map, bank and video page of port 84h. The maps are in
// docs/ideas/trs80.md, section 1.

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
static uint8_t lost[PAGE_SIZE]; // written to, never read: the ROM's and keyboard's writes
uint8_t trs80_video_ram[TRS80_VIDEO_SIZE];

// The keyboard, the only device in the memory: the rows address bits 0-7
// pick, ORed together.
static uint8_t key_rows[8];

void trs80_key_row(unsigned row, uint8_t keys) {
	key_rows[row] = keys;
}

BYTE mem_device_read(WORD addr) {
	BYTE keys = 0;
	for (unsigned row = 0; row < 8; ++row) {
		if (addr >> row & 1) {
			keys |= key_rows[row];
		}
	}
	return keys;
}

// The pages of addresses from .. to - 1: `memory` read there and, if
// writable, written.
static void map_pages(uint32_t from, uint32_t to, uint8_t *memory, bool writable) {
	for (uint32_t addr = from; addr < to; addr += PAGE_SIZE) {
		mem_rd[PAGE(addr)] = (uintptr_t)(memory + (addr - from)) - addr;
		mem_wr[PAGE(addr)] = writable ? mem_rd[PAGE(addr)] : (uintptr_t)lost - addr;
	}
}

// ---- the maps (port 84h): the RAM under the ROM, the keyboard and the
// video is there, and shows in the maps without them

#define MAP_BITS 0x03
#define MAP_III 0      // the Model III: ROM, keyboard, video page, RAM from 4000
#define MAP_III_RAM 1  // the same, RAM in the ROM's place
#define MAP_4 2        // LS-DOS's: RAM to F3FF, keyboard, both video pages
#define MAP_RAM 3      // all RAM
#define BANK_UPPER 0x10  // the upper half of the second 64 KB, not the lower
#define BANK_ON 0x20
#define BANK_LOW 0x40    // in place of 0000-7FFF, not of 8000-FFFF
#define VIDEO_PAGE 0x80
#define MEMORY_BITS (MAP_BITS | BANK_UPPER | BANK_ON | BANK_LOW | VIDEO_PAGE)

#define HALF 0x8000u
#define KEYBOARD_III 0x3800u
#define VIDEO_III 0x3c00u
#define RAM_III 0x4000u
#define KEYBOARD_4 0xf400u
#define VIDEO_4 0xf800u

static uint8_t mapped;  // the bits of port 84h the pages are for
static uint8_t *upper;  // the RAM at 8000-FFFF, if nothing is over it

static void map_keyboard(uint32_t addr) {
	mem_rd[PAGE(addr)] = 0;
	mem_wr[PAGE(addr)] = (uintptr_t)lost - addr;
}

// What maps 2 and 3 differ in: the top 3 pages.
static void map_top(uint8_t bits) {
	if ((bits & MAP_BITS) != MAP_4) {
		map_pages(KEYBOARD_4, 0x10000, upper + (KEYBOARD_4 - HALF), true);
		return;
	}
	map_keyboard(KEYBOARD_4);
	// The video RAM's A10 is the CPU's XORed with the page bit inverted
	// (Tandy's Model 4 and 4P technical reference manual, 1985, figure 2-16:
	// U21), so that 3C00 is page 0 without the bit. Here it swaps the pages.
	uint32_t first = bits & VIDEO_PAGE ? 0 : PAGE_SIZE;
	map_pages(VIDEO_4, VIDEO_4 + PAGE_SIZE, trs80_video_ram + first, true);
	map_pages(VIDEO_4 + PAGE_SIZE, 0x10000, trs80_video_ram + (first ^ PAGE_SIZE), true);
}

static void map_all(uint8_t bits) {
	uint8_t *lower = ram;
	upper = ram + HALF;
	if ((bits & BANK_ON) && ram_size > 2 * HALF) {
		uint8_t *bank = ram + (bits & BANK_UPPER ? 3 * HALF : 2 * HALF);
		if (bits & BANK_LOW) {
			lower = bank;
		} else {
			upper = bank;
		}
	}
	map_pages(0, HALF, lower, true);
	map_pages(HALF, KEYBOARD_4, upper, true);
	map_top(bits);
	uint8_t map = bits & MAP_BITS;
	if (map == MAP_III || map == MAP_III_RAM) {
		if (map == MAP_III) {
			map_pages(0, TRS80_ROM_SIZE, rom, false);
		}
		map_keyboard(KEYBOARD_III);
		map_pages(VIDEO_III, RAM_III, trs80_video_ram + (bits & VIDEO_PAGE ? PAGE_SIZE : 0), true);
	}
}

// LS-DOS goes from map 2 to 3 and back for every look at the screen, tens of
// thousands of times in a DIR: those change 3 pages.
void trs80_memory_map(uint8_t value) {
	uint8_t bits = value & MEMORY_BITS;
	uint8_t changed = bits ^ mapped;
	if (!changed) {
		return;
	}
	mapped = bits;
	if (changed == (MAP_4 ^ MAP_RAM) && (bits & MAP_4)) {
		map_top(bits);
	} else {
		map_all(bits);
	}
}

// ---- starting it

// The printer's status, which map 0 has at 37E8 and 37E9, is two bytes of
// the ROM here.
#define PRINTER_STATUS_ADDR 0x37e8u

void trs80_memory_init(const trs80_config_t *config) {
	rom = config->rom;
	ram = config->ram;
	ram_size = config->ram_kb * 1024u;
}

void trs80_memory_reset(void) {
	rom[PRINTER_STATUS_ADDR] = rom[PRINTER_STATUS_ADDR + 1] = TRS80_PRINTER_READY;
	// As xtrs (trs_memory.c, trs_reset; docs/licenses/xtrs.txt): a 4P's boot ROM leaves here whether
	// Break was pressed, and a ROM image made for one looks; nobody else
	// clears it.
	ram[0x405b] = 0;
	mapped = 0;
	map_all(0);
}

void trs80_memory_clear(void) {
	memset(ram, 0, ram_size);
	memset(trs80_video_ram, 0, sizeof trs80_video_ram);
}
