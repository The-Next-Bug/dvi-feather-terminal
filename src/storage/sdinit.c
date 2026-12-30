// The SD card's start-up for sdcard.c (bd jey.20): the pins, SPI mode
// (CMD0, CMD8, ACMD41, CMD58), CRCs on (CMD59), the size and speed from the
// CSD, and high-speed mode where the card has it (CMD6: bd bm5). Cold code in flash
// (ld/section_copy_to_ram_rodata.incl): only FatFs's disk_initialize,
// itself in flash, calls it.

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/spi.h"

#include "board.h"

#include "sdcard_internal.h"

static void pins_init(void);
static uint32_t bits(const uint8_t reg[16], unsigned hi, unsigned lo);
static bool read_register(uint8_t cmd, uint8_t reg[16]);
static uint32_t capacity(const uint8_t csd[16]);
static uint32_t top_hz(const uint8_t csd[16]);
static bool switch_fast(void);
static sdcard_type_t try_init(void);
static sdcard_type_t card_init(void);

static bool pins_ready;

sdcard_type_t sd_card_init(sd_card_t *card, bool fast) {
	memset(card, 0, sizeof *card);
	const sdcard_type_t t = card_init();
	if (t == SDCARD_NONE) {
		return t;
	}
	sd_crc_on = sd_command(CMD59, 1) == 0;
	uint8_t csd[16];
	if (read_register(CMD9, csd)) {
		card->blocks = capacity(csd);
	} else {
		fast = false;
	}
	if (!read_register(CMD10, card->cid)) {
		memset(card->cid, 0, sizeof card->cid);
		fast = false; // sdcard.c would not know it again
	}
	uint32_t hz = RUN_HZ;
	// Only with CRCs, or an error at that speed goes unseen. CMD6 came with
	// command class 10 (SD 1.10); the CSD has the mode's speed afterwards.
	if (fast && sd_crc_on && BOARD_SD_MAX_HZ > RUN_HZ && bits(csd, 95, 84) & 1u << 10 && switch_fast()) {
		card->fast = true;
		if (read_register(CMD9, csd) && top_hz(csd) > RUN_HZ) {
			hz = top_hz(csd);
		}
	}
	sd_deselect();
	hz = hz < BOARD_SD_MAX_HZ ? hz : BOARD_SD_MAX_HZ;
	card->hz = spi_set_baudrate(SD_SPI, hz);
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

// The CSD (CMD9) or the CID (CMD10).
static bool read_register(uint8_t cmd, uint8_t reg[16]) {
	const bool ok = sd_command(cmd, 0) == 0 && sd_read_data(reg, 16, 100);
	sd_deselect();
	return ok;
}

static uint32_t capacity(const uint8_t csd[16]) {
	if (bits(csd, 127, 126) == 1) { // CSD 2.0: SDHC/SDXC
		return (bits(csd, 69, 48) + 1) * 1024;
	}
	// (C_SIZE + 1) << (C_SIZE_MULT + 2) blocks of 2^READ_BL_LEN
	// bytes (READ_BL_LEN >= 9), counted in 512-byte blocks.
	const unsigned shift = bits(csd, 49, 47) + 2 + bits(csd, 83, 80) - 9;
	return (bits(csd, 73, 62) + 1) << shift;
}

// TRAN_SPEED: 0x32 is 25 MHz, 0x5a 50. 0: anything else.
static uint32_t top_hz(const uint8_t csd[16]) {
	const uint32_t speed = bits(csd, 103, 96);
	return speed == 0x32 ? 25000000 : speed == 0x5a ? 50000000 : 0;
}

// High-speed mode, function 1 of CMD6's first group: whether the card has it,
// then on. Of the 512 bits of status each answers with, 401 says it is there
// and 379:376 which one is chosen.
static bool switch_fast(void) {
	uint8_t status[64];
	bool ok = sd_command(CMD6, 0x00fffff1) == 0 && sd_read_data(status, sizeof status, 200) && status[13] & 2 &&
		(status[16] & 0x0f) == 1;
	ok = ok && sd_command(CMD6, 0x80fffff1) == 0 && sd_read_data(status, sizeof status, 200) &&
		(status[16] & 0x0f) == 1;
	sd_deselect(); // its 8 clocks are what the switch takes
	return ok;
}

static sdcard_type_t try_init(void) {
	sd_crc_on = false; // as CMD0 leaves the card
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
