// src/storage/sdcard.c and sdinit.c against a card made up here: an SDHC
// card in SPI mode, byte by byte, that notes what a real one would not
// take (a command in the middle of a write, bytes while it is busy). The
// driver is included, not linked, so that a test can restart the board and
// not the card.

#include "storage/sdcard.c"
#include "storage/sdinit.c"

#include "test.h"

#define CARD_MB 40
#define SECTORS (CARD_MB * 2048u)

enum { COMMANDS, WRITE_ONE, WRITE_MANY, READ_MANY }; // what the card waits for

static struct {
	uint8_t *data;
	bool selected, spi_mode, ready, app;
	int state;
	uint8_t frame[6];
	unsigned framed;
	uint32_t sector;        // of the write
	uint8_t block[BLOCK + 2];
	int blocked;            // bytes of it so far, -1: none started
	uint8_t out[BLOCK + 32]; // what it sends next
	unsigned out_n, out_at;
	unsigned busy;          // bytes it holds DO low for, once out[] is sent
	unsigned stop_busy;     // ... after a stop token
	unsigned block_busy;    // ... after a block
	int reject;             // refuse this many blocks from now, after `accept` good ones
	unsigned accept;
	// Counted
	unsigned cmd24, cmd25, stops, reads, cmd18, read_stops, wrong;
	bool crc_on, has_fast, fast; // CMD59; CMD6's high-speed mode, and in it
	unsigned garble_in, garble_out; // spoil a byte of the nth block from now in high speed: to the card, from it
	uint8_t serial;
	unsigned read_fails; // the block of a CMD18 that ends in an error, from 1; 0: none
} card;

static uint64_t now_us;
static unsigned spi_hz;

// As the SDK's, from a clk_peri of 128 MHz: 2 x a whole number, at most hz.
unsigned spi_set_baudrate(int spi, unsigned hz) {
	(void)spi;
	unsigned div = 2;
	while (128000000 / div > hz) {
		div += 2;
	}
	return spi_hz = 128000000 / div;
}

// The CRCs bit by bit, as the spec has them.
static unsigned crc_bits(const uint8_t *p, unsigned n, unsigned width, unsigned poly) {
	unsigned crc = 0;
	for (unsigned i = 0; i < n * 8; ++i) {
		const unsigned in = p[i / 8] >> (7 - i % 8) & 1;
		const unsigned top = crc >> (width - 1) & 1;
		crc = (crc << 1 ^ (in ^ top ? poly : 0)) & ((1u << width) - 1);
	}
	return crc;
}

absolute_time_t make_timeout_time_ms(uint32_t ms) {
	return now_us + ms * 1000ull;
}

bool time_reached(absolute_time_t t) {
	return now_us >= t;
}

void busy_wait_ms(uint32_t ms) {
	now_us += ms * 1000ull;
}

static void say(const uint8_t *bytes, unsigned n) {
	memcpy(card.out + card.out_n, bytes, n);
	card.out_n += n;
}

static void say1(uint8_t b) {
	say(&b, 1);
}

// A data block with its CRC.
static void say_block(const uint8_t *bytes, unsigned n) {
	const unsigned crc = crc_bits(bytes, n, 16, 0x1021);
	say1(TOKEN_START);
	say(bytes, n);
	say((const uint8_t[]){(uint8_t)(crc >> 8), (uint8_t)crc}, 2);
	if (card.fast && card.garble_out && --card.garble_out == 0) {
		card.out[card.out_n - 9] ^= 0x10;
	}
}

// The next block of a CMD18, on and on until its CMD12.
static void say_next(void) {
	card.out_n = card.out_at = 0;
	say1(0xff);
	if ((card.read_fails && --card.read_fails == 0) || card.sector >= SECTORS) {
		say1(0x08); // an error token: out of range
		return;
	}
	say_block(card.data + card.sector++ * BLOCK, BLOCK);
}

static void do_command(void) {
	const unsigned cmd = card.frame[0] & 0x3f;
	const uint32_t arg = (uint32_t)card.frame[1] << 24 | (uint32_t)card.frame[2] << 16 |
		(uint32_t)card.frame[3] << 8 | card.frame[4];
	const bool app = card.app;
	card.app = false;
	card.out_n = card.out_at = 0;
	const bool good = card.frame[5] == (crc_bits(card.frame, 5, 7, 9) << 1 | 1);
	card.wrong += (card.crc_on || cmd == CMD0 || cmd == CMD8) && !good;
	if (card.state == READ_MANY) {
		card.wrong += cmd != CMD12;
		++card.read_stops;
		card.state = COMMANDS;
		say((const uint8_t[]){0x3f, 0xff, 0}, 3); // the byte after a CMD12 is anything
		card.busy = 8;
		return;
	}
	say1(0xff); // it takes a byte to answer
	if (cmd == CMD0) {
		card.spi_mode = true;
		card.ready = card.crc_on = card.fast = false;
		say1(R1_IDLE);
		return;
	}
	const uint8_t r1 = card.ready ? 0 : R1_IDLE;
	if (cmd == CMD8) {
		say1(r1);
		say((const uint8_t[]){0, 0, 1, 0xaa}, 4);
	} else if (cmd == CMD55) {
		card.app = true;
		say1(r1);
	} else if (app && cmd == ACMD41) {
		card.ready = true;
		say1(0);
	} else if (!card.ready) {
		say1(R1_IDLE | R1_ILLEGAL);
	} else if (cmd == CMD58) {
		say1(0);
		say((const uint8_t[]){0xc0, 0xff, 0x80, 0}, 4);
	} else if (cmd == CMD9) {
		uint8_t csd[16] = {0x40};
		csd[3] = card.fast ? 0x5a : 0x32;
		csd[4] = card.has_fast ? 0x5b : 0x1b; // CCC, 10 the top bit but one
		csd[9] = CARD_MB * 2 - 1; // C_SIZE, in 512 KB
		say1(0);
		say_block(csd, sizeof csd);
	} else if (cmd == CMD10) {
		const uint8_t cid[16] = {3, [12] = card.serial};
		say1(0);
		say_block(cid, sizeof cid);
	} else if (cmd == CMD59) {
		card.crc_on = arg & 1;
		say1(0);
	} else if (cmd == CMD6 && card.has_fast) {
		uint8_t status[64] = {[13] = 3, [16] = arg & 0x0f};
		say1(0);
		say_block(status, sizeof status);
		card.fast = card.fast || arg == 0x80fffff1;
	} else if (arg >= SECTORS) {
		say1(0x40);
	} else if (cmd == CMD17) {
		++card.reads;
		say1(0);
		say1(0xff);
		say_block(card.data + arg * BLOCK, BLOCK);
	} else if (cmd == CMD18) {
		++card.cmd18;
		card.state = READ_MANY;
		card.sector = arg;
		say1(0);
	} else if (cmd == CMD24 || cmd == CMD25) {
		++*(cmd == CMD24 ? &card.cmd24 : &card.cmd25);
		card.state = cmd == CMD24 ? WRITE_ONE : WRITE_MANY;
		card.sector = arg;
		card.blocked = -1;
		say1(0);
	} else {
		say1(R1_ILLEGAL);
	}
}

static void take_block(void) {
	if (card.fast && card.garble_in && --card.garble_in == 0) {
		card.block[77] ^= 4;
	}
	if (card.crc_on && crc_bits(card.block, BLOCK, 16, 0x1021) != ((unsigned)card.block[BLOCK] << 8 | card.block[BLOCK + 1])) {
		card.out_n = card.out_at = 0;
		say1(0xeb); // a CRC error
		card.blocked = -1;
		card.state = card.state == WRITE_ONE ? COMMANDS : card.state;
		return;
	}
	const bool take = card.accept || !card.reject;
	card.out_n = card.out_at = 0;
	if (take) {
		if (card.accept) {
			--card.accept;
		}
		if (card.sector < SECTORS) {
			memcpy(card.data + card.sector++ * BLOCK, card.block, BLOCK);
		} else {
			++card.wrong;
		}
	} else {
		--card.reject;
	}
	say1(take ? 0xe5 : 0xed);
	card.busy = card.block_busy;
	card.blocked = -1;
	if (card.state == WRITE_ONE) {
		card.state = COMMANDS;
	}
}

static uint8_t byte(uint8_t in) {
	++now_us;
	card.wrong += card.selected && spi_hz > (card.fast ? 50000000 : 25000000);
	if (!card.selected) {
		return 0xff;
	}
	uint8_t out = 0xff;
	if (card.state == READ_MANY && card.out_at == card.out_n) {
		say_next();
	}
	if (card.out_at < card.out_n) {
		out = card.out[card.out_at++];
	} else if (card.busy) {
		--card.busy;
		out = 0;
		if (in != 0xff) {
			++card.wrong;
		}
		return out;
	}
	const bool writing = card.state == WRITE_ONE || card.state == WRITE_MANY;
	if (writing && card.blocked >= 0) {
		card.block[card.blocked++] = in;
		if (card.blocked == BLOCK + 2) {
			take_block();
		}
	} else if (writing) {
		if (in == (card.state == WRITE_ONE ? TOKEN_START : TOKEN_START_MULTI)) {
			card.blocked = 0;
		} else if (card.state == WRITE_MANY && in == TOKEN_STOP) {
			++card.stops;
			card.state = COMMANDS;
			card.out_n = card.out_at = 0;
			say1(0xff);
			card.busy = card.stop_busy;
		} else if (in != 0xff) {
			++card.wrong; // a command for data, as a rule
		}
	} else if (card.framed || (in & 0xc0) == 0x40) {
		card.frame[card.framed++] = in;
		if (card.framed == 6) {
			card.framed = 0;
			do_command();
		}
	}
	return out;
}

int spi_write_read_blocking(int spi, const uint8_t *src, uint8_t *dst, size_t n) {
	(void)spi;
	for (size_t i = 0; i < n; ++i) {
		dst[i] = byte(src[i]);
	}
	return (int)n;
}

int spi_write_blocking(int spi, const uint8_t *src, size_t n) {
	(void)spi;
	for (size_t i = 0; i < n; ++i) {
		byte(src[i]);
	}
	return (int)n;
}

int spi_read_blocking(int spi, uint8_t tx, uint8_t *dst, size_t n) {
	(void)spi;
	for (size_t i = 0; i < n; ++i) {
		dst[i] = byte(tx);
	}
	return (int)n;
}

void gpio_put(unsigned pin, bool value) {
	CHECK_EQ(pin, BOARD_SD_CS_PIN);
	if (value && card.selected) {
		card.framed = 0;
		if (card.state == WRITE_MANY && !card.busy) {
			++card.wrong; // let go in an open CMD25
		}
		card.wrong += card.state == READ_MANY;
	}
	card.selected = !value;
}

// ---- the board

static void restart_board(void) {
	type = SDCARD_NONE;
	memset(&card_info, 0, sizeof card_info);
	slow_only = false;
	pins_ready = false;
	memset(&stream, 0, sizeof stream);
}

static void new_card(void) {
	free(card.data);
	memset(&card, 0, sizeof card);
	card.data = calloc(SECTORS, BLOCK);
	card.blocked = -1;
	card.stop_busy = 100;
	card.block_busy = 20;
	restart_board();
	CHECK_EQ(sdcard_disk_initialize(), 0);
	CHECK_EQ(card.wrong, 0);
}

// A card with high-speed mode.
static void new_fast_card(void) {
	new_card();
	card.has_fast = true;
	restart_board();
	CHECK_EQ(sdcard_disk_initialize(), 0);
}

static uint8_t *pattern(unsigned sectors, unsigned seed) {
	static uint8_t buf[16 * BLOCK];
	for (unsigned i = 0; i < sectors * BLOCK; ++i) {
		buf[i] = (uint8_t)(i * 7 + i / BLOCK + seed);
	}
	return buf;
}

static bool holds(uint32_t sector, unsigned sectors, unsigned seed) {
	return memcmp(card.data + sector * BLOCK, pattern(sectors, seed), sectors * BLOCK) == 0;
}

static void test_start(void) {
	new_card();
	CHECK_EQ(sdcard_type(), SDCARD_SDHC);
	CHECK_EQ(sdcard_blocks(), SECTORS);
}

// The clock is the fastest that the card, the board and clk_peri do.
static void test_speed(void) {
	new_card();
	CHECK(!card.fast && card.crc_on);
	CHECK_EQ(sdcard_hz(), 128000000 / 6);
	CHECK_EQ(spi_hz, 128000000 / 6);
	new_fast_card();
	CHECK(card.fast && card.crc_on);
	CHECK_EQ(sdcard_hz(), 32000000);
	CHECK_EQ(spi_hz, 32000000);
	CHECK_EQ(sdcard_blocks(), SECTORS);
	CHECK_EQ(card.wrong, 0);
}

static void check_slow(void) {
	CHECK(!card.fast);
	CHECK_EQ(sdcard_hz(), 128000000 / 6);
	CHECK_EQ(sdcard_disk_initialize(), 0); // for good
	CHECK(!card.fast);
	CHECK_EQ(card.wrong, 0);
}

// A bit wrong on the way at high speed is seen, the transfer done again at
// default speed, and nobody the worse for it.
static void test_fall_back(void) {
	static uint8_t got[16 * BLOCK];
	for (unsigned count = 1; count <= 16; count += 15) {
		new_fast_card();
		memcpy(card.data + 300 * BLOCK, pattern(count, 5), count * BLOCK);
		card.garble_out = count == 1 ? 1 : 7;
		CHECK_EQ(sdcard_disk_read(got, 300, count), RES_OK);
		CHECK(memcmp(got, pattern(count, 5), count * BLOCK) == 0);
		check_slow();
		new_fast_card();
		card.garble_in = count == 1 ? 1 : 7;
		CHECK_EQ(sdcard_disk_write(pattern(count, 6), 400, count), RES_OK);
		CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
		CHECK(holds(400, count, 6));
		check_slow();
	}
	// At default speed an error is an error, and another card in the slot
	// is not written to.
	new_fast_card();
	card.serial = 9;
	card.garble_in = 1;
	CHECK_EQ(sdcard_disk_write(pattern(1, 7), 500, 1), RES_ERROR);
	CHECK(!holds(500, 1, 7));
	CHECK_EQ(sdcard_disk_write(pattern(1, 7), 500, 1), RES_NOTRDY);
	CHECK_EQ(sdcard_disk_initialize(), 0);
	CHECK_EQ(sdcard_disk_write(pattern(1, 7), 500, 1), RES_OK);
	CHECK(holds(500, 1, 7));
}

// A block that was taken but never finished is lost: no second try hides it.
static void test_no_retry_when_stuck(void) {
	new_fast_card();
	card.block_busy = 3000000;
	CHECK_EQ(sdcard_disk_write(pattern(1, 1), 600, 1), RES_OK);
	CHECK_EQ(sdcard_disk_write(pattern(1, 2), 601, 1), RES_ERROR);
}

// Writes that follow each other are one command to the card (bd dlu), also a
// single block among them, until FatFs's sync.
static void test_one_stream(void) {
	new_card();
	for (unsigned i = 0; i < 100; ++i) {
		CHECK_EQ(sdcard_disk_write(pattern(2, i), 1000 + 2 * i, 2), RES_OK);
	}
	CHECK_EQ(sdcard_disk_write(pattern(1, 100), 1200, 1), RES_OK);
	CHECK_EQ(card.stops, 0);
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
	CHECK_EQ(card.cmd25, 1);
	CHECK_EQ(card.stops, 1);
	CHECK_EQ(card.cmd24, 0);
	for (unsigned i = 0; i < 100; ++i) {
		CHECK(holds(1000 + 2 * i, 2, i));
	}
	CHECK(holds(1200, 1, 100));
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK); // nothing open
	CHECK_EQ(card.stops, 1);
	CHECK_EQ(card.wrong, 0);
}

// Several blocks are one command, stopped after the last; a single one
// needs no stop. An error in the middle fails the read, and the next works.
static void test_reads(void) {
	new_card();
	CHECK_EQ(sdcard_disk_write(pattern(16, 1), 200, 16), RES_OK);
	static uint8_t got[16 * BLOCK];
	CHECK_EQ(sdcard_disk_read(got, 200, 16), RES_OK);
	CHECK(memcmp(got, pattern(16, 1), sizeof got) == 0);
	CHECK_EQ(card.cmd18, 1);
	CHECK_EQ(card.read_stops, 1);
	CHECK_EQ(card.reads, 0);
	memset(got, 0, sizeof got);
	CHECK_EQ(sdcard_disk_read(got, 200, 1), RES_OK);
	CHECK(memcmp(got, pattern(1, 1), BLOCK) == 0);
	CHECK_EQ(card.reads, 1);
	CHECK_EQ(card.cmd18, 1);
	card.read_fails = 3;
	CHECK_EQ(sdcard_disk_read(got, 200, 8), RES_ERROR);
	CHECK_EQ(card.read_stops, 2);
	CHECK_EQ(sdcard_disk_read(got, SECTORS - 2, 2), RES_OK); // the card's last
	CHECK_EQ(sdcard_disk_read(got, SECTORS, 2), RES_ERROR);
	CHECK_EQ(sdcard_disk_read(got, 208, 8), RES_OK);
	CHECK(memcmp(got, pattern(16, 1) + 8 * BLOCK, 8 * BLOCK) == 0);
	CHECK_EQ(card.wrong, 0);
}

// Anything else ends it first: a read, a write elsewhere, a new start.
static void test_stream_ends(void) {
	new_card();
	uint8_t got[2 * BLOCK];
	CHECK_EQ(sdcard_disk_write(pattern(2, 1), 10, 2), RES_OK);
	CHECK_EQ(sdcard_disk_read(got, 10, 2), RES_OK);
	CHECK(memcmp(got, pattern(2, 1), sizeof got) == 0);
	CHECK_EQ(card.stops, 1);
	CHECK_EQ(sdcard_disk_write(pattern(2, 2), 12, 2), RES_OK); // in sequence, but ended
	CHECK_EQ(sdcard_disk_write(pattern(2, 3), 50, 2), RES_OK);
	CHECK_EQ(card.cmd25, 3);
	CHECK_EQ(card.stops, 2);
	CHECK_EQ(sdcard_disk_write(pattern(1, 4), 7, 1), RES_OK);
	CHECK_EQ(card.cmd24, 1);
	CHECK_EQ(card.stops, 3);
	CHECK_EQ(sdcard_disk_write(pattern(1, 5), 9, 1), RES_OK); // single ones open none
	CHECK_EQ(card.cmd24, 2);
	CHECK_EQ(sdcard_disk_write(pattern(2, 6), 60, 2), RES_OK);
	CHECK_EQ(sdcard_disk_initialize(), 0);
	CHECK_EQ(card.stops, 4);
	CHECK(holds(12, 2, 2) && holds(50, 2, 3) && holds(7, 1, 4) && holds(9, 1, 5) && holds(60, 2, 6));
	CHECK_EQ(card.wrong, 0);
}

// A PC's or CP/M's disk is written a sector at a time (bd adn.24): the second
// in sequence opens a stream, and the third goes on in it.
static void test_single_sequence(void) {
	new_card();
	for (unsigned i = 0; i < 64; ++i) {
		CHECK_EQ(sdcard_disk_write(pattern(1, i), 500 + i, 1), RES_OK);
	}
	CHECK_EQ(card.cmd24, 1);
	CHECK_EQ(card.cmd25, 1);
	uint8_t got[BLOCK];
	CHECK_EQ(sdcard_disk_read(got, 563, 1), RES_OK); // the last, just written
	CHECK(memcmp(got, pattern(1, 63), BLOCK) == 0);
	CHECK_EQ(card.stops, 1);
	// After a read or a sync the sequence begins anew: one command is enough
	// for one sector.
	CHECK_EQ(sdcard_disk_write(pattern(1, 64), 564, 1), RES_OK);
	CHECK_EQ(card.cmd24, 2);
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
	CHECK_EQ(sdcard_disk_write(pattern(1, 65), 565, 1), RES_OK);
	CHECK_EQ(card.cmd24, 3);
	CHECK_EQ(card.cmd25, 1);
	for (unsigned i = 0; i < 66; ++i) {
		CHECK(holds(500 + i, 1, i));
	}
	CHECK_EQ(card.wrong, 0);
}

// A write returns while the card is still busy with its last block, and what
// comes next waits for it: another block, a command, a sync. One that never
// gets ready fails that.
static void test_busy_after(void) {
	new_card();
	card.block_busy = 20000; // bytes: the driver waits 500000
	uint64_t t = now_us;
	CHECK_EQ(sdcard_disk_write(pattern(1, 1), 700, 1), RES_OK);
	CHECK(now_us - t < 1000);
	t = now_us;
	CHECK_EQ(sdcard_disk_write(pattern(1, 2), 701, 1), RES_OK); // CMD25
	CHECK(now_us - t >= 20000 && now_us - t < 21000);
	t = now_us;
	CHECK_EQ(sdcard_disk_write(pattern(1, 3), 702, 1), RES_OK); // goes on in it
	CHECK(now_us - t >= 20000 && now_us - t < 21000);
	uint8_t got[BLOCK];
	CHECK_EQ(sdcard_disk_read(got, 702, 1), RES_OK);
	CHECK(memcmp(got, pattern(1, 3), BLOCK) == 0);
	CHECK_EQ(sdcard_disk_write(pattern(1, 4), 900, 1), RES_OK);
	CHECK_EQ(card.busy > 0, 1);
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
	CHECK_EQ(card.busy, 0);
	CHECK(holds(700, 1, 1) && holds(701, 1, 2) && holds(702, 1, 3) && holds(900, 1, 4));
	card.block_busy = 2000000;
	CHECK_EQ(sdcard_disk_write(pattern(1, 5), 901, 1), RES_OK);
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_ERROR);
	card.busy = 0;
	card.block_busy = 20;
	CHECK_EQ(sdcard_disk_write(pattern(2, 6), 902, 2), RES_OK);
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
	CHECK(holds(902, 2, 6));
	CHECK_EQ(card.wrong, 0);
}

// A block the card refuses fails that write; the next starts anew.
static void test_rejected(void) {
	new_card();
	card.reject = 1;
	card.accept = 3;
	CHECK_EQ(sdcard_disk_write(pattern(2, 1), 100, 2), RES_OK);
	CHECK_EQ(sdcard_disk_write(pattern(2, 2), 102, 2), RES_ERROR);
	CHECK_EQ(card.stops, 1);
	CHECK_EQ(sdcard_disk_write(pattern(2, 3), 104, 2), RES_OK);
	CHECK_EQ(card.cmd25, 2);
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
	CHECK(holds(100, 2, 1) && holds(104, 2, 3));
	CHECK_EQ(card.wrong, 0);
}

// A card that does not finish the stream: the sync says so, also when a
// read came first; once.
static void test_stuck_end(void) {
	new_card();
	CHECK_EQ(sdcard_disk_write(pattern(2, 1), 100, 2), RES_OK);
	card.stop_busy = 600000; // longer than the driver waits
	uint8_t got[BLOCK];
	sdcard_disk_read(got, 5, 1);
	card.stop_busy = 100;
	busy_wait_ms(1000);
	card.busy = 0;
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_ERROR);
	CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
}

// The board restarted in the middle of a CMD25, between blocks and inside
// one, and the card not: it is found all the same.
static void test_restart_in_stream(void) {
	for (unsigned sent = 0; sent < BLOCK + 2; sent += 171) {
		new_card();
		CHECK_EQ(sdcard_disk_write(pattern(2, 1), 100, 2), RES_OK);
		if (sent) {
			byte(TOKEN_START_MULTI);
			for (unsigned i = 1; i < sent; ++i) {
				byte(0x55);
			}
		}
		restart_board();
		CHECK_EQ(sdcard_disk_initialize(), 0);
		CHECK_EQ(sdcard_type(), SDCARD_SDHC);
		CHECK(holds(100, 2, 1));
		card.wrong = 0; // the first try's commands were data to it
		CHECK_EQ(sdcard_disk_write(pattern(2, 9), 200, 2), RES_OK);
		CHECK_EQ(sdcard_disk_ioctl(CTRL_SYNC, NULL), RES_OK);
		CHECK(holds(200, 2, 9));
		CHECK_EQ(card.wrong, 0);
	}
}

// ---- FatFs on it

DSTATUS disk_status(BYTE pdrv) {
	return pdrv ? STA_NOINIT : sdcard_disk_status();
}
DSTATUS disk_initialize(BYTE pdrv) {
	return pdrv ? STA_NOINIT : sdcard_disk_initialize();
}
DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
	return pdrv ? RES_NOTRDY : sdcard_disk_read(buff, sector, count);
}
DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
	return pdrv ? RES_NOTRDY : sdcard_disk_write(buff, sector, count);
}
DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
	return pdrv ? RES_NOTRDY : sdcard_disk_ioctl(cmd, buff);
}
DWORD get_fattime(void) {
	return (DWORD)(2026 - 1980) << 25 | 1u << 21 | 1u << 16;
}

// 8 MB written 1 KB at a time, as a disk is installed (diskimg.c), takes a
// handful of write commands, not 8192; and reads back.
static void test_big_file(void) {
	new_card();
	static FATFS fs;
	static FIL f;
	static uint8_t work[4096];
	const MKFS_PARM opt = {.fmt = FM_ANY, .au_size = 32768};
	CHECK_EQ(f_mkfs("", &opt, work, sizeof work), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	CHECK_EQ(f_open(&f, "BIG.DSK", FA_WRITE | FA_CREATE_NEW), FR_OK);
	CHECK_EQ(f_expand(&f, 8 << 20, 0), FR_OK);
	card.cmd24 = card.cmd25 = card.stops = 0;
	UINT n;
	bool ok = true;
	for (unsigned i = 0; i < 8192; ++i) {
		ok = f_write(&f, pattern(2, i), 1024, &n) == FR_OK && n == 1024 && ok;
	}
	CHECK(ok);
	CHECK_EQ(f_close(&f), FR_OK);
	printf("8 MB in 1 KB writes: %u multi-block and %u single-block commands\n", card.cmd25, card.cmd24);
	CHECK(card.cmd25 + card.cmd24 < 20);
	CHECK_EQ(card.cmd25, card.stops);
	CHECK_EQ(f_open(&f, "BIG.DSK", FA_READ), FR_OK);
	static uint8_t got[1024];
	for (unsigned i = 0; i < 8192; ++i) {
		ok = f_read(&f, got, sizeof got, &n) == FR_OK && n == sizeof got && memcmp(got, pattern(2, i), n) == 0 && ok;
	}
	CHECK(ok);
	f_close(&f);
	f_unmount("");
	CHECK_EQ(card.wrong, 0);
}

int main(void) {
	RUN(test_start);
	RUN(test_speed);
	RUN(test_fall_back);
	RUN(test_no_retry_when_stuck);
	RUN(test_one_stream);
	RUN(test_reads);
	RUN(test_stream_ends);
	RUN(test_single_sequence);
	RUN(test_busy_after);
	RUN(test_rejected);
	RUN(test_stuck_end);
	RUN(test_restart_in_stream);
	RUN(test_big_file);
	free(card.data);
	return tests_done();
}
