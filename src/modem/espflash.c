#include "espflash.h"

#include <stdio.h>
#include <string.h>

// The loader's commands (esptool's ESPLoader).
#define CMD_FLASH_BEGIN 0x02
#define CMD_FLASH_DATA 0x03
#define CMD_SYNC 0x08
#define CMD_READ_REG 0x0a
#define CMD_SPI_SET_PARAMS 0x0b
#define CMD_SPI_ATTACH 0x0d
#define CMD_CHANGE_BAUDRATE 0x0f
#define CMD_SPI_FLASH_MD5 0x13
#define CMD_GET_SECURITY_INFO 0x14

#define SLIP_END 0xc0
#define SLIP_ESC 0xdb
#define SLIP_ESC_END 0xdc
#define SLIP_ESC_ESC 0xdd

#define CHECKSUM_SEED 0xef

enum {
	ST_RESET,   // BOOT and RST low
	ST_BOOT,    // RST released, BOOT still low while the ROM looks
	ST_SYNC,    // SYNC sent, a reply awaited
	ST_SETTLE,  // the ROM's further SYNC replies go by
	ST_DETECT,  // READ_REG of the chip's magic number
	ST_SECINFO, // GET_SECURITY_INFO: the chip id, for a magic number not in our list
	ST_ATTACH,  // C3: SPI_ATTACH
	ST_PARAMS,  // C3: SPI_SET_PARAMS, the flash's size
	ST_BAUD,    // C3: CHANGE_BAUDRATE
	ST_SETTLE_BAUD, // ... the ROM moving to the new rate
	ST_IDLE,    // in the loader, between parts
	ST_BEGIN,   // FLASH_BEGIN: the part's sectors being erased
	ST_DATA,    // a block awaited from the owner
	ST_WRITE,   // FLASH_DATA sent
	ST_MD5,     // C3: SPI_FLASH_MD5 of the part just written
	ST_STOPPED, // done or failed
};

static void put32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)v;
	p[1] = (uint8_t)(v >> 8);
	p[2] = (uint8_t)(v >> 16);
	p[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *p) {
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void to_step(espflash_t *f, uint8_t step, uint32_t now) {
	f->step = step;
	f->since = now;
}

// Bytes SLIP-escaped onto the line, a few at a time.
static void send_escaped(espflash_t *f, const uint8_t *data, size_t len) {
	uint8_t out[64];
	size_t n = 0;
	for (size_t i = 0; i < len; ++i) {
		if (n + 2 > sizeof out) {
			f->io.send(f->io.ctx, out, n);
			n = 0;
		}
		if (data[i] == SLIP_END) {
			out[n++] = SLIP_ESC;
			out[n++] = SLIP_ESC_END;
		} else if (data[i] == SLIP_ESC) {
			out[n++] = SLIP_ESC;
			out[n++] = SLIP_ESC_ESC;
		} else {
			out[n++] = data[i];
		}
	}
	if (n) {
		f->io.send(f->io.ctx, out, n);
	}
}

// A command: direction 0, the command, the data's size, the checksum
// (FLASH_DATA's: of its block), then the data and, for FLASH_DATA, the block.
static void command(espflash_t *f, uint8_t cmd, const uint8_t *data, size_t len, const uint8_t *block,
	size_t block_len, uint32_t timeout, uint32_t now) {
	uint8_t head[8] = {0, cmd, (uint8_t)(len + block_len), (uint8_t)((len + block_len) >> 8)};
	uint32_t sum = CHECKSUM_SEED;
	for (size_t i = 0; i < block_len; ++i) {
		sum ^= block[i];
	}
	put32(head + 4, block ? sum : 0);
	static const uint8_t end = SLIP_END;
	f->io.send(f->io.ctx, &end, 1);
	send_escaped(f, head, sizeof head);
	send_escaped(f, data, len);
	if (block) {
		send_escaped(f, block, block_len);
	}
	f->io.send(f->io.ctx, &end, 1);
	f->waiting = cmd;
	f->timeout = timeout;
	f->since = now;
}

static void send_sync(espflash_t *f, uint32_t now) {
	uint8_t data[36] = {0x07, 0x07, 0x12, 0x20};
	memset(data + 4, 0x55, 32);
	command(f, CMD_SYNC, data, sizeof data, NULL, 0, ESPFLASH_SYNC_MS, now);
}

// The magic numbers at ESPFLASH_ESP8266_MAGIC_REG on the C3's revisions
// (esptool's ESP32C3ROM.CHIP_DETECT_MAGIC_VALUE).
static bool espflash_c3_magic(uint32_t magic) {
	return magic == 0x6921506fu || magic == 0x1b31506fu || magic == 0x4881606fu || magic == 0x4361606fu;
}

const char *espflash_chip_name(espflash_chip_t chip) {
	switch (chip) {
	case ESPFLASH_CHIP_ESP8266: return "ESP8266";
	case ESPFLASH_CHIP_ESP32C3: return "ESP32-C3";
	default: return "?";
	}
}

static void fail(espflash_t *f, const char *problem) {
	f->problem = problem;
	f->state = ESPFLASH_FAILED;
	f->step = ST_STOPPED;
	f->waiting = 0;
	f->io.hold_boot(f->io.ctx, false);
	f->io.hold_reset(f->io.ctx, false);
}

void espflash_init(espflash_t *f, const espflash_io_t *io) {
	*f = (espflash_t){.io = *io};
}

// A problem with a number in it.
static void fail_number(espflash_t *f, const char *format, uint32_t value) {
	snprintf(f->problem_text, sizeof f->problem_text, format, (unsigned long)value);
	fail(f, f->problem_text);
}

static void reset_into_loader(espflash_t *f, uint32_t now) {
	f->state = ESPFLASH_CONNECTING;
	f->chip = ESPFLASH_CHIP_UNKNOWN;
	f->refusal = 0;
	f->locked = false;
	f->tries = 0;
	f->waiting = 0;
	f->rx_in = false;
	f->io.hold_boot(f->io.ctx, true);
	f->io.hold_reset(f->io.ctx, true);
	to_step(f, ST_RESET, now);
}

void espflash_start(espflash_t *f, uint32_t total, uint32_t flash_size, uint32_t now_ms) {
	f->flash_size = flash_size;
	f->attempt = 0;
	f->problem = NULL;
	f->written = 0;
	f->no_read_back = false;
	f->total = total;
	f->fill = 0;
	f->block_ready = false;
	f->part_left = 0;
	reset_into_loader(f, now_ms);
}

// The ESP8266 ROM's erase routine erases more than it is asked for: ask
// for less (esptool's ESP8266ROM.get_erase_size).
uint32_t espflash_erase_size(uint32_t offset, uint32_t size) {
	const uint32_t per_block = 16;
	uint32_t sectors = (size + ESPFLASH_SECTOR - 1) / ESPFLASH_SECTOR;
	uint32_t start = offset / ESPFLASH_SECTOR;
	uint32_t head = per_block - start % per_block;
	if (sectors < head) {
		head = sectors;
	}
	if (sectors < 2 * head) {
		return (sectors + 1) / 2 * ESPFLASH_SECTOR;
	}
	return (sectors - head) * ESPFLASH_SECTOR;
}

void espflash_part(espflash_t *f, uint32_t address, uint32_t length, uint32_t now_ms) {
	if (f->state != ESPFLASH_READY) {
		fail(f, "a part came while busy");
		return;
	}
	f->state = ESPFLASH_WRITING;
	f->part_address = address;
	f->part_left = f->part_length = length;
	md5_init(&f->md5);
	f->seq = 0;
	f->blocks = (length + ESPFLASH_BLOCK - 1) / ESPFLASH_BLOCK;
	f->fill = 0;
	f->block_ready = false;
	// The ESP8266's ROM: four words, an erase size worked around; the
	// C3's: what is asked, and a fifth word (not encrypted).
	bool c3 = f->chip == ESPFLASH_CHIP_ESP32C3;
	uint8_t data[20];
	put32(data, c3 ? length : espflash_erase_size(address, length));
	put32(data + 4, f->blocks);
	put32(data + 8, ESPFLASH_BLOCK);
	put32(data + 12, address);
	put32(data + 16, 0);
	uint32_t erase_ms = (uint32_t)((uint64_t)length * ESPFLASH_ERASE_MS_PER_MB / 0x100000);
	to_step(f, ST_BEGIN, now_ms);
	command(f, CMD_FLASH_BEGIN, data, c3 ? 20 : 16, NULL, 0,
		erase_ms > ESPFLASH_ERASE_MIN_MS ? erase_ms : ESPFLASH_ERASE_MIN_MS, now_ms);
}

size_t espflash_room(const espflash_t *f) {
	if (f->state == ESPFLASH_READY) {
		return 1; // the next part's header a byte at a time: its data must not come before espflash_part
	}
	if (f->state != ESPFLASH_WRITING || f->block_ready) {
		return 0;
	}
	uint32_t room = ESPFLASH_BLOCK - f->fill;
	return room < f->part_left ? room : f->part_left;
}

void espflash_data(espflash_t *f, const uint8_t *data, size_t len, uint32_t now_ms) {
	(void)now_ms;
	if (len > espflash_room(f) || f->state != ESPFLASH_WRITING) {
		fail(f, "more data than room");
		return;
	}
	memcpy(f->block + f->fill, data, len);
	md5_update(&f->md5, data, len);
	f->fill += (uint32_t)len;
	f->part_left -= (uint32_t)len;
	if (f->fill == ESPFLASH_BLOCK || f->part_left == 0) {
		memset(f->block + f->fill, 0xff, ESPFLASH_BLOCK - f->fill); // the last block padded
		f->block_ready = true;
	}
}

static void send_block(espflash_t *f, uint32_t now) {
	uint8_t data[16];
	put32(data, ESPFLASH_BLOCK);
	put32(data + 4, f->seq);
	put32(data + 8, 0);
	put32(data + 12, 0);
	to_step(f, ST_WRITE, now);
	command(f, CMD_FLASH_DATA, data, sizeof data, f->block, ESPFLASH_BLOCK, ESPFLASH_DATA_MS, now);
}

void espflash_finish(espflash_t *f, uint32_t now_ms) {
	(void)now_ms;
	if (f->state != ESPFLASH_READY) {
		fail(f, "finished while busy");
		return;
	}
	// BOOT high: the owner's next reset (the modem's start-up) runs the
	// new image.
	f->io.hold_boot(f->io.ctx, false);
	f->state = ESPFLASH_DONE;
	f->step = ST_STOPPED;
}

void espflash_abort(espflash_t *f, const char *problem) {
	if (f->state != ESPFLASH_DONE) {
		fail(f, problem);
	}
}

static void ready(espflash_t *f, uint32_t now) {
	f->state = ESPFLASH_READY;
	to_step(f, ST_IDLE, now);
}

// The C3's set-up after it is found: the flash attached and sized, the rate
// raised, then ready.
static void c3_attach(espflash_t *f, uint32_t now) {
	f->chip = ESPFLASH_CHIP_ESP32C3;
	uint8_t data[8] = {0}; // the default SPI pins; the ROM's form has a second word
	to_step(f, ST_ATTACH, now);
	command(f, CMD_SPI_ATTACH, data, sizeof data, NULL, 0, ESPFLASH_REPLY_MS, now);
}

static void c3_params(espflash_t *f, uint32_t now) {
	uint8_t data[24];
	put32(data, 0);              // flash id
	put32(data + 4, f->flash_size);
	put32(data + 8, 0x10000);    // block
	put32(data + 12, ESPFLASH_SECTOR);
	put32(data + 16, 0x100);     // page
	put32(data + 20, 0xffff);    // status mask
	to_step(f, ST_PARAMS, now);
	command(f, CMD_SPI_SET_PARAMS, data, sizeof data, NULL, 0, ESPFLASH_REPLY_MS, now);
}

static void c3_baud(espflash_t *f, uint32_t now) {
	if (ESPFLASH_C3_BAUD == ESPFLASH_BAUD) {
		ready(f, now);
		return;
	}
	uint8_t data[8];
	put32(data, ESPFLASH_C3_BAUD);
	put32(data + 4, 0); // the old rate: the stub's; the ROM's is 0
	to_step(f, ST_BAUD, now);
	command(f, CMD_CHANGE_BAUDRATE, data, sizeof data, NULL, 0, ESPFLASH_REPLY_MS, now);
}

static void c3_md5(espflash_t *f, uint32_t now) {
	uint8_t data[16];
	put32(data, f->part_address);
	put32(data + 4, f->part_length);
	put32(data + 8, 0);
	put32(data + 12, 0);
	uint32_t ms = (uint32_t)((uint64_t)f->part_length * ESPFLASH_MD5_MS_PER_MB / 0x100000);
	to_step(f, ST_MD5, now);
	command(f, CMD_SPI_FLASH_MD5, data, sizeof data, NULL, 0, ms > ESPFLASH_MD5_MIN_MS ? ms : ESPFLASH_MD5_MIN_MS, now);
}

static int hex_digit(uint8_t c) {
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	c |= 0x20;
	return c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// SPI_FLASH_MD5's answer (the ROM's 32 hex digits, a stub's 16 bytes)
// against what was sent.
static bool md5_matches(espflash_t *f, const uint8_t *answer, unsigned len) {
	uint8_t digest[MD5_DIGEST];
	md5_final(&f->md5, digest);
	if (len == MD5_DIGEST) {
		return memcmp(answer, digest, MD5_DIGEST) == 0;
	}
	if (len != 2 * MD5_DIGEST) {
		return false;
	}
	for (unsigned i = 0; i < MD5_DIGEST; ++i) {
		int hi = hex_digit(answer[2 * i]), lo = hex_digit(answer[2 * i + 1]);
		if (hi < 0 || lo < 0 || (uint8_t)(hi << 4 | lo) != digest[i]) {
			return false;
		}
	}
	return true;
}

// The chip by its id: a newer revision, or a loader that refuses READ_REG (the
// ESP8266's ROM has no such command, nor the original ESP32's).
static void ask_chip_id(espflash_t *f, uint32_t now) {
	to_step(f, ST_SECINFO, now);
	command(f, CMD_GET_SECURITY_INFO, NULL, 0, NULL, 0, ESPFLASH_REPLY_MS, now);
}

#define ERROR_INVALID 0x05 // the ROM's: a command it does not know, or has locked
#define SECURE_BOOT 0x01   // GET_SECURITY_INFO's flags
#define SECURE_DOWNLOAD 0x04

// Status bytes that say no, and the ROM's error code (5: a command it does not
// know or have, 6: it failed, 7: a bad checksum). Before the chip is known
// nothing is erased, and the line may have garbled the command: from the reset
// again, ESPFLASH_ATTEMPTS times.
static void refused(espflash_t *f, uint8_t error, uint32_t now) {
	switch (f->step) {
	case ST_DETECT:
		f->refusal = error ? error : 0xff;
		ask_chip_id(f, now);
		break;
	case ST_SECINFO:
		if (!f->refusal) {
			fail_number(f, "not a chip we know (its magic number 0x%08lx)", f->magic);
		} else if (++f->attempt < ESPFLASH_ATTEMPTS) {
			reset_into_loader(f, now);
		} else {
			fail_number(f, "the loader refused to name its chip: error 0x%02lx", f->refusal);
		}
		break;
	case ST_SYNC:
		if (++f->attempt < ESPFLASH_ATTEMPTS) {
			reset_into_loader(f, now);
		} else {
			fail_number(f, "the loader refused SYNC: error 0x%02lx", error);
		}
		break;
	case ST_ATTACH:
	case ST_PARAMS:
		fail_number(f, "the loader could not attach the flash: error 0x%02lx", error);
		break;
	case ST_BAUD:
		fail_number(f, "the loader refused the faster rate: error 0x%02lx", error);
		break;
	case ST_BEGIN:
		fail_number(f, "the loader refused to erase: error 0x%02lx", error);
		break;
	case ST_WRITE:
		fail_number(f, "the loader refused a block (its checksum?): error 0x%02lx", error);
		break;
	default: // ST_MD5
		if (f->locked && error == ERROR_INVALID) { // it has no such command: written all the same
			f->no_read_back = true;
			ready(f, now);
			break;
		}
		fail_number(f, "the loader could not read the flash back: error 0x%02lx", error);
		break;
	}
}

// A whole reply from the ROM: direction 1, the command, the data's size,
// a value (READ_REG's), the data, which ends in the status bytes: the
// status and the error code, then (ESP32 ROMs) two reserved. Before the
// chip is known the replies are status only, so their size tells.
static void reply(espflash_t *f, uint32_t now) {
	// Nothing awaited is no command 0: the ROM answers a frame it could not
	// make out (one begun before it had our rate) with an error for that (bd fus).
	if (f->rx_over || f->rx_len < 10 || f->rx[0] != 1 || !f->waiting || f->rx[1] != f->waiting) {
		return; // noise, another SYNC reply, or not ours
	}
	unsigned size = f->rx[2] | (unsigned)f->rx[3] << 8;
	unsigned n = f->chip == ESPFLASH_CHIP_ESP8266 ? 2 : f->chip == ESPFLASH_CHIP_ESP32C3 ? 4 : size >= 4 ? 4 : 2;
	if (size < n || 8u + size > f->rx_len) {
		return;
	}
	uint32_t value = get32(f->rx + 4);
	const uint8_t *data = f->rx + 8;
	unsigned len = size - n; // the data before the status bytes
	uint8_t status = data[len];
	f->waiting = 0;
	if (status) {
		refused(f, data[len + 1], now);
		return;
	}
	switch (f->step) {
	case ST_SYNC:
		to_step(f, ST_SETTLE, now);
		break;
	case ST_DETECT:
		f->magic = value;
		if (value == ESPFLASH_ESP8266_MAGIC) {
			f->chip = ESPFLASH_CHIP_ESP8266;
			ready(f, now);
		} else if (espflash_c3_magic(value)) {
			c3_attach(f, now);
		} else {
			ask_chip_id(f, now);
		}
		break;
	case ST_SECINFO:
		// flags u32, crypt count u8, key purposes [7], chip id u32, api u32
		if (len >= 16 && get32(data + 12) == ESPFLASH_ESP32C3_CHIP_ID &&
			(get32(data) & SECURE_BOOT || __builtin_popcount(data[4]) & 1)) {
			fail(f, "the chip is locked to its maker's firmware");
			return;
		}
		if (len >= 16 && get32(data + 12) == ESPFLASH_ESP32C3_CHIP_ID) {
			f->locked = get32(data) & SECURE_DOWNLOAD;
			c3_attach(f, now);
		} else if (len >= 16) {
			fail_number(f, "not a chip we know (chip id %lu)", get32(data + 12));
		} else {
			fail_number(f, "not a chip we know (its magic number 0x%08lx)", f->magic);
		}
		break;
	case ST_ATTACH:
		c3_params(f, now);
		break;
	case ST_PARAMS:
		c3_baud(f, now);
		break;
	case ST_BAUD:
		// The ROM answered at the old rate and moves now.
		f->io.set_baud(f->io.ctx, ESPFLASH_C3_BAUD);
		to_step(f, ST_SETTLE_BAUD, now);
		break;
	case ST_BEGIN:
		to_step(f, ST_DATA, now);
		break;
	case ST_WRITE:
		f->written += f->fill;
		++f->seq;
		f->fill = 0;
		f->block_ready = false;
		if (f->part_left == 0 && f->seq == f->blocks) {
			if (f->chip == ESPFLASH_CHIP_ESP32C3) {
				c3_md5(f, now);
			} else {
				ready(f, now);
			}
		} else {
			to_step(f, ST_DATA, now);
		}
		break;
	case ST_MD5:
		if (!md5_matches(f, data, len)) {
			fail(f, "the flash reads back wrong (MD5)");
			return;
		}
		ready(f, now);
		break;
	default:
		break;
	}
}

void espflash_feed(espflash_t *f, uint8_t c, uint32_t now_ms) {
	if (c == SLIP_END) {
		if (f->rx_in && f->rx_len) {
			reply(f, now_ms);
		}
		// Every END starts a frame (an END ends one too): bytes outside
		// frames, such as the ROM's boot text, are dropped.
		f->rx_in = true;
		f->rx_len = 0;
		f->rx_esc = f->rx_over = false;
		return;
	}
	if (!f->rx_in) {
		return;
	}
	if (f->rx_esc) {
		f->rx_esc = false;
		c = c == SLIP_ESC_END ? SLIP_END : c == SLIP_ESC_ESC ? SLIP_ESC : c;
	} else if (c == SLIP_ESC) {
		f->rx_esc = true;
		return;
	}
	if (f->rx_len < sizeof f->rx) {
		f->rx[f->rx_len++] = c;
	} else {
		f->rx_over = true;
	}
}

void espflash_poll(espflash_t *f, uint32_t now_ms) {
	uint32_t elapsed = now_ms - f->since;
	switch (f->step) {
	case ST_RESET:
		if (f->state == ESPFLASH_CONNECTING && elapsed >= ESPFLASH_RESET_MS) {
			f->io.hold_reset(f->io.ctx, false); // BOOT stays low while the ROM starts
			to_step(f, ST_BOOT, now_ms);
		}
		break;
	case ST_BOOT:
		if (elapsed >= ESPFLASH_BOOT_MS) {
			f->io.hold_boot(f->io.ctx, false);
			f->io.set_baud(f->io.ctx, ESPFLASH_BAUD);
			to_step(f, ST_SYNC, now_ms);
			send_sync(f, now_ms);
		}
		break;
	case ST_SYNC:
		if (f->waiting && elapsed >= f->timeout) {
			if (++f->tries < ESPFLASH_SYNC_TRIES) {
				send_sync(f, now_ms);
			} else if (++f->attempt < ESPFLASH_ATTEMPTS) {
				reset_into_loader(f, now_ms);
			} else {
				fail(f, "no answer from the loader (BOOT and RST wired? the module powered?)");
			}
		}
		break;
	case ST_SETTLE:
		if (elapsed >= ESPFLASH_SYNC_SETTLE_MS) {
			uint8_t data[4];
			put32(data, ESPFLASH_ESP8266_MAGIC_REG);
			to_step(f, ST_DETECT, now_ms);
			command(f, CMD_READ_REG, data, sizeof data, NULL, 0, ESPFLASH_REPLY_MS, now_ms);
		}
		break;
	case ST_DETECT:
	case ST_SECINFO:
	case ST_ATTACH:
	case ST_PARAMS:
	case ST_BAUD:
	case ST_BEGIN:
	case ST_WRITE:
	case ST_MD5:
		if (f->waiting && elapsed >= f->timeout) {
			if ((f->step == ST_DETECT || f->step == ST_SECINFO) && ++f->attempt < ESPFLASH_ATTEMPTS) {
				reset_into_loader(f, now_ms); // nothing is erased yet
				break;
			}
			fail(f, f->step == ST_DETECT ? "no answer to READ_REG" :
				f->step == ST_SECINFO ? "no answer to GET_SECURITY_INFO" :
				f->step == ST_ATTACH || f->step == ST_PARAMS ? "no answer attaching the flash" :
				f->step == ST_BAUD ? "no answer to the faster rate" :
				f->step == ST_BEGIN ? "the erase took too long" :
				f->step == ST_MD5 ? "no answer to the MD5 check" : "no answer to a block");
		}
		break;
	case ST_SETTLE_BAUD:
		if (elapsed >= ESPFLASH_BAUD_SETTLE_MS) {
			f->rx_in = false; // whatever came while the rates differed
			ready(f, now_ms);
		}
		break;
	case ST_DATA:
		if (f->block_ready) {
			send_block(f, now_ms);
		}
		break;
	default:
		break;
	}
}

const char *espflash_step_name(const espflash_t *f) {
	switch (f->state) {
	case ESPFLASH_IDLE: return "idle";
	case ESPFLASH_DONE: return "written";
	case ESPFLASH_FAILED: return "failed";
	case ESPFLASH_READY: return "in the loader";
	default: break;
	}
	switch (f->step) {
	case ST_RESET:
	case ST_BOOT: return "resetting into the loader";
	case ST_SYNC:
	case ST_SETTLE: return "connecting";
	case ST_DETECT:
	case ST_SECINFO: return "checking the chip";
	case ST_ATTACH:
	case ST_PARAMS: return "attaching the flash";
	case ST_BAUD:
	case ST_SETTLE_BAUD: return "speeding up";
	case ST_BEGIN: return "erasing";
	case ST_MD5: return "checking (MD5)";
	default: return "writing";
	}
}
