// What the registers and commands do follows xtrs's trs_hard.c (Copyright (c)
// 2000-2020, Timothy P. Mann, MIT-style license: docs/licenses/xtrs.txt).
// Where FreHD's (Frederic Vecoven's trs_hard.c and interrupt.asm, GPL-3.0: none
// of its code is here) does otherwise it is as FreHD's: cylinders of 10 bits,
// the data request gone after a sector's last byte, and the WD1002's test
// command.

#include "trs80_hard.h"

#include <string.h>

#include "drives.h"
#include "trs80.h"

#define CMD_RESTORE 0x10
#define CMD_READ 0x20
#define CMD_WRITE 0x30
#define CMD_VERIFY 0x40
#define CMD_FORMAT 0x50
#define CMD_INIT 0x60
#define CMD_SEEK 0x70
#define CMD_TEST 0x90
#define CMD_MULTIPLE 0x04 // read and write: more than one sector

#define CONTROL_RESET 0x10

#define SECTOR_SIZE 256u
#define DONE (HARD_ST_READY | HARD_ST_SEEK_DONE)

static struct {
	uint8_t control, error, count, sector, sdh, status;
	uint16_t cylinder;
	bool frehd;    // the status is there without a hard disk
	bool writing;  // the transfer under way, while the status has DRQ
	unsigned at;   // its next byte
	uint8_t buf[SECTOR_SIZE];
} h;

// Mounted read only: as of which of its drive's mounts.
static struct {
	bool on;
	uint8_t mounts;
} held[TRS80_HARD_DRIVES];

void trs80_hard_reset(void) {
	memset(&h, 0, sizeof h);
}

unsigned trs80_hard_drive(unsigned n) {
	const unsigned d = drives_of_unit(TRS80_HARD_UNIT + n);
	return drives_format(d) ? d : DRIVES;
}

void trs80_hard_status(uint8_t status) {
	h.frehd = true;
	h.status = status;
	h.at = 0;
	h.writing = false;
}

static uint8_t writes;

unsigned trs80_hard_selected(void) {
	return h.sdh >> 3 & 3;
}

void trs80_hard_protect(unsigned n, bool on) {
	held[n].on = on;
	held[n].mounts = drives_mounts(trs80_hard_drive(n));
}

bool trs80_hard_protected(unsigned n) {
	const unsigned d = trs80_hard_drive(n);
	return drives_read_only(d) || (held[n].on && d < DRIVES && held[n].mounts == drives_mounts(d));
}

uint8_t trs80_hard_writes(void) {
	return writes;
}

static bool present(void) {
	for (unsigned n = 0; n < TRS80_HARD_DRIVES; ++n) {
		if (trs80_hard_drive(n) < DRIVES) {
			return true;
		}
	}
	return false;
}

static uint8_t protections(void) {
	uint8_t bits = 0;
	for (unsigned n = 0; n < TRS80_HARD_DRIVES; ++n) {
		if (trs80_hard_protected(n)) {
			bits |= (uint8_t)(0x80 >> n | 0x02);
		}
	}
	return bits;
}

static void fail(uint8_t error) {
	h.status = DONE | HARD_ST_ERROR;
	h.error = error;
}

// The sector the registers name: its drive and its number there, false with
// the error set if there is none. Sectors are numbered from 0, or from 1, when
// the last one's number is the first one's otherwise.
static bool find(unsigned *d, uint32_t *lba) {
	drives_hdv_t k;
	*d = trs80_hard_drive(trs80_hard_selected());
	const unsigned head = h.sdh & 7;
	if (h.sdh & 0x60 || !drives_hdv(*d, &k) || head >= k.heads || h.sector > k.sectors) {
		fail(HARD_ERR_NOT_FOUND);
		return false;
	}
	*lba = ((uint32_t)h.cylinder * k.heads + head) * k.sectors + h.sector % k.sectors;
	if (*lba >= drives_sectors(*d)) {
		fail(HARD_ERR_NOT_FOUND);
		return false;
	}
	return true;
}

static void transferred(uint8_t status) {
	if (status == DRIVES_ST_OK) {
		h.status = DONE;
	} else {
		fail(HARD_ERR_DATA);
	}
}

static bool command(uint8_t c) {
	unsigned d;
	uint32_t lba;
	h.error = 0;
	h.status = DONE;
	h.at = 0;
	h.writing = false;
	switch (c & 0xf0) {
	case CMD_RESTORE:
		h.cylinder = 0;
		break;
	case CMD_READ:
		if (c & CMD_MULTIPLE) {
			fail(HARD_ERR_ABORTED);
		} else if (find(&d, &lba)) {
			transferred(drives_read_lba(d, lba, 1, h.buf));
			if (!(h.status & HARD_ST_ERROR)) {
				h.status |= HARD_ST_DRQ;
			}
			return true;
		}
		break;
	case CMD_WRITE:
		if (c & CMD_MULTIPLE) {
			fail(HARD_ERR_ABORTED);
		} else {
			h.writing = true;
			h.status |= HARD_ST_DRQ;
		}
		break;
	case CMD_VERIFY:
	case CMD_SEEK:
		find(&d, &lba);
		break;
	case CMD_TEST:
		h.status = HARD_ST_READY;
		break;
	case CMD_FORMAT: // a track's sectors are always there
	case CMD_INIT:
	default:
		break;
	}
	return false;
}

static uint8_t data_in(void) {
	if (!(h.status & HARD_ST_DRQ) || h.writing) {
		return h.buf[SECTOR_SIZE - 1];
	}
	const uint8_t data = h.buf[h.at++];
	if (h.at == SECTOR_SIZE) {
		h.status = DONE;
	}
	return data;
}

static bool data_out(uint8_t data) {
	if (!(h.status & HARD_ST_DRQ) || !h.writing) {
		return false;
	}
	h.buf[h.at++] = data;
	if (h.at < SECTOR_SIZE) {
		return false;
	}
	unsigned d;
	uint32_t lba;
	h.writing = false;
	++writes;
	if (find(&d, &lba)) {
		transferred(trs80_hard_protected(trs80_hard_selected()) ? DRIVES_ST_WRITE : drives_write_lba(d, lba, 1, h.buf));
	}
	return true;
}

uint8_t trs80_hard_in(unsigned reg) {
	if (reg == HARD_DATA && h.status & HARD_ST_DRQ) { // the quick way
		return data_in();
	}
	if (!present() && !(h.frehd && reg == HARD_STATUS)) {
		return 0xff;
	}
	switch (reg) {
	case HARD_PROTECT:
		return protections();
	case HARD_CONTROL:
		return h.control;
	case HARD_DATA:
		return data_in();
	case HARD_ERROR:
		return h.error;
	case HARD_COUNT:
		return h.count;
	case HARD_SECTOR:
		return h.sector;
	case HARD_CYLINDER:
		return (uint8_t)h.cylinder;
	case HARD_CYLINDER + 1:
		return (uint8_t)(h.cylinder >> 8);
	case HARD_SDH:
		return h.sdh;
	case HARD_STATUS:
		return h.status;
	default:
		return 0xff;
	}
}

bool trs80_hard_out(unsigned reg, uint8_t data) {
	switch (reg) {
	case HARD_CONTROL:
		if (data & CONTROL_RESET) {
			const bool frehd = h.frehd;
			trs80_hard_reset();
			h.frehd = frehd;
		}
		h.control = data;
		h.status = DONE;
		break;
	case HARD_DATA:
		return data_out(data);
	case HARD_COUNT:
		h.count = data;
		break;
	case HARD_SECTOR:
		h.sector = data;
		break;
	case HARD_CYLINDER:
		h.cylinder = (uint16_t)((h.cylinder & 0x300) | data);
		break;
	case HARD_CYLINDER + 1:
		h.cylinder = (uint16_t)((h.cylinder & 0xff) | (data & 3) << 8);
		break;
	case HARD_SDH:
		// Ready whether there is a disk or not: the 4P's ROM waits long for
		// one that is not (xtrs).
		h.sdh = data;
		h.status = DONE;
		break;
	case HARD_STATUS:
		return command(data);
	default:
		break;
	}
	return false;
}
