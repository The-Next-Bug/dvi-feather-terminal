#include "nvflash.h"

#include <assert.h>
#include <string.h>

#include "pico/stdlib.h"
#include "pico/bootrom.h"
#include "hardware/clocks.h"
#include "hardware/flash.h"
#include "hardware/structs/qmi.h"
#include "hardware/sync.h"

#include "audio.h"
#include "board.h"

volatile bool nvflash_busy;
static void (*quiet)(bool on);

void nvflash_set_quiet(void (*fn)(bool on)) {
	quiet = fn;
}

// 03h reads (XIP after nvflash_retime) are rated to 50 MHz on the usual QSPI
// parts.
#define READ_SCK_MAX_HZ 50000000u
// EBh quad reads (bd cpx.2) are rated to 104-133 MHz: the board says how
// fast (BOARD_FLASH_QUAD_MAX_HZ). Past this one the round trip through the
// pads needs the QMI to sample later (its RX delay, bd adn.5.6).
#define QUAD_SCK_PLAIN_HZ 50000000u
// Where nvflash_retime compares an 03h read with a quad one: the image's
// first bytes (the vector table and code), never all 0xFF or all 0.
#define CHECK_OFFSET 0u
#define CHECK_WORDS 256u

// Below the last sector (nvflash.h). The old layout's first sector is now
// the second, so a record saved there is still found.
static_assert(NVFLASH_SECTOR_SIZE == FLASH_SECTOR_SIZE, "");

extern char __flash_binary_end;
static bool usable; // the sectors are clear of the program image
static bool quad;   // XIP reads in EBh quad mode, else 03h
static uint32_t read_hz;

// clk_sys / max_hz rounded up.
static unsigned divisor(uint32_t max_hz) {
	uint32_t sys = clock_get_hz(clk_sys);
	unsigned div = (unsigned)((sys + max_hz - 1) / max_hz);
	return div < 2 ? 2 : div;
}

// The RP2350 ROM's erase/program routines put the QMI into 03h mode at its
// own clk_sys / 12 first (33 MHz at 400 MHz: fine), so the SDK's
// flash_range_* are used as they are. Afterwards the SDK re-runs the XIP
// setup the boot ROM saved, whose divisor was chosen for <= 150 MHz (as low
// as 3: 133 MHz at 400 MHz), so the read mode is set again for this clock.

// Winbond-style parts (and GigaDevice's) answer EBh only with QE, bit 1 of
// status register 2, set. Some ship with it set, some not, and the ROM does
// not set it, so set it here: a volatile write (50h, then 31h), which wears
// nothing and is gone at power-off. Parts that keep QE elsewhere or lack
// these commands ignore them; nvflash_retime's check then keeps 03h.
static void set_quad_enable(void) {
	uint8_t sr2[2] = {0x35, 0};
	flash_do_cmd(sr2, sr2, sizeof sr2);
	if (sr2[1] & 0x02) {
		return;
	}
	const uint8_t volatile_enable[1] = {0x50};
	uint8_t rx[2];
	flash_do_cmd(volatile_enable, rx, 1);
	const uint8_t write[2] = {0x31, (uint8_t)(sr2[1] | 0x02)}; // the other bits as they were
	flash_do_cmd(write, rx, sizeof write);
}

void nvflash_init(void) {
	usable = (uintptr_t)&__flash_binary_end - XIP_BASE <= NVFLASH_BOTTOM;
	if (BOARD_FLASH_QUAD) {
		set_quad_enable();
	}
}

bool nvflash_quad(void) {
	return quad;
}

uint32_t nvflash_read_hz(void) {
	return read_hz;
}

// A sum of the check words, read uncached, that any changed, missing or
// swapped bit changes.
static uint32_t __no_inline_not_in_flash_func(check_sum)(void) {
	const volatile uint32_t *check = (const volatile uint32_t *)(XIP_NOCACHE_NOALLOC_BASE + CHECK_OFFSET);
	uint32_t sum = 0;
	for (unsigned i = 0; i < CHECK_WORDS; ++i) {
		sum = (sum ^ check[i]) * 0x01000193u; // FNV-1a's step, by words
		sum ^= sum >> 15;
	}
	return sum;
}

// EBh reads at clk_sys / div; whether they read what 03h did.
static bool __no_inline_not_in_flash_func(quad_reads)(unsigned div, bool delayed, uint32_t want) {
	rom_flash_select_xip_read_mode(BOOTROM_XIP_MODE_EBH_QUAD, (uint8_t)div);
	if (delayed) {
		// Half an SCK period later (in half clk_sys cycles), as the SDK
		// does for the PSRAM.
		hw_write_masked(&qmi_hw->m[0].timing, (div < 7 ? div : 7) << QMI_M0_TIMING_RXDELAY_LSB,
			QMI_M0_TIMING_RXDELAY_BITS);
		(void)qmi_hw->m[0].timing;
	}
	return check_sum() == want;
}

// The ROM's read mode setup may configure the QMI's second chip select too:
// a PSRAM there (extram.h) keeps its own timing and commands.
//
// Quad reads (BOARD_FLASH_QUAD) are taken only if they read what 03h read:
// a board without all four data lines wired, or a part without QE set,
// reads something else, and stays at 03h. All of this runs from SRAM with
// no flash reads but the uncached check ones, so a failed switch cannot
// hang. A clock past 50 MHz that fails the check falls back to 50.
void __no_inline_not_in_flash_func(nvflash_retime)(void) {
	uint32_t timing = qmi_hw->m[1].timing, rfmt = qmi_hw->m[1].rfmt, rcmd = qmi_hw->m[1].rcmd;
	uint32_t wfmt = qmi_hw->m[1].wfmt, wcmd = qmi_hw->m[1].wcmd;
	unsigned div = divisor(READ_SCK_MAX_HZ);
	rom_flash_select_xip_read_mode(BOOTROM_XIP_MODE_03H_SERIAL, (uint8_t)div);
	quad = false;
	if (BOARD_FLASH_QUAD) {
		uint32_t want = check_sum();
		unsigned qdiv = divisor(BOARD_FLASH_QUAD_MAX_HZ), plain = divisor(QUAD_SCK_PLAIN_HZ);
		quad = quad_reads(qdiv, qdiv < plain, want);
		if (!quad && qdiv < plain) {
			qdiv = plain;
			quad = quad_reads(qdiv, false, want);
		}
		if (quad) {
			div = qdiv;
		} else {
			// Back to 03h. A status read takes the flash out of any
			// continuous read mode it got into (the SDK's flash_do_cmd
			// sends the ROM's exit sequence and puts a PSRAM on CS1
			// back as it was).
			uint8_t sr[2] = {0x05, 0};
			flash_do_cmd(sr, sr, sizeof sr);
			rom_flash_select_xip_read_mode(BOOTROM_XIP_MODE_03H_SERIAL, (uint8_t)div);
		}
	}
	read_hz = clock_get_hz(clk_sys) / div;
	qmi_hw->m[1].timing = timing;
	qmi_hw->m[1].rfmt = rfmt;
	qmi_hw->m[1].rcmd = rcmd;
	qmi_hw->m[1].wfmt = wfmt;
	qmi_hw->m[1].wcmd = wcmd;
}

// XIP goes off, and comes back as nvflash_retime sets it.
static void __no_inline_not_in_flash_func(xip_off)(void) {
	if (quiet) {
		quiet(true);
	}
	nvflash_busy = true;
}

static void __no_inline_not_in_flash_func(xip_on)(void) {
	nvflash_retime();
	nvflash_busy = false;
	if (quiet) {
		quiet(false);
	}
}

// Interrupts off throughout, as in nvflash_erase/program: XIP is off, and
// some handlers' code is in flash (the USB host's, ld/, bd qur.24).
static void write_sector(uint32_t offset, const uint8_t *record, uint32_t len) {
	uint32_t irq = save_and_disable_interrupts();
	audio_silence(); // the DMA replays its blocks meanwhile
	xip_off();
	flash_range_erase(offset, FLASH_SECTOR_SIZE);
	flash_range_program(offset, record, len);
	xip_on();
	restore_interrupts(irq);
}

const uint8_t *nvflash_read(uint32_t offset) {
	// Uncached, so a read-back sees the flash, not the XIP cache.
	return (const uint8_t *)(XIP_NOCACHE_NOALLOC_BASE + offset);
}

const uint8_t *nvflash_sector(unsigned pair, unsigned i) {
	return nvflash_read(NVFLASH_OFFSET(pair) + i * FLASH_SECTOR_SIZE);
}

void nvflash_erase(uint32_t offset, uint32_t len) {
	uint32_t irq = save_and_disable_interrupts();
	audio_silence(); // the DMA replays its blocks meanwhile
	xip_off();
	flash_range_erase(offset, len);
	xip_on();
	restore_interrupts(irq);
}

void nvflash_program(uint32_t offset, const uint8_t *data, uint32_t len) {
	uint32_t irq = save_and_disable_interrupts();
	audio_silence(); // the DMA replays its blocks meanwhile
	xip_off();
	flash_range_program(offset, data, len);
	xip_on();
	restore_interrupts(irq);
}

bool nvflash_write_len(unsigned pair, unsigned i, const uint8_t *record, uint32_t len) {
	if (!usable || pair >= NVFLASH_PAIRS || i >= NVFLASH_SECTORS || !len || len % FLASH_PAGE_SIZE ||
		len > FLASH_SECTOR_SIZE) {
		return false;
	}
	write_sector(NVFLASH_OFFSET(pair) + i * FLASH_SECTOR_SIZE, record, len);
	return memcmp(nvflash_sector(pair, i), record, len) == 0;
}
