// The floppy controller (bd adn.3.2): an 82077AA's registers (3F0h-3F5h,
// 3F7h) and commands, as the BIOS, DOS and programs that talk to it need
// them, for two drives of src/disks: images of 360 KB, 720 KB, 1.2 MB and
// 1.44 MB, told by their size. Its data go by DMA channel 2 (lib/tiny386's
// i8257.c), its interrupt is IRQ 6. Ours, from Intel's data sheet.
//
// A command is done a little after its last byte, not at once, so a program
// that waits for the interrupt has the time to; but much faster than a
// disk turns. A whole run of sectors is one read or write of the image.
//
// Both drives are 1.44 MB ones to the BIOS (CMOS 10h) and take any of the
// four sizes: the data rate READ ID finds the disk at tells the BIOS which
// it is (seabios/any-floppy.patch); reads and writes do not look at it.
//
// Not there: transfers by the processor instead of the DMA (SPECIFY's ND is
// ignored), sectors of other sizes than 512 bytes, deleted data (as normal).

#include <string.h>

#include "drives.h"
#include "dvt_macros.h"
#include "i8257.h"
#include "pc_internal.h"

#define SECTOR 512u
#define TRACK_SECTORS 18u // the most on a track's side

#define DOR_RUN 0x04 // not in reset
#define DOR_IRQ 0x08
#define MSR_READY 0x80
#define MSR_TO_CPU 0x40
#define MSR_BUSY 0x10
#define ST0_FAILED 0x40
#define ST0_INVALID 0x80
#define ST0_READY_CHANGED 0xc0
#define ST0_SEEK_END 0x20
#define ST1_NO_ADDRESS_MARK 0x01
#define ST1_WRITE_PROTECTED 0x02
#define ST1_NO_DATA 0x04
#define ST1_BAD_DATA 0x20
#define ST1_END_OF_TRACK 0x80
#define ST2_BAD_DATA 0x20

#define COMMAND_NS 100000u // before a command's end, and per sector of it
#define DMA_WAIT_NS 500000000u // for a channel the program has not started: then it fails

enum { TAKING, WORKING, TRANSFER, ANSWERING };

static struct {
	int drive[PC_FLOPPIES]; // drives.h's, -1: none
	I8257State *dma;
	uint8_t dor, rate;     // rate: DSR's and CCR's bits 0-1
	uint8_t phase;
	uint8_t cmd[9], have, want;
	uint8_t answer[10], answers, answered;
	uint64_t due;          // WORKING: when it is done; TRANSFER: when it is given up
	uint8_t track[4];      // where the heads are
	uint8_t resets;        // SENSE INTERRUPTs a reset still owes
	bool sense;            // a seek's end waits for one
	uint8_t sense_st0;
	uint8_t mounts[PC_FLOPPIES];
	bool changed[PC_FLOPPIES];
} fdc;

static uint8_t buffer[TRACK_SECTORS * SECTOR] DVT_PSRAM_BSS(pc_fdc);

static void irq(bool on) {
	pc_set_irq(6, on && fdc.dor & DOR_IRQ);
}

// Unit u's disk: its geometry, NULL if it has none.
static const drives_geometry_t *disk(unsigned u) {
	return u < PC_FLOPPIES && fdc.drive[u] >= 0 ? drives_geometry(drives_format((unsigned)fdc.drive[u])) : NULL;
}

// The rate a disk is read at, as a drive for high density finds it.
static uint8_t disk_rate(const drives_geometry_t *g) {
	return g->sectors >= 15 ? 0 : g->tracks == 40 ? 1 : 2; // 500, 300, 250 kbit/s
}

static void take_commands(void) {
	fdc.phase = TAKING;
	fdc.have = 0;
}

static void answer(unsigned n) {
	fdc.phase = ANSWERING;
	fdc.answers = (uint8_t)n;
	fdc.answered = 0;
}

static void reset(void) {
	take_commands();
	i8257_dma_release_DREQ(fdc.dma, 2);
	fdc.sense = false;
	fdc.resets = 0;
	irq(false);
}

static void reset_over(void) {
	fdc.resets = 4; // one for each drive it polls
	irq(true);
}

// ---- the commands with an end to wait for

// The seven bytes after a read, write, format or READ ID.
static void result(uint8_t st0, uint8_t st1, uint8_t st2, uint8_t c, uint8_t h, uint8_t r) {
	fdc.answer[0] = (uint8_t)(st0 | (fdc.cmd[1] & 7));
	fdc.answer[1] = st1;
	fdc.answer[2] = st2;
	fdc.answer[3] = c;
	fdc.answer[4] = h;
	fdc.answer[5] = r;
	fdc.answer[6] = 2; // 512 bytes
	answer(7);
	irq(true);
}

static void failed(uint8_t st1, uint8_t st2) {
	result(ST0_FAILED, st1, st2, fdc.cmd[2], fdc.cmd[3], fdc.cmd[4]);
}

static void read_id(void) {
	const unsigned u = fdc.cmd[1] & 3;
	const drives_geometry_t *g = disk(u);
	const unsigned head = fdc.cmd[1] >> 2 & 1;
	if (!g || disk_rate(g) != fdc.rate || fdc.track[u] >= g->tracks || head >= g->sides) {
		result(ST0_FAILED, ST1_NO_ADDRESS_MARK, 0, fdc.track[u], (uint8_t)head, 1);
		return;
	}
	result(0, 0, 0, fdc.track[u], (uint8_t)head, 1);
}

static void seek_end(void) {
	const unsigned u = fdc.cmd[1] & 3;
	fdc.track[u] = (fdc.cmd[0] & 0x0f) == 0x07 ? 0 : fdc.cmd[2];
	if (disk(u)) {
		fdc.changed[u] = false; // a step with a disk in takes the change line back
	}
	fdc.resets = 0; // a program that asked once after a reset
	fdc.sense = true;
	fdc.sense_st0 = (uint8_t)(ST0_SEEK_END | (fdc.cmd[1] & 7));
	take_commands();
	irq(true);
}

// ---- the transfers, when the DMA channel runs

// Sectors of a read, write or verify, from the command's first to its last
// or to the channel's end. Returns the channel's new position.
static int transfer_sectors(int pos, int len) {
	const uint8_t code = fdc.cmd[0] & 0x1f;
	const bool write = code == 0x05 || code == 0x09;
	const unsigned u = fdc.cmd[1] & 3;
	const drives_geometry_t *g = disk(u);
	unsigned head = fdc.cmd[1] >> 2 & 1, r = code == 0x02 ? 1 : fdc.cmd[4]; // READ TRACK: from its start
	const unsigned c = fdc.cmd[2], last = fdc.cmd[6];
	const bool both = fdc.cmd[0] & 0x80; // MT: on to the other side
	for (;;) {
		if (!g || c != fdc.track[u] || c >= g->tracks) {
			failed(g ? ST1_NO_DATA : ST1_NO_ADDRESS_MARK, 0);
			return pos;
		}
		if (head >= g->sides || !r || r > g->sectors || fdc.cmd[5] != 2) {
			failed(ST1_NO_DATA, 0);
			return pos;
		}
		unsigned n = (last < r ? r : last > g->sectors ? g->sectors : last) - r + 1;
		const unsigned room = (unsigned)(len - pos) / SECTOR;
		n = n > room ? room : n;
		if (!n) {
			break; // the channel's count is not whole sectors: no more
		}
		const uint32_t lba = (c * g->sides + head) * g->sectors + r - 1;
		const int bytes = (int)(n * SECTOR);
		const unsigned d = (unsigned)fdc.drive[u];
		if (write) {
			i8257_dma_read_memory(fdc.dma, 2, buffer, pos, bytes);
			if (drives_write_lba(d, lba, n, buffer) != DRIVES_ST_OK) {
				failed(ST1_WRITE_PROTECTED, 0); // a read-only file or card, as a rule
				return pos;
			}
		} else {
			if (drives_read_lba(d, lba, n, buffer) != DRIVES_ST_OK) {
				failed(ST1_BAD_DATA, ST2_BAD_DATA);
				return pos;
			}
			if (code != 0x16) { // VERIFY
				i8257_dma_write_memory(fdc.dma, 2, buffer, pos, bytes);
			}
		}
		pos += bytes;
		r += n;
		if (pos >= len) {
			break; // terminal count
		}
		if (r <= last) {
			failed(ST1_NO_DATA, 0); // the disk has fewer
			return pos;
		}
		if (!both || head) {
			result(ST0_FAILED, ST1_END_OF_TRACK, 0, (uint8_t)(c + 1), (uint8_t)head, 1);
			return pos;
		}
		head = 1;
		r = 1;
	}
	// Where a next command would go on.
	if (r > last) {
		const bool turn = both && !head;
		result(0, 0, 0, (uint8_t)(turn ? c : c + 1), (uint8_t)(turn ? 1 : both ? 0 : head), 1);
	} else {
		result(0, 0, 0, (uint8_t)c, (uint8_t)head, (uint8_t)r);
	}
	return pos;
}

// A track formatted: its sectors' four address bytes by DMA, each sector
// filled. The image's layout cannot change.
static int transfer_format(int pos, int len) {
	const unsigned u = fdc.cmd[1] & 3, head = fdc.cmd[1] >> 2 & 1, n = fdc.cmd[3];
	const drives_geometry_t *g = disk(u);
	if (!g || fdc.track[u] >= g->tracks || head >= g->sides || n != g->sectors || fdc.cmd[2] != 2) {
		result(ST0_FAILED, g ? ST1_NO_DATA : ST1_NO_ADDRESS_MARK, 0, fdc.track[u], (uint8_t)head, 1);
		return pos;
	}
	memset(buffer, fdc.cmd[5], g->sectors * SECTOR);
	const uint32_t lba = (fdc.track[u] * g->sides + head) * g->sectors;
	const bool ok = drives_write_lba((unsigned)fdc.drive[u], lba, g->sectors, buffer) == DRIVES_ST_OK;
	result(ok ? 0 : ST0_FAILED, ok ? 0 : ST1_WRITE_PROTECTED, 0, fdc.track[u], (uint8_t)head, 1);
	const int end = pos + (int)n * 4;
	return end < len ? end : len;
}

static int transfer(void *opaque, int channel, int pos, int len) {
	(void)opaque;
	(void)channel;
	if (fdc.phase != TRANSFER) {
		return pos;
	}
	i8257_dma_release_DREQ(fdc.dma, 2);
	return (fdc.cmd[0] & 0x1f) == 0x0d ? transfer_format(pos, len) : transfer_sectors(pos, len);
}

void pc_fdc_poll(void) {
	if (fdc.phase == WORKING && pc_time_ns() >= fdc.due) {
		switch (fdc.cmd[0] & 0x1f) {
		case 0x07:
		case 0x0f:
			seek_end();
			break;
		case 0x0a:
			read_id();
			break;
		default:
			fdc.phase = TRANSFER;
			fdc.due = pc_time_ns() + DMA_WAIT_NS;
			i8257_dma_hold_DREQ(fdc.dma, 2);
			break;
		}
	} else if (fdc.phase == TRANSFER && pc_time_ns() >= fdc.due) {
		i8257_dma_release_DREQ(fdc.dma, 2);
		failed(0x10, 0); // overrun: nobody took the data
	}
}

// ---- the commands

// The bytes of command c, itself included; 1 for those not there.
static uint8_t length(uint8_t c) {
	switch (c & 0x1f) {
	case 0x02: // READ TRACK
	case 0x05: // WRITE DATA, and deleted
	case 0x09:
	case 0x06: // READ DATA, and deleted
	case 0x0c:
	case 0x16: // VERIFY
		return 9;
	case 0x0d: // FORMAT TRACK
		return 6;
	case 0x03: // SPECIFY
	case 0x0f: // SEEK
		return 3;
	case 0x13: // CONFIGURE
		return 4;
	case 0x04: // SENSE DRIVE STATUS
	case 0x07: // RECALIBRATE
	case 0x0a: // READ ID
	case 0x12: // PERPENDICULAR MODE
		return 2;
	default:
		return 1;
	}
}

static void work(unsigned sectors) {
	fdc.phase = WORKING;
	fdc.due = pc_time_ns() + COMMAND_NS * (1u + sectors);
}

static void execute(void) {
	const uint8_t c = fdc.cmd[0];
	const unsigned u = fdc.cmd[1] & 3;
	switch (c & 0x1f) {
	case 0x02:
	case 0x05:
	case 0x06:
	case 0x09:
	case 0x0c:
	case 0x16:
		work(fdc.cmd[6] >= fdc.cmd[4] ? fdc.cmd[6] - fdc.cmd[4] + 1u : 1);
		break;
	case 0x0d:
		work(fdc.cmd[3]);
		break;
	case 0x07:
	case 0x0a:
	case 0x0f:
		work(0);
		break;
	case 0x03:
	case 0x12:
	case 0x13:
		take_commands();
		break;
	case 0x04:
		fdc.answer[0] = (uint8_t)(0x28 | (fdc.cmd[1] & 7) | (fdc.track[u] ? 0 : 0x10));
		answer(1);
		break;
	case 0x08: // SENSE INTERRUPT STATUS
		irq(false);
		if (fdc.resets) {
			const unsigned unit = 4u - fdc.resets--;
			fdc.answer[0] = (uint8_t)(ST0_READY_CHANGED | unit);
			fdc.answer[1] = fdc.track[unit];
			answer(2);
		} else if (fdc.sense) {
			fdc.sense = false;
			fdc.answer[0] = fdc.sense_st0;
			fdc.answer[1] = fdc.track[fdc.sense_st0 & 3];
			answer(2);
		} else {
			fdc.answer[0] = ST0_INVALID;
			answer(1);
		}
		break;
	case 0x10: // VERSION: an enhanced controller
		fdc.answer[0] = 0x90;
		answer(1);
		break;
	case 0x14: // LOCK, UNLOCK
		fdc.answer[0] = c & 0x80 ? 0x10 : 0;
		answer(1);
		break;
	case 0x0e: // DUMPREG
		memset(fdc.answer, 0, sizeof fdc.answer);
		memcpy(fdc.answer, fdc.track, sizeof fdc.track);
		answer(10);
		break;
	default:
		fdc.answer[0] = ST0_INVALID;
		answer(1);
		break;
	}
}

// ---- the registers

uint8_t pc_fdc_read(unsigned port) {
	switch (port & 7) {
	case 2:
		return fdc.dor;
	case 3:
		return 0x20; // no tape; the media is not told
	case 4:
		if (!(fdc.dor & DOR_RUN)) {
			return 0;
		}
		return fdc.phase == TAKING ? (uint8_t)(MSR_READY | (fdc.have ? MSR_BUSY : 0))
			: fdc.phase == ANSWERING ? MSR_READY | MSR_TO_CPU | MSR_BUSY : MSR_BUSY;
	case 5: {
		if (fdc.phase != ANSWERING) {
			return 0;
		}
		irq(false);
		const uint8_t value = fdc.answer[fdc.answered];
		if (++fdc.answered == fdc.answers) {
			take_commands();
		}
		return value;
	}
	case 7: { // the change line of the drive selected, its motor on
		const unsigned u = fdc.dor & 3;
		if (u >= PC_FLOPPIES || !(fdc.dor >> (4 + u) & 1)) {
			return 0;
		}
		if (fdc.drive[u] >= 0) {
			const uint8_t now = drives_mounts((unsigned)fdc.drive[u]);
			fdc.changed[u] |= now != fdc.mounts[u];
			fdc.mounts[u] = now;
		}
		return !disk(u) || fdc.changed[u] ? 0x80 : 0;
	}
	default:
		return 0xff;
	}
}

void pc_fdc_write(unsigned port, uint8_t value) {
	switch (port & 7) {
	case 2: {
		const uint8_t was = fdc.dor;
		fdc.dor = value;
		if (!(value & DOR_RUN)) {
			reset();
		} else if (!(was & DOR_RUN)) {
			reset_over();
		}
		break;
	}
	case 4: // DSR
		fdc.rate = value & 3;
		if (value & 0x80 && fdc.dor & DOR_RUN) { // it ends by itself
			reset();
			reset_over();
		}
		break;
	case 5:
		if (fdc.phase != TAKING || !(fdc.dor & DOR_RUN)) {
			break;
		}
		if (!fdc.have) {
			fdc.want = length(value);
		}
		fdc.cmd[fdc.have++] = value;
		if (fdc.have == fdc.want) {
			fdc.have = 0;
			execute();
		}
		break;
	case 7: // CCR
		fdc.rate = value & 3;
		break;
	default:
		break;
	}
}

void pc_fdc_init(const int drive[PC_FLOPPIES], I8257State *dma) {
	memset(&fdc, 0, sizeof fdc);
	fdc.dma = dma;
	for (unsigned u = 0; u < PC_FLOPPIES; ++u) {
		fdc.drive[u] = drive[u];
		fdc.mounts[u] = drive[u] >= 0 ? drives_mounts((unsigned)drive[u]) : 0;
	}
	i8257_dma_register_channel(dma, 2, transfer, NULL);
}

bool pc_fdc_disk(unsigned u) {
	return disk(u) != NULL;
}
