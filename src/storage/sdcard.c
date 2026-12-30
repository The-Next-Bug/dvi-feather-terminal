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
//
// Commands and blocks have their CRCs, checked at both ends. A transfer that
// fails in high-speed mode is done again at default speed, where the card
// then stays (fall_back, bd bm5).

#include "sdcard.h"
#include "sdcard_internal.h"

#include <string.h>

#include "pico/stdlib.h"
#include "hardware/spi.h"

#include "board.h"

#include "ff.h"
#include "diskio.h"

static sdcard_type_t type;
static sd_card_t card_info;
static bool slow_only; // high-speed mode has failed here
bool sd_crc_on;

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
	return card_info.blocks;
}

uint32_t sdcard_hz(void) {
	return card_info.hz;
}

// A command's CRC7, with the end bit.
static uint8_t crc7(const uint8_t *p, unsigned n) {
	uint8_t crc = 0;
	for (; n; --n) {
		crc ^= *p++;
		for (int i = 0; i < 8; ++i) {
			crc = (uint8_t)(crc & 0x80 ? crc << 1 ^ 0x12 : crc << 1);
		}
	}
	return crc | 1;
}

// A block's: CCITT, x^16 + x^12 + x^5 + 1, from 0. A byte at a time without
// a table: a few cycles beside the 100 and more its transfer takes.
static uint16_t crc16(const uint8_t *p, unsigned n) {
	uint32_t crc = 0;
	for (; n; --n) {
		uint32_t x = (crc >> 8 ^ *p++) & 0xff;
		x ^= x >> 4;
		crc = crc << 8 ^ x << 12 ^ x << 5 ^ x;
	}
	return (uint16_t)crc;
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
	uint8_t frame[6] = {(uint8_t)(0x40 | cmd), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8),
		(uint8_t)arg, 0};
	frame[5] = crc7(frame, 5);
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
	uint16_t crc = (uint16_t)(sd_xfer(0xff) << 8);
	crc |= sd_xfer(0xff);
	return !sd_crc_on || crc == crc16(buf, len);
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

// After a failed transfer: whether to do it again. In high-speed mode the
// link is the likely cause, so the card is started again without it, for
// good. Not a card that is still busy (what it was given before may be
// lost: that is to be reported), nor another one than FatFs has mounted.
static bool fall_back(void) {
	if (!card_info.fast || !sd_select_card()) {
		return false;
	}
	sd_deselect();
	slow_only = true;
	const sd_card_t was = card_info;
	type = sd_card_init(&card_info, false);
	if (type != SDCARD_NONE && memcmp(was.cid, card_info.cid, sizeof was.cid) != 0) {
		type = SDCARD_NONE; // until it is mounted
	}
	return type != SDCARD_NONE;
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
	type = sd_card_init(&card_info, !slow_only);
	return sdcard_disk_status();
}

// End a CMD18 (CMD12, in the middle of the next block's data: the card stays
// selected, and the byte after the command is not the answer yet). Whether
// the card took it.
static bool read_stop(void) {
	uint8_t frame[6] = {0x40 | CMD12};
	frame[5] = crc7(frame, 5);
	spi_write_blocking(SD_SPI, frame, sizeof frame);
	sd_xfer(0xff);
	uint8_t r = 0xff;
	for (int i = 0; i < 10 && (r & 0x80); ++i) {
		r = sd_xfer(0xff);
	}
	return r == 0 && sd_wait_ready(500);
}

static bool read_blocks(BYTE *buff, LBA_t sector, UINT count) {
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
	return ok;
}

DRESULT sdcard_disk_read(BYTE *buff, LBA_t sector, UINT count) {
	if (type == SDCARD_NONE) {
		return RES_NOTRDY;
	}
	stream_end();
	return read_blocks(buff, sector, count) || (fall_back() && read_blocks(buff, sector, count)) ? RES_OK : RES_ERROR;
}

// Send a data block after a write command: the card answers with a data
// response xxx0sss1 (sss = 010 accepted), then is busy while it programs:
// the next block, stream_end or sd_select_card waits for that.
static bool write_block(uint8_t token, const uint8_t *buf) {
	if (!sd_wait_ready(500)) {
		return false;
	}
	const uint16_t crc = crc16(buf, BLOCK);
	sd_xfer(token);
	spi_write_blocking(SD_SPI, buf, BLOCK);
	sd_xfer((uint8_t)(crc >> 8));
	sd_xfer((uint8_t)crc);
	return (sd_xfer(0xff) & 0x1f) == 0x05;
}

// Write what it can of count sectors; returns how many the card took.
static UINT write_blocks(const BYTE *buff, LBA_t sector, UINT count) {
	if (!stream.open || sector != stream.next) {
		const bool goes_on = after_single && sector == after_single;
		stream_end();
		if (stream.failed) {
			return 0;
		}
		if (count == 1 && !goes_on) {
			const bool ok = sd_command(CMD24, address(sector)) == 0 && write_block(TOKEN_START, buff);
			sd_deselect();
			after_single = ok ? sector + 1 : 0;
			return ok;
		}
		if (sd_command(CMD25, address(sector)) != 0) {
			sd_deselect();
			return 0;
		}
		stream.open = true;
	}
	stream.next = sector + count;
	for (UINT done = 0; done < count; ++done, buff += BLOCK) {
		if (!write_block(TOKEN_START_MULTI, buff)) {
			stream_end(); // the stop token is due after a rejected block too
			return done;
		}
	}
	return count;
}

DRESULT sdcard_disk_write(const BYTE *buff, LBA_t sector, UINT count) {
	if (type == SDCARD_NONE) {
		return RES_NOTRDY;
	}
	UINT done = write_blocks(buff, sector, count);
	// A stream whose end failed may have lost earlier writes: no second try
	// makes up for those.
	if (done < count && !stream.failed && fall_back()) {
		done += write_blocks(buff + done * BLOCK, sector + done, count - done);
	}
	return !stream_failed() && done == count ? RES_OK : RES_ERROR;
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
		*(LBA_t *)buff = card_info.blocks;
		return card_info.blocks ? RES_OK : RES_ERROR;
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
