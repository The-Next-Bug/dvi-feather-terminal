// What the commands do, in which order the status bits come, what is an
// error, and how a track that is formatted gets into a DMK image follow
// xtrs's trs_disk.c (Copyright (c) 1996-2020, Timothy P. Mann, MIT-style
// license: docs/licenses/xtrs.txt). Not from there: the images are read and
// written a piece at a time, a track's sector headers once for all its
// sectors, and the commands for more than one sector.

#include "wd1793.h"

#include <string.h>

#include "drives.h"

// The status
#define ST_BUSY 0x01
#define ST_INDEX 0x02     // after a seek, step or force interrupt
#define ST_DRQ 0x02       // after the others
#define ST_TRACK0 0x04    // after a seek ...
#define ST_LOST 0x04
#define ST_CRC 0x08
#define ST_NOT_FOUND 0x10 // the sector, or the track, which a seek verified
#define ST_HEAD 0x20      // after a seek ...: the head is on the disk
#define ST_DELETED 0x20   // after a read: the data mark
#define ST_FAULT 0x20     // after a write
#define ST_PROTECTED 0x40
#define ST_NOT_READY 0x80

// The commands, bits 4-7, and their options
#define CMD_RESTORE 0x00
#define CMD_SEEK 0x10
#define CMD_STEP_IN 0x40
#define CMD_STEP_OUT 0x60
#define CMD_READ 0x80
#define CMD_WRITE 0xa0
#define CMD_READ_ADDRESS 0xc0
#define CMD_FORCE 0xd0
#define CMD_READ_TRACK 0xe0
#define CMD_WRITE_TRACK 0xf0
#define OPT_UPDATE 0x10    // a step: the track register too
#define OPT_VERIFY 0x04
#define OPT_MULTIPLE 0x10  // read and write: the sectors after it too
#define OPT_SIDE 0x08      // ... the side the header must have
#define OPT_SIDE_CHECK 0x02
#define OPT_DELETED 0x01   // write
#define OPT_INDEX 0x04     // force interrupt: at the index hole
#define OPT_NOW 0x08

// The drive select port
#define SEL_DRIVES 0x0f
#define SEL_SIDE 0x10
#define SEL_WAIT 0x40
#define SEL_DOUBLE 0x80

// Times. As long as the chip's are the two bytes before its interrupt.
#define SEEK_NS 1000000u
#define BYTE_NS 32000u       // the first byte, and from the last one to the interrupt
#define NOT_FOUND_NS 250000u
#define LOST_NS 500000000u   // a transfer that took this long has lost data
#define TURN_NS 200000000u
#define INDEX_NS 2000000u    // the hole's passing
#define MOTOR_TICKS (2 * WD1793_TICK_HZ)
#define CHANGE_TICKS (WD1793_TICK_HZ / 3) // a disk put in is not there yet for so long

#define TURN_BYTES 6250u     // of a turn, in double density
#define ID_BYTES 7u          // a sector header with its mark and CRC
#define MAX_IDS (DRIVES_DMK_TABLE / 2)
#define POINTER_AT 0x3fffu
#define POINTER_DOUBLE 0x8000u

#define CRC_START 0xffffu
#define CRC_A1 0xcdb4u   // after three A1, which come before a mark in double density
#define CRC_2_A1 0x968bu // after two

// A sector header on the track.
typedef struct {
	uint16_t at; // its mark, in the track
	uint8_t track, side, sector, size;
	bool dd, good; // good: its CRC
} id_t;

typedef enum {
	DUE_NOTHING,
	DUE_BYTE,   // the first one read is there
	DUE_SECTOR, // the next sector, of several
	DUE_DONE,
	DUE_LOST,
	DUE_INDEX,  // force interrupt's
} due_t;

static struct {
	const wd1793_board_t *board;
	bool present;
	uint8_t status, track, sector, data, command;
	uint8_t select;
	uint8_t result;     // status bits that come with the end of the command
	int8_t direction;   // the last step's
	uint8_t drive, side; // selected
	bool ready;         // a drive is, and its motor runs
	uint8_t motor_left; // ticks
	uint8_t head[WD1793_DRIVES];    // the track it is on
	uint8_t mounts[WD1793_DRIVES];  // drives_mounts, to see a disk changed
	uint8_t away[WD1793_DRIVES];    // ticks until the new one is there
	due_t due;
	unsigned count; // bytes the command still transfers; of a track's, in double density
	uint16_t crc;

	// The track under the head, when the command began.
	struct {
		bool loaded;
		uint8_t drive, side, track, mounts;
		const uint8_t *boot; // the board's, not an image's
		drives_dmk_t dmk;
		unsigned n; // of ids
	} on;

	// Where the transfer is in the track, and the piece of it in buf: read
	// from the card, or still to be written.
	unsigned pos, step;      // step: a single density byte is there twice
	unsigned buf_at, buf_len, buf_end; // buf_end: a piece to be written is full
	bool writing;
	id_t *written; // write sector: the one

	// Write track
	bool formatting, mark; // mark: the last byte was F5
	unsigned pointers;
} f;

static id_t ids[MAX_IDS];
static uint8_t table[DRIVES_DMK_TABLE]; // a track's pointers, read or to be written
static uint8_t buf[512];

// CRC-16 as the chip makes it (polynomial 1021, high bit first). The table
// is not const: const data could end up in flash.
static void crc_byte(uint8_t b) {
	static uint16_t by4[16] = {
		0x0000, 0x1021, 0x2042, 0x3063, 0x4084, 0x50a5, 0x60c6, 0x70e7,
		0x8108, 0x9129, 0xa14a, 0xb16b, 0xc18c, 0xd1ad, 0xe1ce, 0xf1ef};
	f.crc = (uint16_t)(f.crc << 4 ^ by4[f.crc >> 12 ^ b >> 4]);
	f.crc = (uint16_t)(f.crc << 4 ^ by4[f.crc >> 12 ^ (b & 0x0f)]);
}

static void later(due_t what, uint32_t ns) {
	f.due = what;
	f.board->after(ns);
}

static void nothing_due(void) {
	if (f.due != DUE_NOTHING) {
		f.due = DUE_NOTHING;
		f.board->cancel();
	}
}

// The command ends, with these status bits as well.
static void end_in(uint32_t ns, uint8_t bits) {
	f.count = 0;
	f.status &= (uint8_t)~ST_DRQ;
	f.result |= bits;
	later(DUE_DONE, ns);
}

static const uint8_t *boot_in(unsigned drive, drives_dmk_t *dmk) {
	unsigned len;
	const uint8_t *track = drive == 0 && f.board->boot_track ? f.board->boot_track(&len) : NULL;
	if (track) {
		*dmk = (drives_dmk_t){.tracks = 1, .sides = 1, .track_len = (uint16_t)len, .write_protected = true};
	}
	return track;
}

static bool dmk_in(unsigned drive, drives_dmk_t *dmk) {
	return !f.away[drive] && (drives_dmk(drive, dmk) || boot_in(drive, dmk));
}

static bool double_density(void) {
	return f.select & SEL_DOUBLE;
}

static unsigned step_of(bool dd) {
	return dd || f.on.dmk.once ? 1 : 2;
}

// ---- the track's bytes

// A disk taken out in the middle of a transfer: what is left of that must
// not go to the next one.
static bool same_disk(void) {
	return drives_mounts(f.on.drive) == f.on.mounts;
}

static bool card_read(unsigned at, uint8_t *to, unsigned n) {
	if (f.on.boot && same_disk()) {
		memcpy(to, f.on.boot + at, n);
		return true;
	}
	return same_disk() && drives_dmk_read(f.on.drive, f.on.track, f.on.side, at, to, n) == DRIVES_ST_OK;
}

static void card_write(unsigned at, const uint8_t *from, unsigned n) {
	if (!same_disk() || drives_dmk_write(f.on.drive, f.on.track, f.on.side, at, from, n) != DRIVES_ST_OK) {
		f.result |= ST_FAULT;
	}
}

// The piece at pos from the card. Past the track's end, and where the card
// cannot be read, zeros: that makes a CRC wrong.
static void fill(void) {
	const unsigned len = f.on.dmk.track_len;
	f.buf_at = f.pos;
	f.buf_len = sizeof buf;
	if (f.pos < len) {
		const unsigned piece = f.on.boot ? sizeof buf : drives_dmk_piece(f.on.drive, f.on.track, f.on.side, f.pos);
		f.buf_len = piece < len - f.pos ? piece : len - f.pos;
		if (card_read(f.pos, buf, f.buf_len)) {
			return;
		}
	}
	memset(buf, 0, sizeof buf);
}

static void read_from(unsigned pos, bool dd) {
	f.pos = pos;
	f.step = step_of(dd);
}

static uint8_t next(void) {
	if (f.pos - f.buf_at >= f.buf_len) { // before buf_at too: unsigned
		fill();
	}
	const uint8_t b = buf[f.pos - f.buf_at];
	f.pos += f.step;
	return b;
}

static void write_from(unsigned pos, bool dd) {
	f.pos = f.buf_at = pos;
	f.step = step_of(dd);
	f.buf_len = 0;
	f.buf_end = drives_dmk_piece(f.on.drive, f.on.track, f.on.side, pos);
	f.writing = true;
}

static void flush(void) {
	if (f.buf_len) {
		card_write(f.buf_at, buf, f.buf_len);
	}
	f.buf_at = f.pos;
	f.buf_len = 0;
	f.buf_end = sizeof buf;
}

// The next byte, counted into the CRC; what is past the track's end is lost.
static void put(uint8_t b) {
	crc_byte(b);
	for (unsigned i = 0; i < f.step && f.pos < f.on.dmk.track_len; ++i) {
		buf[f.buf_len++] = b;
		++f.pos;
		if (f.buf_len == f.buf_end) {
			flush();
		}
	}
}

static void put_crc(void) {
	const uint16_t crc = f.crc;
	put((uint8_t)(crc >> 8));
	put((uint8_t)crc);
}

// ---- its sectors

// The sector header at `at`.
static id_t read_id(unsigned at, bool dd) {
	id_t id = {.at = (uint16_t)at, .dd = dd};
	uint8_t b[ID_BYTES];
	read_from(at, dd);
	f.crc = dd ? CRC_A1 : CRC_START;
	for (unsigned i = 0; i < ID_BYTES; ++i) {
		b[i] = next();
		crc_byte(b[i]);
	}
	id.track = b[1];
	id.side = b[2];
	id.sector = b[3];
	id.size = b[4];
	id.good = f.crc == 0 && b[0] == 0xfe;
	return id;
}

// Know the sectors of the track under the head. False without a disk, or
// with none of that track and side.
static bool load_track(void) {
	const uint8_t mounts = drives_mounts(f.drive);
	const uint8_t head = f.head[f.drive];
	if (f.on.loaded && f.on.drive == f.drive && f.on.side == f.side && f.on.track == head &&
		f.on.mounts == mounts && !f.away[f.drive] && !f.on.boot) {
		return true;
	}
	f.on.loaded = false;
	f.on.boot = NULL;
	f.on.n = 0;
	f.buf_len = 0;
	if (!dmk_in(f.drive, &f.on.dmk) || head >= f.on.dmk.tracks || f.side >= f.on.dmk.sides) {
		return false;
	}
	drives_dmk_t dmk;
	f.on.boot = drives_dmk(f.drive, &dmk) ? NULL : boot_in(f.drive, &dmk);
	f.on.drive = f.drive;
	f.on.side = f.side;
	f.on.track = head;
	f.on.mounts = mounts;
	if (!card_read(0, table, sizeof table)) {
		return true; // no sectors; looked at again the next time
	}
	for (unsigned i = 0; i < MAX_IDS; ++i) {
		const unsigned p = table[2 * i] | table[2 * i + 1] << 8;
		if (!p) {
			break;
		}
		const unsigned at = p & POINTER_AT;
		if (at < DRIVES_DMK_TABLE || at >= f.on.dmk.track_len) {
			continue;
		}
		const bool dd = p & POINTER_DOUBLE;
		id_t id = read_id(at, dd);
		if (!id.good && f.on.dmk.once && !dd) { // the image may not say which density it is
			const id_t other = read_id(at, true);
			id = other.good ? other : id;
		}
		ids[f.on.n++] = id;
	}
	f.on.loaded = true;
	return true;
}

// The sector, -1: any, with the track register's number and, unless it is
// -1, that side. NULL: the status bits are set.
static id_t *find(int sector, int side) {
	f.result &= (uint8_t)~(ST_NOT_FOUND | ST_CRC);
	if (load_track()) {
		for (unsigned i = 0; i < f.on.n; ++i) {
			id_t *id = &ids[i];
			if (id->dd != double_density() || id->track != f.track || (sector >= 0 && id->sector != sector) ||
				(side >= 0 && (id->side & 1) != side)) {
				continue;
			}
			if (id->good) {
				f.result &= (uint8_t)~ST_CRC;
				return id;
			}
			f.result |= ST_CRC;
		}
	}
	f.result |= ST_NOT_FOUND;
	return NULL;
}

// Find the data of id after its header. The chip looks for the mark so far.
static bool find_data(const id_t *id) {
	read_from(id->at + ID_BYTES * step_of(id->dd), id->dd);
	for (unsigned left = id->dd ? 43 : 30; left > 0; --left) {
		const uint8_t mark = next();
		if (mark >= 0xf8 && mark <= 0xfb) {
			// FA, which the Model I's systems put on the directory, is as
			// good as FB to the chip. But its systems for the Model III want
			// to see the directory's mark there, and so every emulator shows
			// it (dskspec.html in xtrs).
			f.result |= mark != 0xfb ? ST_DELETED : 0;
			f.crc = id->dd ? CRC_A1 : CRC_START;
			crc_byte(mark);
			return true;
		}
	}
	return false;
}

// The gap before the data is the chip's to write, from where its data sheet
// says.
static void write_mark(id_t *id) {
	const unsigned twice = id->dd ? 2 : 1;
	const unsigned step = step_of(id->dd);
	f.written = id;
	write_from(id->at + (ID_BYTES + 11 * twice) * step, id->dd);
	for (unsigned i = 0; i < 6 * twice; ++i) {
		put(0);
	}
	f.crc = CRC_START;
	for (unsigned i = 0; id->dd && i < 3; ++i) {
		put(0xa1);
	}
	const bool deleted = f.command & OPT_DELETED;
	// FA for the reason in find_data: the Model I's systems look for it.
	put(deleted ? (id->dd ? 0xf8 : 0xfa) : 0xfb);
}

// Read or write the sector of the sector register: the command's, or the next.
static void start_sector(void) {
	const bool writing = (f.command & 0xe0) == CMD_WRITE;
	const int side = f.command & OPT_SIDE_CHECK ? (f.command & OPT_SIDE ? 1 : 0) : -1;
	id_t *id = find(f.sector, side);
	if (!id) {
		end_in(NOT_FOUND_NS, 0);
		return;
	}
	if (writing) {
		write_mark(id);
		f.count = 128u << (id->size & 3);
		f.status |= ST_DRQ;
		later(DUE_LOST, LOST_NS);
	} else if (find_data(id)) {
		f.count = 128u << (id->size & 3);
		later(DUE_BYTE, BYTE_NS);
	} else {
		end_in(NOT_FOUND_NS, ST_NOT_FOUND);
	}
}

static void end_sector(void) {
	if (f.command & OPT_MULTIPLE && !(f.result & ST_CRC)) {
		f.status &= (uint8_t)~ST_DRQ;
		later(DUE_SECTOR, BYTE_NS);
	} else {
		end_in(BYTE_NS, 0);
	}
}

// Take the pointers to headers in from .. to - 1 off a track's table; the
// rest goes to table after the pointers that are in it.
static void keep_pointers(unsigned from, unsigned to) {
	const uint8_t *old = buf; // empty: flushed
	if (!card_read(0, buf, DRIVES_DMK_TABLE)) {
		f.result |= ST_FAULT;
		return;
	}
	for (unsigned i = 0; i < MAX_IDS && (old[2 * i] | old[2 * i + 1]) && f.pointers < MAX_IDS; ++i) {
		const unsigned at = (old[2 * i] | old[2 * i + 1] << 8) & POINTER_AT;
		if (at < from || at >= to) {
			table[2 * f.pointers] = old[2 * i];
			table[2 * f.pointers + 1] = old[2 * i + 1];
			++f.pointers;
		}
	}
}

static void write_table(void) {
	memset(table + 2 * f.pointers, 0, sizeof table - 2 * f.pointers);
	card_write(0, table, sizeof table);
	f.on.loaded = false;
}

// What a transfer to the disk leaves behind, whether it came to its end or not.
static void end_writing(void) {
	if (!f.writing) {
		return;
	}
	flush();
	f.writing = false;
	if (f.formatting) {
		f.formatting = false;
		if (f.count) { // cut off: the old sectors after it are still there
			keep_pointers(0, f.pos);
		}
		write_table();
		return;
	}
	// A sector written over the header of one after it (tracks that were
	// made so on purpose) ends that one.
	bool over = false;
	for (unsigned i = 0; i < f.on.n; ++i) {
		over |= ids[i].at > f.written->at && ids[i].at < f.pos;
	}
	if (over) {
		f.pointers = 0;
		keep_pointers(f.written->at + 1u, f.pos);
		write_table();
	}
}

// ---- the commands

static void verify(void) {
	if (f.command & OPT_VERIFY) {
		find(-1, -1);
	}
}

static void seek(int tracks) {
	int to = f.head[f.drive] + tracks;
	f.head[f.drive] = (uint8_t)(to < 0 ? 0 : to > 255 ? 255 : to);
	verify();
	end_in(SEEK_NS, 0);
}

static void step(uint8_t command) {
	if ((command & 0xe0) == CMD_STEP_IN) {
		f.direction = 1;
	} else if ((command & 0xe0) == CMD_STEP_OUT) {
		f.direction = -1;
	}
	if (command & OPT_UPDATE) {
		f.track = (uint8_t)(f.track + f.direction);
	}
	seek(f.direction);
}

static uint32_t angle_ns(void) {
	return (uint32_t)(f.board->now_ns() % TURN_NS);
}

// The header that comes by next, in this density, whatever is in it.
static void read_address(void) {
	const unsigned now = (unsigned)((uint64_t)angle_ns() * TURN_BYTES / TURN_NS);
	const id_t *first = NULL, *id = NULL;
	unsigned place = 0;
	load_track();
	for (unsigned i = 0; i < f.on.n && !id; ++i) {
		if (ids[i].dd != double_density()) {
			continue;
		}
		place = (ids[i].at - DRIVES_DMK_TABLE) * (f.on.dmk.once && !ids[i].dd ? 2 : 1);
		first = first ? first : &ids[i];
		id = place > now ? &ids[i] : NULL;
	}
	if (!first) {
		end_in(5 * TURN_NS, ST_NOT_FOUND);
		return;
	}
	if (!id) { // after the index hole
		id = first;
		place = (id->at - DRIVES_DMK_TABLE) * (f.on.dmk.once && !id->dd ? 2 : 1) + TURN_BYTES;
	}
	f.crc = id->dd ? CRC_A1 : CRC_START;
	read_from(id->at, id->dd);
	crc_byte(next());
	f.count = ID_BYTES - 1;
	later(DUE_BYTE, (place - now) * (TURN_NS / TURN_BYTES));
}

// Read or write all of the track.
static void whole_track(bool write) {
	drives_dmk_t dmk;
	if (!dmk_in(f.drive, &dmk)) {
		return; // waits for an index hole, forever
	}
	if (write && dmk.write_protected) {
		end_in(BYTE_NS, ST_PROTECTED);
		return;
	}
	if (!load_track()) { // the image has no such track
		end_in(TURN_NS, write ? ST_FAULT : 0);
		return;
	}
	f.count = TURN_BYTES;
	if (write) {
		write_from(DRIVES_DMK_TABLE, double_density());
		f.formatting = true;
		f.mark = false;
		f.pointers = 0;
	} else {
		read_from(DRIVES_DMK_TABLE, double_density());
	}
	f.status |= ST_DRQ;
	later(DUE_LOST, LOST_NS);
}

static void force_interrupt(uint8_t command) {
	f.status = 0;
	if (command & OPT_NOW) {
		f.board->intrq(true);
	} else if (command & OPT_INDEX) {
		later(DUE_INDEX, TURN_NS - angle_ns());
	}
}

static void start_command(uint8_t command) {
	end_writing();
	nothing_due();
	f.board->intrq(false);
	f.command = command;
	f.count = 0;
	f.result = 0;
	if ((command & 0xf0) == CMD_FORCE) {
		force_interrupt(command);
		return;
	}
	f.status = ST_BUSY;
	drives_dmk_t dmk;
	switch (command & 0xf0) {
	case CMD_RESTORE:
		f.track = 0;
		seek(-255);
		break;
	case CMD_SEEK: {
		const int tracks = f.data - f.track;
		f.track = f.data;
		seek(tracks);
		break;
	}
	case CMD_READ:
	case CMD_READ | OPT_MULTIPLE:
		start_sector();
		break;
	case CMD_WRITE:
	case CMD_WRITE | OPT_MULTIPLE:
		if (dmk_in(f.drive, &dmk) && dmk.write_protected) {
			end_in(BYTE_NS, ST_PROTECTED);
		} else {
			start_sector();
		}
		break;
	case CMD_READ_ADDRESS:
		read_address();
		break;
	case CMD_READ_TRACK:
		whole_track(false);
		break;
	case CMD_WRITE_TRACK:
		whole_track(true);
		break;
	default:
		step(command);
		break;
	}
}

void wd1793_due(void) {
	const due_t due = f.due;
	f.due = DUE_NOTHING;
	switch (due) {
	case DUE_BYTE:
		f.status |= ST_DRQ | (f.result & ST_DELETED);
		later(DUE_LOST, LOST_NS);
		break;
	case DUE_SECTOR:
		end_writing();
		++f.sector;
		f.status &= (uint8_t)~ST_DELETED;
		f.result &= (uint8_t)~ST_DELETED;
		start_sector();
		break;
	case DUE_LOST:
		end_writing();
		f.count = 0;
		f.result |= ST_LOST;
		// fall through
	case DUE_DONE:
		f.status = (uint8_t)((f.status & ~(ST_BUSY | ST_DRQ)) | f.result);
		f.board->intrq(true);
		break;
	case DUE_INDEX:
		f.board->intrq(true);
		break;
	case DUE_NOTHING:
		break;
	}
}

bool wd1793_waits(void) {
	return f.select & SEL_WAIT && (f.due == DUE_BYTE || f.due == DUE_SECTOR || f.due == DUE_DONE);
}

// ---- the data register

static uint8_t read_data(void) {
	if (!(f.status & ST_DRQ) || !f.count) {
		return f.data;
	}
	const uint8_t kind = f.command & 0xf0;
	if ((kind & 0xe0) == CMD_WRITE || kind == CMD_WRITE_TRACK) {
		return f.data;
	}
	f.data = next();
	if (kind == CMD_READ_TRACK) {
		const unsigned bytes = double_density() ? 1 : 2;
		f.count -= bytes < f.count ? bytes : f.count;
		if (!f.count) {
			end_in(BYTE_NS, 0);
		}
		return f.data;
	}
	crc_byte(f.data);
	if (kind == CMD_READ_ADDRESS && f.count == ID_BYTES - 1) {
		f.sector = f.data; // the track's number: so the data sheet
	}
	if (--f.count == 0) {
		if (kind != CMD_READ_ADDRESS) { // which has read its CRC as data
			crc_byte(next());
			crc_byte(next());
		}
		f.result |= f.crc ? ST_CRC : 0;
		if (kind == CMD_READ_ADDRESS) {
			end_in(BYTE_NS, 0);
		} else {
			end_sector();
		}
	}
	return f.data;
}

// A byte of a track being formatted: some stand for what cannot be sent as
// data (the 1793's data sheet).
static void format_byte(uint8_t b) {
	const bool dd = double_density();
	const unsigned bytes = dd ? 1 : 2;
	if (f.count <= bytes) {
		f.count = 0;
		end_writing();
		end_in(BYTE_NS, 0);
		return;
	}
	f.count -= bytes;
	const bool after_mark = f.mark;
	f.mark = false;
	if (b == 0xf7) {
		put_crc();
		f.count -= bytes < f.count ? bytes : f.count - 1;
		return;
	}
	if (dd && b == 0xf5) {
		f.crc = CRC_2_A1;
		f.mark = true;
		b = 0xa1;
	} else if (dd && b == 0xf6) {
		b = 0xc2;
	} else if (!dd && b >= 0xf8 && b <= 0xfe && b != 0xfd) {
		f.crc = CRC_START;
	}
	if (b == 0xfe && (!dd || after_mark) && f.pointers < MAX_IDS && f.pos < f.on.dmk.track_len) {
		const unsigned p = f.pos | (dd ? POINTER_DOUBLE : 0);
		table[2 * f.pointers] = (uint8_t)p;
		table[2 * f.pointers + 1] = (uint8_t)(p >> 8);
		++f.pointers;
	}
	put(b);
}

static void write_data(uint8_t b) {
	f.data = b;
	if (!(f.status & ST_DRQ) || !f.writing) {
		return;
	}
	if (f.formatting) {
		format_byte(b);
		return;
	}
	put(b);
	if (--f.count == 0) {
		put_crc();
		end_writing();
		end_sector();
	}
}

// ---- the ports

static uint8_t read_status(void) {
	if (!f.present) {
		return 0xff;
	}
	f.board->intrq(false);
	uint8_t status = f.status;
	if (f.command < CMD_READ || (f.command & 0xf0) == CMD_FORCE) {
		drives_dmk_t dmk;
		// Without a disk nothing covers the hole's light.
		const bool in = dmk_in(f.drive, &dmk);
		status |= !in || angle_ns() < INDEX_NS ? ST_INDEX : 0;
		status |= in && dmk.write_protected ? ST_PROTECTED : 0;
		status |= f.head[f.drive] == 0 ? ST_TRACK0 : 0;
		status |= f.ready ? ST_HEAD : 0;
	}
	return f.ready ? status : status | ST_NOT_READY;
}

uint8_t wd1793_read(unsigned reg) {
	return reg == 0 ? read_status() : reg == 1 ? f.track : reg == 2 ? f.sector : read_data();
}

void wd1793_write(unsigned reg, uint8_t value) {
	if (reg == 0) {
		start_command(value);
	} else if (reg == 1) {
		f.track = value;
	} else if (reg == 2) {
		f.sector = value;
	} else {
		write_data(value);
	}
}

// The systems write it for every byte of a transfer.
void wd1793_select(uint8_t value) {
	f.select = value;
	f.ready = value & SEL_DRIVES;
	if (!f.ready) {
		return;
	}
	f.side = value & SEL_SIDE ? 1 : 0;
	f.drive = value & 1 ? 0 : value & 2 ? 1 : value & 4 ? 2 : 3;
	if (!f.motor_left) {
		f.board->motor(true);
	}
	f.motor_left = MOTOR_TICKS;
}

void wd1793_tick(void) {
	for (unsigned d = 0; d < WD1793_DRIVES; ++d) {
		const uint8_t mounts = drives_mounts(d);
		if (mounts != f.mounts[d]) {
			f.mounts[d] = mounts;
			f.away[d] = CHANGE_TICKS;
		} else if (f.away[d]) {
			--f.away[d];
		}
	}
	if (f.motor_left && --f.motor_left == 0) {
		f.ready = false;
		if (f.due == DUE_LOST) { // nobody reads or writes on
			f.board->cancel();
			wd1793_due();
		}
		f.board->motor(false);
	}
}

bool wd1793_present(void) {
	return f.present;
}

void wd1793_reset(const wd1793_board_t *board) {
	if (f.board) {
		end_writing();
		nothing_due();
	}
	drives_dmk_t dmk;
	uint8_t head[WD1793_DRIVES];
	memcpy(head, f.head, sizeof head); // the drives have no reset
	memset(&f, 0, sizeof f);
	memcpy(f.head, head, sizeof head);
	f.board = board;
	f.direction = 1;
	for (unsigned d = 0; d < WD1793_DRIVES; ++d) {
		f.mounts[d] = drives_mounts(d);
	}
	f.present = drives_dmk(0, &dmk) || boot_in(0, &dmk);
}
