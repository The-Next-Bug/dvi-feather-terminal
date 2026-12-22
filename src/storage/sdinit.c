// The SD card's start-up for sdcard.c (bd jey.20): the pins, SPI mode
// (CMD0, CMD8, ACMD41, CMD58), the size from the CSD. Cold code in flash
// (ld/section_copy_to_ram_rodata.incl): only FatFs's disk_initialize,
// itself in flash, calls it.

#include <stdbool.h>
#include <stdint.h>

#include "pico/stdlib.h"
#include "hardware/spi.h"

#include "board.h"

#include "sdcard_internal.h"

static void pins_init(void);
static uint32_t bits(const uint8_t reg[16], unsigned hi, unsigned lo);
static uint32_t read_capacity(void);
static sdcard_type_t try_init(void);
static sdcard_type_t card_init(void);

static bool pins_ready;

sdcard_type_t sd_card_init(uint32_t *blocks) {
	const sdcard_type_t t = card_init();
	*blocks = t != SDCARD_NONE ? read_capacity() : 0;
	return t;
}

static void pins_init(void) {
	if (pins_ready) {
		return;
	}
	spi_init(SD_SPI, INIT_HZ);
	spi_set_format(SD_SPI, 8, SPI_CPOL_0, SPI_CPHA_0, SPI_MSB_FIRST);
	gpio_set_function(BOARD_SD_MISO_PIN, GPIO_FUNC_SPI);
	gpio_set_function(BOARD_SD_SCK_PIN, GPIO_FUNC_SPI);
	gpio_set_function(BOARD_SD_MOSI_PIN, GPIO_FUNC_SPI);
	gpio_pull_up(BOARD_SD_MISO_PIN); // DO floats until the card drives it
	gpio_init(BOARD_SD_CS_PIN);
	gpio_set_dir(BOARD_SD_CS_PIN, GPIO_OUT);
	gpio_put(BOARD_SD_CS_PIN, 1);
	pins_ready = true;
}

// Bits hi..lo (inclusive) of a 128-bit register, as the spec numbers them.
static uint32_t bits(const uint8_t reg[16], unsigned hi, unsigned lo) {
	uint32_t v = 0;
	for (unsigned b = hi + 1; b-- > lo;) {
		v = v << 1 | (reg[15 - b / 8] >> (b % 8) & 1);
	}
	return v;
}

static uint32_t read_capacity(void) {
	uint8_t csd[16];
	uint32_t n = 0;
	if (sd_command(CMD9, 0) == 0 && sd_read_data(csd, sizeof csd, 100)) {
		if (bits(csd, 127, 126) == 1) { // CSD 2.0: SDHC/SDXC
			n = (bits(csd, 69, 48) + 1) * 1024;
		} else {
			// (C_SIZE + 1) << (C_SIZE_MULT + 2) blocks of 2^READ_BL_LEN
			// bytes (READ_BL_LEN >= 9), counted in 512-byte blocks.
			unsigned shift = bits(csd, 49, 47) + 2 + bits(csd, 83, 80) - 9;
			n = (bits(csd, 73, 62) + 1) << shift;
		}
	}
	sd_deselect();
	return n;
}


static sdcard_type_t try_init(void) {
	spi_set_baudrate(SD_SPI, INIT_HZ);
	// At least 74 clocks with CS high put the card in its native mode,
	// ready for CMD0 with CS low to switch it to SPI mode.
	gpio_put(BOARD_SD_CS_PIN, 1);
	for (int i = 0; i < 10; ++i) {
		sd_xfer(0xff);
	}

	uint8_t r = 0xff;
	for (int i = 0; i < 10 && r != R1_IDLE; ++i) {
		r = sd_command(CMD0, 0);
	}
	if (r != R1_IDLE) {
		sd_deselect();
		return SDCARD_NONE;
	}

	// A v1 card does not know CMD8. Any other answer is a fault, not a v1
	// card: taken for one, an SDHC card would be read at wrong addresses.
	bool v2 = false;
	r = sd_command(CMD8, 0x1aa);
	if (r == R1_IDLE) {
		uint8_t r7[4];
		spi_read_blocking(SD_SPI, 0xff, r7, sizeof r7);
		if (r7[2] != 0x01 || r7[3] != 0xaa) { // 2.7-3.6 V, check pattern
			sd_deselect();
			return SDCARD_NONE;
		}
		v2 = true;
	} else if (r & 0x80 || !(r & R1_ILLEGAL)) {
		sd_deselect();
		return SDCARD_NONE;
	}

	absolute_time_t until = make_timeout_time_ms(1000);
	while ((r = sd_command(ACMD41, v2 ? 1u << 30 : 0)) == R1_IDLE && !time_reached(until)) {
	}
	if (r != 0) {
		sd_deselect();
		return SDCARD_NONE;
	}

	sdcard_type_t t = SDCARD_SDSC;
	if (v2) {
		if (sd_command(CMD58, 0) != 0) { // the addressing is not known
			sd_deselect();
			return SDCARD_NONE;
		}
		uint8_t ocr[4];
		spi_read_blocking(SD_SPI, 0xff, ocr, sizeof ocr);
		if (ocr[0] & 0x40) { // CCS
			t = SDCARD_SDHC;
		}
	}
	if (t == SDCARD_SDSC && sd_command(CMD16, BLOCK) != 0) {
		sd_deselect();
		return SDCARD_NONE;
	}
	sd_deselect();
	spi_set_baudrate(SD_SPI, RUN_HZ);
	return t;
}

// A card just put in may miss the first try, which leaves it as after
// power-on: once more, unless the first took long (DO held low, or ACMD41
// timed out), as the main loop waits.
static sdcard_type_t card_init(void) {
	pins_init();
	const absolute_time_t until = make_timeout_time_ms(300);
	sdcard_type_t t = try_init();
	if (t == SDCARD_NONE && !time_reached(until)) {
		busy_wait_ms(20);
		// Restarted in the middle of a CMD25, the board finds a card that
		// takes commands for data: the rest of a block, and the stop token.
		// Any other card sees no command in it.
		gpio_put(BOARD_SD_CS_PIN, 0);
		for (int i = 0; i < BLOCK + 8; ++i) {
			sd_xfer(0xff);
		}
		sd_xfer(TOKEN_STOP);
		sd_xfer(0xff);
		sd_wait_ready(250);
		sd_deselect();
		t = try_init();
	}
	return t;
}
