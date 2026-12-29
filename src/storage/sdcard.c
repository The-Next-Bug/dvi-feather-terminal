// microSD over SPI for FatFs (sdcard.h): the reads and writes, kept in
// SRAM; the card's start-up is in sdinit.c (cold code).
//
// The SD Physical Layer Simplified Specification's SPI mode: CMD0 into
// SPI mode, CMD8 for v2 cards, ACMD41 until ready, CMD58 for the
// addressing (sdinit.c), then CMD17 for a single block read and CMD18
// for several (bd adn.24), CMD24 for one written and CMD25 for several.
//
// A CMD25 stays open after the write that started it: the next write goes on
// in it where it follows in sequence, however little it brings (bd dlu: an
// install writes 1 KB at a time, and cards slow to a crawl on megabytes of
// small write commands). Anything else ends it first (stream_end): another
// command, and FatFs's CTRL_SYNC, with which every closed or synced file
// ends. So the card has what was written once FatFs says so, as before.
//
// A guest's disk is written a sector at a time: the second in sequence opens
// one too. And no write waits for the card to finish its last block, which
// takes much longer than to send it: a guest runs on meanwhile, and what
// comes next to the card waits first (bd adn.24).

#include "sdcard.h"
#include "sdcard_internal.h"

#include <string.h>

#include "pico/stdlib.h"
#include "hardware/spi.h"

#include "board.h"

#include "ff.h"
#include "diskio.h"

static sdcard_type_t type;
static uint32_t blocks;

static struct {
	bool open;   // a CMD25 waits for more blocks, the card selected
	LBA_t next;  // the sector its next block is for
	bool failed; // its end failed: the next write or sync says so
} stream;

static LBA_t after_single; // the sector after a CMD24's, if nothing came since; 0: none

sdcard_type_t sdcard_type(void) {
	return type;
}

uint32_t sdcard_blocks(void) {
	return blocks;
}

uint8_t sd_xfer(uint8_t out) {
	uint8_t in;
	spi_write_read_blocking(SD_SPI, &out, &in, 1);
	return in;
}

// Wait until the card stops holding DO low (busy), up to ms.
bool sd_wait_ready(uint32_t ms) {
	absolute_time_t until = make_timeout_time_ms(ms);
	do {
		if (sd_xfer(0xff) == 0xff) {
			return true;
		}
	} while (!time_reached(until));
	return false;
}

void sd_deselect(void) {
	gpio_put(BOARD_SD_CS_PIN, 1);
	sd_xfer(0xff); // the card releases DO on the next clock
}

bool sd_select_card(void) {
	gpio_put(BOARD_SD_CS_PIN, 0);
	sd_xfer(0xff);
	if (sd_wait_ready(500)) {
		return true;
	}
	sd_deselect();
	return false;
}

// Send a command (selecting the card) and return its R1 response, 0xff on
// a timeout. The card stays selected for the rest of the transaction.
uint8_t sd_command(uint8_t cmd, uint32_t arg) {
	if (cmd == ACMD41) {
		uint8_t r = sd_command(CMD55, 0);
		if (r > R1_IDLE) {
			return r;
		}
	}
	sd_deselect();
	if (!sd_select_card()) {
		return 0xff;
	}
	// Only CMD0 and CMD8 are checked for a CRC in SPI mode.
	uint8_t crc = cmd == CMD0 ? 0x95 : cmd == CMD8 ? 0x87 : 0x01;
	uint8_t frame[6] = {(uint8_t)(0x40 | cmd), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8),
		(uint8_t)arg, crc};
	spi_write_blocking(SD_SPI, frame, sizeof frame);
	uint8_t r = 0xff;
	for (int i = 0; i < 10 && (r & 0x80); ++i) {
		r = sd_xfer(0xff);
	}
	return r;
}

bool sd_read_data(uint8_t *buf, unsigned len, uint32_t ms) {
	absolute_time_t until = make_timeout_time_ms(ms);
	uint8_t token;
	while ((token = sd_xfer(0xff)) == 0xff) {
		if (time_reached(until)) {
			return false;
		}
	}
	if (token != TOKEN_START) {
		return false;
	}
	spi_read_blocking(SD_SPI, 0xff, buf, len);
	sd_xfer(0xff); // CRC, unchecked
	sd_xfer(0xff);
	return true;
}


// End the open CMD25, if any: the card is busy while it finishes.
static void stream_end(void) {
	after_single = 0;
	if (!stream.open) {
		return;
	}
	stream.open = false;
	const bool ready = sd_wait_ready(500); // it may be busy after a block it refused
	sd_xfer(TOKEN_STOP);
	sd_xfer(0xff);
	if (!sd_wait_ready(500) || !ready) {
		stream.failed = true;
	}
	sd_deselect();
}

// Whether a stream's end failed since this was last asked.
static bool stream_failed(void) {
	const bool failed = stream.failed;
	stream.failed = false;
	return failed;
}


static uint32_t address(LBA_t sector) {
	return type == SDCARD_SDHC ? (uint32_t)sector : (uint32_t)sector * BLOCK;
}

// ---- FatFs disk I/O for drive 0 (diskio.c) ----

DSTATUS sdcard_disk_status(void) {
	return type != SDCARD_NONE ? 0 : STA_NOINIT;
}

DSTATUS sdcard_disk_initialize(void) {
	stream_end();
	stream.failed = false; // another card, perhaps
	type = sd_card_init(&blocks);
	return sdcard_disk_status();
}

// End a CMD18 (CMD12, in the middle of the next block's data: the card stays
// selected, and the byte after the command is not the answer yet). Whether
// the card took it.
static bool read_stop(void) {
	const uint8_t frame[6] = {0x40 | CMD12, 0, 0, 0, 0, 0x01};
	spi_write_blocking(SD_SPI, frame, sizeof frame);
	sd_xfer(0xff);
	uint8_t r = 0xff;
	for (int i = 0; i < 10 && (r & 0x80); ++i) {
		r = sd_xfer(0xff);
	}
	return r == 0 && sd_wait_ready(500);
}

DRESULT sdcard_disk_read(BYTE *buff, LBA_t sector, UINT count) {
	if (type == SDCARD_NONE) {
		return RES_NOTRDY;
	}
	stream_end();
	const bool many = count > 1;
	bool ok = sd_command(many ? CMD18 : CMD17, address(sector)) == 0;
	const bool started = ok;
	for (; ok && count; --count, buff += BLOCK) {
		ok = sd_read_data(buff, BLOCK, 200);
	}
	if (many && started) {
		ok = read_stop() && ok;
	}
	sd_deselect();
	return ok ? RES_OK : RES_ERROR;
}

// Send a data block after a write command: the card answers with a data
// response xxx0sss1 (sss = 010 accepted), then is busy while it programs:
// the next block, stream_end or sd_select_card waits for that.
static bool write_block(uint8_t token, const uint8_t *buf) {
	if (!sd_wait_ready(500)) {
		return false;
	}
	sd_xfer(token);
	spi_write_blocking(SD_SPI, buf, BLOCK);
	sd_xfer(0xff); // CRC, unchecked
	sd_xfer(0xff);
	return (sd_xfer(0xff) & 0x1f) == 0x05;
}

DRESULT sdcard_disk_write(const BYTE *buff, LBA_t sector, UINT count) {
	if (type == SDCARD_NONE) {
		return RES_NOTRDY;
	}
	if (!stream.open || sector != stream.next) {
		const bool goes_on = after_single && sector == after_single;
		stream_end();
		if (stream_failed()) {
			return RES_ERROR;
		}
		if (count == 1 && !goes_on) {
			const bool ok = sd_command(CMD24, address(sector)) == 0 && write_block(TOKEN_START, buff);
			sd_deselect();
			after_single = ok ? sector + 1 : 0;
			return ok ? RES_OK : RES_ERROR;
		}
		if (sd_command(CMD25, address(sector)) != 0) {
			sd_deselect();
			return RES_ERROR;
		}
		stream.open = true;
	}
	stream.next = sector + count;
	for (; count; --count, buff += BLOCK) {
		if (!write_block(TOKEN_START_MULTI, buff)) {
			stream_end(); // the stop token is due after a rejected block too
			stream.failed = false;
			return RES_ERROR;
		}
	}
	return RES_OK;
}

DRESULT sdcard_disk_ioctl(BYTE cmd, void *buff) {
	if (type == SDCARD_NONE) {
		return RES_NOTRDY;
	}
	switch (cmd) {
	case CTRL_SYNC: {
		// Writes have finished but for an open CMD25; then wait out the card.
		stream_end();
		bool ok = sd_select_card();
		sd_deselect();
		return !stream_failed() && ok ? RES_OK : RES_ERROR;
	}
	case GET_SECTOR_COUNT:
		*(LBA_t *)buff = blocks;
		return blocks ? RES_OK : RES_ERROR;
	case GET_SECTOR_SIZE:
		*(WORD *)buff = BLOCK;
		return RES_OK;
	case GET_BLOCK_SIZE:
		*(DWORD *)buff = 1; // unknown
		return RES_OK;
	default:
		return RES_PARERR;
	}
}
