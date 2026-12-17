#ifndef NVFLASH_H
#define NVFLASH_H

// NVFLASH_PAIRS pairs of sectors near the end of the board's flash, one for
// each firmware (bd c0e.2), for settings
// kept across power cycles and reflashing. The very last sector is left
// alone: the SDK's UF2 files start with an RP2350-E10 workaround block for
// 0x10ffff00, which wraps round to the last page of a smaller flash and so
// erases that sector on every drag-and-drop flash. Written with the DVI clock running (400 MHz): the
// flash serial clock is kept within spec at any clk_sys, see nvflash.c.
//
// Writing blocks core 0 for the sector erase (typically 30-50 ms, up to
// 400 ms); core 1 and the interrupt handlers carry on, as the whole program
// runs from SRAM (COPY_TO_RAM) and nothing reads flash meanwhile.

#include <stdbool.h>
#include <stdint.h>

#define NVFLASH_SECTORS 2 // a pair: a record is saved in each in turn
// Whose pair is whose, from the top down. Never moved or reused, so that a
// board changing between firmwares finds each one's settings; every program
// keeps its hands off all of them (NVFLASH_BOTTOM).
#define NVFLASH_PAIR_TERMINAL 0
#define NVFLASH_PAIR_GFXTEST 1
#define NVFLASH_PAIR_TRS80 2
// Every firmware's: the settings store's DVTB record (settings_store.h, bd
// o62.7.3), read and written by all of them. Pairs 0-2 hold the old records
// (DVTS, a program's own) of the firmwares still keeping settings there, until
// each has moved to the store; they are then retired, never reused (bd
// o62.12.2).
#define NVFLASH_PAIR_SETTINGS 3
#define NVFLASH_PAIRS 4
// What nvflash_write programs: the settings record, two flash pages with
// the WiFi modem mode (its network in the second), else one.
#if WIFI_MODEM
#define NVFLASH_RECORD_SIZE 512
#else
#define NVFLASH_RECORD_SIZE 256
#endif
#define NVFLASH_SECTOR_SIZE 4096u
// Where a pair starts, and the lowest one, from the start of flash.
#define NVFLASH_OFFSET(pair) \
	(PICO_FLASH_SIZE_BYTES - (((pair) + 1) * NVFLASH_SECTORS + 1) * NVFLASH_SECTOR_SIZE)
#define NVFLASH_BOTTOM NVFLASH_OFFSET(NVFLASH_PAIRS - 1)

// At boot, while the boot-time flash setup is valid (before video_init
// raises clk_sys). Sets the flash's quad enable bit (volatile) for
// BOARD_FLASH_QUAD.
void nvflash_init(void);

// After the system clock changes: slow the flash read clock down to suit it,
// in quad (EBh) mode if the board allows it (BOARD_FLASH_QUAD) and the flash
// reads the same that way, else serial (03h).
void nvflash_retime(void);
// What nvflash_retime set: quad or serial, and the flash clock.
bool nvflash_quad(void);
uint32_t nvflash_read_hz(void);

// Sector i of a pair (a record is its first NVFLASH_RECORD_SIZE bytes).
const uint8_t *nvflash_sector(unsigned pair, unsigned i);

// Erase sector i of a pair and program record (in RAM: the ROM reads it while the
// flash is out of XIP mode) to its start. Returns whether it reads back
// correctly.
bool nvflash_write(unsigned pair, unsigned i, const uint8_t record[NVFLASH_RECORD_SIZE]);
// The same for a record of len bytes (whole pages, at most a sector): the
// settings store's (1 KB, settings_store.h).
bool nvflash_write_len(unsigned pair, unsigned i, const uint8_t *record, uint32_t len);

// Raw access for the firmware update (fwupdate.c), at offsets from the
// start of flash. Interrupts on this core are off during each erase and
// program, as the flash is out of XIP mode then and a handler reading const
// data would read garbage.

// Erase len bytes (whole sectors) at offset.
void nvflash_erase(uint32_t offset, uint32_t len);
// Program len bytes (whole pages) at offset from data (in RAM).
void nvflash_program(uint32_t offset, const uint8_t *data, uint32_t len);
// The flash at offset, read uncached (sees what was just written).
const uint8_t *nvflash_read(uint32_t offset);

// An erase or program is under way (XIP off): set with interrupts off, for
// crash.c's NMI (src/system), which interrupts it anyway and must not draw then.
extern volatile bool nvflash_busy;

#endif
