// The SCSI bus: the 5380's registers as the Mac sees them, and its targets,
// hard disks and CD-ROM drives (mac.h). A byte's handshake is done at once;
// the Mac's pseudo-DMA, a register that waits for the bus, never has to. What
// the chip does is from its data sheet (NCR 5380) and MAME's macscsi.cpp (AJR,
// BSD-3-Clause), the commands from the SCSI-2 standard.

#include <string.h>

#include "dvt_macros.h"
#include "mac_internal.h"

#define BUFFER 16384u // a multiple of a CD's block
#define NOBODY 0xffu

// ---- the 5380's registers

enum { REG_DATA, REG_ICR, REG_MODE, REG_TCR, REG_BUS, REG_STATUS, REG_INPUT, REG_RESET };
#define ICR_RST 0x80u
#define ICR_AIP 0x40u // read: arbitrating
#define ICR_ACK 0x10u
#define ICR_BSY 0x08u
#define ICR_SEL 0x04u
#define ICR_ATN 0x02u
#define ICR_DATA 0x01u
#define MODE_ARBITRATE 0x01u
#define MODE_DMA 0x02u
#define BUS_RST 0x80u
#define BUS_BSY 0x40u
#define BUS_REQ 0x20u
#define BUS_SEL 0x02u
#define STATUS_END 0x80u
#define STATUS_DRQ 0x40u
#define STATUS_IRQ 0x10u
#define STATUS_MATCH 0x08u
#define STATUS_ATN 0x02u
#define STATUS_ACK 0x01u

// The phase: the bus's MSG, C/D and I/O as the target command register has
// them, bits 2 to 0 (and in the bus status, bits 4 to 2).
enum { DATA_OUT = 0, DATA_IN = 1, COMMAND = 2, STATUS = 3, MESSAGE_OUT = 6, MESSAGE_IN = 7 };

static uint8_t icr, mode, tcr, output;
static bool dma, irq;

// ---- the target on the bus

static struct {
	uint8_t id;   // NOBODY: the bus is free
	bool selected; // it has answered: BSY
	uint8_t phase;
	bool req;
	uint8_t command[12];
	unsigned command_n, command_len;
	uint8_t status, message;
	// The data phase: `left` bytes in all, buffer[at .. n) there.
	uint32_t left;
	unsigned at, n;
	uint32_t block, blocks; // those of a disk's still to read or write
	unsigned block_size;
} bus = {.id = NOBODY};
static uint8_t buffer[BUFFER] DVT_PSRAM_BSS(mac_scsi);

typedef struct {
	uint8_t key, code;
	bool blocks_512;  // a CD's, as the Mac asked for
	bool ejected;
	bool locked;      // by the Mac, while it uses the disc
	bool new_disc;    // not told yet
} target_t;
static target_t targets[MAC_SCSI_IDS];

static const mac_disk_t *disk(void) {
	return mac_config->scsi[bus.id];
}

static bool there(void) {
	return disk()->blocks && !targets[bus.id].ejected;
}

static void update_irq(void) {
	const bool match = bus.req && (tcr & 7u) == bus.phase;
	mac_scsi_irq(irq, dma && match);
}

// ---- phases

static void enter(uint8_t phase) {
	bus.phase = phase;
	bus.req = true;
	if (dma && (tcr & 7u) != phase) {
		irq = true; // the phase the DMA was for is over
	}
	update_irq();
}

static void bus_free(void) {
	bus.id = NOBODY;
	bus.selected = bus.req = false;
	bus.phase = 0;
	update_irq();
}

static void finish(uint8_t key, uint8_t code) {
	targets[bus.id].key = key;
	targets[bus.id].code = code;
	bus.status = key ? 2 : 0; // CHECK CONDITION
	bus.left = bus.blocks = 0;
	enter(STATUS);
}

static void good(void) {
	finish(0, 0);
}

static void illegal(uint8_t code) {
	finish(5, code);
}

// n bytes in buffer for the Mac, at most `most`.
static void reply(unsigned n, unsigned most) {
	n = n < most ? n : most;
	if (!n) {
		good();
		return;
	}
	bus.at = 0;
	bus.n = n;
	bus.left = n;
	bus.blocks = 0;
	enter(DATA_IN);
}

// ---- the disk's blocks

// The next ones into buffer, or out of it; blocks of block_size, a CD's 2048
// on the disk whatever they are here.
static bool fill(void) {
	const mac_disk_t *d = disk();
	const unsigned per = d->cd && bus.block_size == 512 ? 4 : 1; // of these to one of the disk's
	const unsigned size = bus.block_size * per;
	const uint32_t skip = bus.block % per;
	uint32_t count = (bus.blocks + skip + per - 1u) / per;
	count = count < BUFFER / size ? count : BUFFER / size;
	if (!d->read(d, bus.block / per, count, buffer)) {
		return false;
	}
	uint32_t got = count * per - skip;
	got = got < bus.blocks ? got : bus.blocks;
	bus.at = skip * bus.block_size;
	bus.n = bus.at + got * bus.block_size;
	bus.block += got;
	bus.blocks -= got;
	return true;
}

static void expect(void) {
	const uint32_t n = bus.blocks * bus.block_size;
	bus.at = 0;
	bus.n = n < BUFFER ? n : BUFFER;
}

static bool drain(void) {
	const mac_disk_t *d = disk();
	const unsigned count = bus.n / bus.block_size;
	if (!d->write(d, bus.block, count, buffer)) {
		return false;
	}
	bus.block += count;
	bus.blocks -= count;
	return true;
}

static uint32_t capacity(void) {
	return disk()->blocks * (disk()->cd && targets[bus.id].blocks_512 ? 4u : 1u);
}

static void transfer(uint32_t block, uint32_t blocks, bool write) {
	const mac_disk_t *d = disk();
	if (!there()) {
		finish(2, 0x3a); // no medium
	} else if (block > capacity() || blocks > capacity() - block) {
		illegal(0x21);
	} else if (write && !d->write) {
		finish(7, 0x27); // protected
	} else if (!blocks) {
		good();
	} else {
		bus.block = block;
		bus.blocks = blocks;
		bus.block_size = d->cd && !targets[bus.id].blocks_512 ? 2048 : 512;
		bus.left = blocks * bus.block_size;
		if (write) {
			expect();
			enter(DATA_OUT);
		} else if (fill()) {
			enter(DATA_IN);
		} else {
			finish(3, 0x11);
		}
	}
}

// ---- commands

static void put32(uint8_t *p, uint32_t v) {
	p[0] = (uint8_t)(v >> 24);
	p[1] = (uint8_t)(v >> 16);
	p[2] = (uint8_t)(v >> 8);
	p[3] = (uint8_t)v;
}

static uint32_t get32(const uint8_t *p) {
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void inquiry(unsigned most) {
	const bool cd = disk()->cd;
	memset(buffer, 0, 36);
	buffer[0] = cd ? 5 : 0;
	buffer[1] = cd ? 0x80 : 0; // removable
	buffer[2] = cd ? 1 : 2;    // the standard's version
	buffer[3] = cd ? 1 : 2;
	buffer[4] = 31;
	// Names Apple's own software knows: its CD driver looks for its drives,
	// and its disk set-up only takes disks that say they are Apple's (and
	// that have mode page 30h, below).
	memcpy(buffer + 8, cd ? "SONY    CD-ROM CDU-8002 1.8g" : "QUANTUM LETNI DISK      1.0 ", 28);
	reply(36, most);
}

static void mode_sense(uint8_t page, unsigned most) {
	const mac_disk_t *d = disk();
	const uint32_t blocks = capacity();
	const uint32_t size = d->cd && !targets[bus.id].blocks_512 ? 2048 : 512;
	const uint8_t want = page & 0x3fu;
	memset(buffer, 0, 256);
	buffer[2] = d->write ? 0 : 0x80;
	buffer[3] = 8;
	put32(buffer + 4, blocks > 0xffffffu ? 0 : blocks);
	put32(buffer + 8, size);
	unsigned n = 12;
	if (want == 0x01 || want == 0x3f) {
		buffer[n] = 0x01;
		buffer[n + 1] = 6;
		n += 8;
	}
	if (!d->cd && (want == 0x03 || want == 0x3f)) { // the format: 63 sectors of 512
		buffer[n] = 0x03;
		buffer[n + 1] = 22;
		buffer[n + 3] = 16;
		buffer[n + 11] = 63;
		buffer[n + 12] = 2;
		buffer[n + 15] = 1;
		buffer[n + 20] = 0x40;
		n += 24;
	}
	if (!d->cd && (want == 0x04 || want == 0x3f)) { // the cylinders, of 16 heads
		const uint32_t cylinders = blocks / (16u * 63u);
		buffer[n] = 0x04;
		buffer[n + 1] = 22;
		buffer[n + 2] = (uint8_t)(cylinders >> 16);
		buffer[n + 3] = (uint8_t)(cylinders >> 8);
		buffer[n + 4] = (uint8_t)cylinders;
		buffer[n + 5] = 16;
		n += 24;
	}
	if (want == 0x30 || want == 0x3f) { // Apple's: its CD driver takes no other drive
		buffer[n] = 0x30;
		buffer[n + 1] = 0x16;
		memcpy(buffer + n + 2, "APPLE COMPUTER, INC   ", 22);
		n += 24;
	}
	if (n == 12 && want != 0) {
		illegal(0x24);
		return;
	}
	buffer[0] = (uint8_t)(n - 1u);
	reply(n, most);
}

static void bcd_msf(uint8_t *p, uint32_t frames, bool bcd) {
	const unsigned part[3] = {(unsigned)(frames / 4500u), (unsigned)(frames / 75u % 60u), (unsigned)(frames % 75u)};
	for (unsigned i = 0; i < 3; ++i) {
		p[i] = (uint8_t)(bcd ? part[i] / 10u << 4 | part[i] % 10u : part[i]);
	}
}

// One data track.
static void read_toc(bool msf, uint8_t track, unsigned most) {
	if (!there()) {
		finish(2, 0x3a);
		return;
	}
	const uint32_t end = disk()->blocks;
	unsigned n = 4;
	memset(buffer, 0, 20);
	buffer[2] = buffer[3] = 1;
	for (unsigned i = track == 0xaa; i < 2; ++i) {
		buffer[n + 1] = 0x14;
		buffer[n + 2] = i ? 0xaa : 1;
		if (msf) {
			bcd_msf(buffer + n + 5, (i ? end : 0) + 150u, false);
		} else {
			put32(buffer + n + 4, i ? end : 0);
		}
		n += 8;
	}
	buffer[1] = (uint8_t)(n - 2u);
	reply(n, most);
}

// The drive's own way: the tracks, the disc's end, or where a track is.
static void sony_toc(void) {
	const uint8_t *c = bus.command;
	if (!there()) {
		finish(2, 0x3a);
		return;
	}
	memset(buffer, 0, 4);
	switch (c[9] >> 6) {
	case 0:
		buffer[0] = buffer[1] = 1;
		break;
	case 1:
		bcd_msf(buffer, disk()->blocks + 150u, true);
		break;
	default:
		buffer[0] = 0x14;
		bcd_msf(buffer + 1, 150, true);
		break;
	}
	reply(4, (unsigned)c[7] << 8 | c[8]);
}

static void eject(void) {
	targets[bus.id].ejected = true;
	targets[bus.id].locked = false;
	good();
}

static void run_command(void) {
	const uint8_t *c = bus.command;
	const bool cd = disk()->cd;
	target_t *t = &targets[bus.id];
	TRACE("scsi %u: %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n", bus.id, c[0], c[1], c[2], c[3], c[4], c[5],
		c[6], c[7], c[8], c[9]);
	if (c[1] >> 5 && c[0] != 0x03 && c[0] != 0x12) { // there is only unit 0
		illegal(0x25);
		return;
	}
	switch (c[0]) {
	case 0x00: // TEST UNIT READY
		if (!there()) {
			finish(2, 0x3a);
		} else if (t->new_disc) {
			t->new_disc = false;
			finish(6, 0x28);
		} else {
			good();
		}
		break;
	case 0x03: // REQUEST SENSE
		memset(buffer, 0, 18);
		buffer[0] = 0x70;
		buffer[2] = t->key;
		buffer[7] = 10;
		buffer[12] = t->code;
		t->key = t->code = 0;
		reply(18, c[4] ? c[4] : 4);
		break;
	case 0x08: // READ (6), WRITE (6)
	case 0x0a:
		transfer(((uint32_t)c[1] & 0x1fu) << 16 | (uint32_t)c[2] << 8 | c[3], c[4] ? c[4] : 256u, c[0] == 0x0a);
		break;
	case 0x28: // READ (10), WRITE (10)
	case 0x2a:
		transfer(get32(c + 2), (uint32_t)c[7] << 8 | c[8], c[0] == 0x2a);
		break;
	case 0x12:
		inquiry(c[4]);
		if (c[1] >> 5) {
			buffer[0] = 0x7f; // no such unit
		}
		break;
	case 0x15: // MODE SELECT: a CD's block size; the rest is taken and dropped
	case 0x04: // FORMAT UNIT, with a list of bad blocks or not
		bus.left = c[0] == 0x15 ? c[4] : c[1] & 0x10u ? 4 : 0;
		if (!bus.left) {
			good();
		} else {
			bus.at = 0;
			bus.n = bus.left;
			bus.blocks = 0;
			enter(DATA_OUT);
		}
		break;
	case 0x1a:
		mode_sense(c[2], c[4]);
		break;
	case 0x1b: // START STOP UNIT
		if (cd && (c[4] & 3u) == 2u) {
			eject();
		} else {
			good();
		}
		break;
	case 0xc0:
		if (cd) {
			eject();
		} else {
			illegal(0x20);
		}
		break;
	case 0x25: // READ CAPACITY
		if (!there()) {
			finish(2, 0x3a);
			break;
		}
		put32(buffer, capacity() - 1u);
		put32(buffer + 4, cd && !t->blocks_512 ? 2048 : 512);
		reply(8, 8);
		break;
	case 0x1e: // PREVENT REMOVAL
		t->locked = c[4] & 1u;
		good();
		break;
	case 0x37: // READ DEFECT DATA: none
		memset(buffer, 0, 4);
		buffer[1] = c[2];
		reply(4, (unsigned)c[7] << 8 | c[8]);
		break;
	case 0x43:
		if (cd) {
			read_toc(c[1] & 2u, c[6], (unsigned)c[7] << 8 | c[8]);
		} else {
			illegal(0x20);
		}
		break;
	case 0xc1:
		if (cd) {
			sony_toc();
		} else {
			illegal(0x20);
		}
		break;
	case 0x01: // REZERO UNIT
	case 0x0b: // SEEK
	case 0x16: // RESERVE, RELEASE
	case 0x17:
	case 0x1d: // SEND DIAGNOSTIC
	case 0x2b: // SEEK (10)
	case 0x2f: // VERIFY
	case 0x35: // SYNCHRONIZE CACHE
		good();
		break;
	default:
		TRACE("scsi: unknown %02x\n", c[0]);
		illegal(0x20);
		break;
	}
}

// All of a command's data has come.
static void data_done(void) {
	const uint8_t *c = bus.command;
	if (c[0] == 0x15 && bus.n >= 12 && buffer[3] >= 8 && disk()->cd) {
		targets[bus.id].blocks_512 = (get32(buffer + 8) & 0xffffffu) == 512;
	}
	good();
}

// ---- bytes

// The byte on the bus from the target.
static uint8_t offered(void) {
	switch (bus.phase) {
	case DATA_IN:
		return bus.at < bus.n ? buffer[bus.at] : 0;
	case STATUS:
		return bus.status;
	default:
		return bus.message;
	}
}

// The target has seen the byte taken, or takes v.
static void accept(uint8_t v) {
	switch (bus.phase) {
	case COMMAND:
		if (!bus.command_n) {
			static const uint8_t lengths[8] = {6, 10, 10, 6, 6, 12, 10, 10};
			memset(bus.command, 0, sizeof bus.command);
			bus.command_len = lengths[v >> 5];
		}
		bus.command[bus.command_n++] = v;
		if (bus.command_n == bus.command_len) {
			run_command();
		}
		break;
	case DATA_IN:
		++bus.at;
		if (!--bus.left) {
			good();
		} else if (bus.at == bus.n && !fill()) {
			finish(3, 0x11);
		}
		break;
	case DATA_OUT:
		buffer[bus.at++] = v;
		--bus.left;
		if (bus.at < bus.n) {
			break;
		}
		if (!bus.blocks) {
			data_done();
		} else if (!drain()) {
			finish(3, 0x03);
		} else if (!bus.blocks) {
			good();
		} else {
			expect();
		}
		break;
	case STATUS:
		bus.message = 0; // COMMAND COMPLETE
		enter(MESSAGE_IN);
		break;
	case MESSAGE_IN:
		if (dma) {
			irq = true;
		}
		bus_free();
		break;
	case MESSAGE_OUT:
		if (v == 0x06 || v == 0x0c) { // ABORT, BUS DEVICE RESET
			bus_free();
		} else if (!(icr & ICR_ATN)) {
			enter(COMMAND);
		}
		break;
	default:
		break;
	}
	update_irq();
}

static void select_target(void) {
	for (unsigned id = 0; id < MAC_SCSI_IDS; ++id) {
		if (output >> id & 1u && mac_config->scsi[id]) {
			bus.id = (uint8_t)id;
			bus.selected = true;
			bus.req = false;
			bus.command_n = 0;
			return;
		}
	}
}

// ---- the Mac's side

static bool inward(void) {
	return bus.phase & 1u;
}

uint8_t mac_scsi_read(unsigned reg) {
	switch (reg) {
	case REG_DATA:
		return bus.req && inward() ? offered() : icr & ICR_DATA || mode & MODE_ARBITRATE ? output : 0;
	case REG_ICR:
		return (uint8_t)(icr | (mode & MODE_ARBITRATE ? ICR_AIP : 0));
	case REG_MODE:
		return mode;
	case REG_TCR:
		return tcr;
	case REG_BUS:
		return (uint8_t)((icr & ICR_RST ? BUS_RST : 0) | (bus.selected || icr & ICR_BSY ? BUS_BSY : 0) |
			(bus.req && !(icr & ICR_ACK) ? BUS_REQ : 0) | (bus.selected ? bus.phase << 2 : 0) |
			(icr & ICR_SEL ? BUS_SEL : 0));
	case REG_STATUS: {
		const bool match = (tcr & 7u) == (bus.selected ? bus.phase : 0);
		return (uint8_t)((dma && match && bus.req ? STATUS_DRQ : 0) | (irq ? STATUS_IRQ : 0) |
			(match ? STATUS_MATCH : 0) | (icr & ICR_ATN ? STATUS_ATN : 0) | (icr & ICR_ACK ? STATUS_ACK : 0));
	}
	case REG_INPUT:
		return offered();
	default:
		irq = false;
		update_irq();
		return 0;
	}
}

void mac_scsi_write(unsigned reg, uint8_t v) {
	switch (reg) {
	case REG_DATA:
		output = v;
		break;
	case REG_ICR: {
		const uint8_t was = icr;
		icr = v & 0x9fu;
		if (icr & ICR_RST) {
			if (!(was & ICR_RST)) {
				memset(targets, 0, sizeof targets);
				bus_free();
				mode = tcr = 0;
				dma = false;
				irq = true;
				update_irq();
			}
			break;
		}
		if (icr & ICR_SEL && !(icr & ICR_BSY) && icr & ICR_DATA && !bus.selected) {
			select_target();
		}
		if (was & ICR_SEL && !(icr & ICR_SEL) && bus.selected && !bus.req) {
			enter(icr & ICR_ATN ? MESSAGE_OUT : COMMAND);
		}
		if (was & ICR_ACK && !(icr & ICR_ACK) && bus.req) {
			accept(output);
		}
		break;
	}
	case REG_MODE:
		mode = v;
		if (!(v & MODE_DMA)) {
			dma = false;
			update_irq();
		}
		break;
	case REG_TCR:
		tcr = v & 0x0fu;
		update_irq();
		break;
	case REG_BUS: // who may select the Mac: nobody does
		break;
	default: // start the DMA: out, or in
		dma = mode & MODE_DMA;
		if (dma && bus.selected && (tcr & 7u) != bus.phase) {
			irq = true;
		}
		update_irq();
		break;
	}
}

uint8_t mac_scsi_dma_read(void) {
	if (!bus.req || !inward()) {
		return 0;
	}
	const uint8_t v = offered();
	accept(0);
	return v;
}

void mac_scsi_dma_write(uint8_t v) {
	if (bus.req && !inward()) {
		accept(v);
	}
}

void mac_disc_changed(unsigned id) {
	targets[id].ejected = targets[id].locked = false;
	targets[id].new_disc = true;
}

bool mac_disc_locked(unsigned id) {
	return targets[id].locked;
}

bool mac_disc_ejected(unsigned id) {
	return targets[id].ejected;
}

void mac_scsi_reset(void) {
	memset(targets, 0, sizeof targets);
	icr = mode = tcr = output = 0;
	dma = irq = false;
	bus_free();
}
