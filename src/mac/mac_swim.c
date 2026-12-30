// The floppy drive: the SWIM1 (an IWM, which 800 KB disks in GCR are read with,
// and Apple's own controller, "ISM", for 1.4 MB ones in MFM), and Sony's drive
// behind it, a SuperDrive. By bytes, not by flux: the next byte is there as soon
// as the Mac looks for it, so a disk is as fast as the CPU, and no byte is lost
// when the CPU stops for a while.
//
// The registers, the drive's lines and the tracks' layout are from MAME's
// swim1.cpp, iwm.cpp, floppy.cpp and flopimg.cpp (Olivier Galibert, Nathan Woods,
// Miodrag Milanovic, BSD-3-Clause: docs/licenses/MAME-maclc-BSD-3-Clause.txt);
// the code is ours.

#include <string.h>

#include "dvt_macros.h"
#include "mac_internal.h"

#define SECTOR 512u
#define TRACKS 80u
#define TAGS 12u // before a GCR sector's data: a file's number and so on, kept nowhere
#define MFM_SECTORS 18u

// ---- the disk

// Both sides of a track: the line that selects the head also asks for half of the
// drive's signals, so it changes all the time.
static uint8_t track_data[2][MFM_SECTORS * SECTOR] DVT_PSRAM_BSS(mac_swim);
static int track_there[2]; // the track in track_data, -1: none

static struct {
	uint8_t track;
	bool outward, motor_off;
	bool mfm;     // the drive's mode, as the Mac has set it
	bool changed; // another disk since the Mac last asked
	bool ejected;
	uint8_t head;
} drive;

static const mac_disk_t *disk(void) {
	const mac_disk_t *d = mac_config->floppy;
	return d && d->blocks && !drive.ejected ? d : NULL;
}

static bool high_density(void) {
	return disk() && disk()->blocks == 2u * TRACKS * MFM_SECTORS;
}

static unsigned sides(void) {
	return disk()->blocks > 800u ? 2 : 1;
}

static unsigned sectors_of(unsigned track) {
	return high_density() ? MFM_SECTORS : 12u - track / 16u;
}

// The first block of the track under the head.
static uint32_t track_block(void) {
	uint32_t block = 0;
	for (unsigned t = 0; t < drive.track; ++t) {
		block += sectors_of(t);
	}
	return block * sides() + (drive.head ? sectors_of(drive.track) : 0);
}

static bool have_track(void) {
	int *there = &track_there[drive.head];
	if (drive.head >= sides()) {
		return false;
	}
	if (*there != drive.track) {
		const bool ok = disk()->read(disk(), track_block(), sectors_of(drive.track), track_data[drive.head]);
		*there = ok ? drive.track : -1;
	}
	return *there == drive.track;
}

static void forget_tracks(void) {
	track_there[0] = track_there[1] = -1;
}

static void put_sector(unsigned s, const uint8_t *data) {
	if (!disk() || !disk()->write || s >= sectors_of(drive.track) || !have_track()) {
		return;
	}
	uint8_t *at = track_data[drive.head] + s * SECTOR;
	memcpy(at, data, SECTOR);
	if (!disk()->write(disk(), track_block() + s, 1, at)) {
		forget_tracks(); // what the disk has: the Mac finds out when it reads it again
	}
}

// ---- a sector as it is on the disk, in GCR or MFM

static uint8_t raw[768]; // the one under the head, with its header and gaps
static unsigned raw_n, raw_at, raw_sector;
static int raw_track = -1; // twice the track, and the side

static const uint8_t nibbles[64] = {
	0x96, 0x97, 0x9a, 0x9b, 0x9d, 0x9e, 0x9f, 0xa6, 0xa7, 0xab, 0xac, 0xad, 0xae, 0xaf, 0xb2, 0xb3,
	0xb4, 0xb5, 0xb6, 0xb7, 0xb9, 0xba, 0xbb, 0xbc, 0xbd, 0xbe, 0xbf, 0xcb, 0xcd, 0xce, 0xcf, 0xd3,
	0xd6, 0xd7, 0xd9, 0xda, 0xdb, 0xdc, 0xdd, 0xde, 0xdf, 0xe5, 0xe6, 0xe7, 0xe9, 0xea, 0xeb, 0xec,
	0xed, 0xee, 0xef, 0xf2, 0xf3, 0xf4, 0xf5, 0xf6, 0xf7, 0xf9, 0xfa, 0xfb, 0xfc, 0xfd, 0xfe, 0xff,
};
static uint8_t values[256]; // back: made from nibbles

#define GCR_GAP 10u
#define GCR_GAP_2 6u
#define GCR_BYTES (TAGS + SECTOR)      // in groups of three, the last of two
#define GCR_NIBBLES (GCR_BYTES / 3u * 4u + 3u + 4u) // and the checksum's four

static void add(uint8_t v) {
	raw[raw_n++] = v;
}

static void add_n(uint8_t v, unsigned n) {
	while (n--) {
		add(v);
	}
}

// Three bytes as four nibbles, the high bits first; n: how many of the bytes.
static void add_group(const uint8_t v[3], unsigned n) {
	add(nibbles[(v[0] >> 6) << 4 | (v[1] >> 6) << 2 | v[2] >> 6]);
	for (unsigned i = 0; i < n; ++i) {
		add(nibbles[v[i] & 63u]);
	}
}

// Sony's checksum, which also scrambles the bytes: over three of them, `plain`
// after decoding or before encoding, `other` the other form.
typedef struct {
	uint8_t a, b, c;
} gcr_sum_t;

static void gcr_step(gcr_sum_t *s, const uint8_t in[3], uint8_t out[3], bool decode, bool last) {
	s->c = (uint8_t)(s->c << 1 | s->c >> 7);
	out[0] = in[0] ^ s->c;
	const unsigned a = s->a + (decode ? out[0] : in[0]) + (s->c & 1u);
	s->a = (uint8_t)a;
	out[1] = in[1] ^ s->a;
	const unsigned b = s->b + (decode ? out[1] : in[1]) + (a >> 8);
	s->b = (uint8_t)b;
	out[2] = last ? 0 : in[2] ^ s->b;
	if (!last) {
		s->c = (uint8_t)(s->c + (decode ? out[2] : in[2]) + (b >> 8));
	}
}

static void make_gcr(void) {
	const uint8_t high = (uint8_t)(drive.track >> 6 | (drive.head ? 0x20u : 0));
	const uint8_t format = sides() == 2 ? 0x22 : 0x02;
	const uint8_t head[4] = {drive.track & 63u, (uint8_t)raw_sector, high, format};
	add_n(0xff, GCR_GAP);
	add(0xd5);
	add(0xaa);
	add(0x96);
	for (unsigned i = 0; i < 4; ++i) {
		add(nibbles[head[i]]);
	}
	add(nibbles[(head[0] ^ head[1] ^ head[2] ^ head[3]) & 63u]);
	add(0xde);
	add(0xaa);
	add_n(0xff, GCR_GAP_2);
	add(0xd5);
	add(0xaa);
	add(0xad);
	add(nibbles[raw_sector]);
	const uint8_t *data = track_data[drive.head] + raw_sector * SECTOR;
	gcr_sum_t sum = {0};
	for (unsigned i = 0; i < GCR_BYTES; i += 3) {
		uint8_t in[3], out[3];
		for (unsigned k = 0; k < 3; ++k) {
			in[k] = i + k < TAGS || i + k >= GCR_BYTES ? 0 : data[i + k - TAGS];
		}
		const bool last = i + 3 > GCR_BYTES;
		gcr_step(&sum, in, out, false, last);
		// The high bits of the byte that is not there are the checksum's.
		if (last) {
			out[2] = sum.b;
		}
		add_group(out, last ? 2 : 3);
	}
	add_group((const uint8_t[3]){sum.a, sum.b, sum.c}, 3);
	add(0xde);
	add(0xaa);
	add_n(0xff, 2);
}

#define MFM_SYNC 12u
#define MFM_ID (MFM_SYNC)                   // the first of the marks before the header
#define MFM_ID_END (MFM_ID + 4u + 4u + 2u)
#define MFM_DATA (MFM_ID_END + 22u + 12u)   // before the data
#define MFM_DATA_END (MFM_DATA + 4u + SECTOR + 2u)
#define MFM_MARK 0xa1u

static uint16_t crc_of(const uint8_t *p, unsigned n) {
	uint16_t crc = 0xffff;
	while (n--) {
		crc ^= (uint16_t)(*p++ << 8);
		for (unsigned i = 0; i < 8; ++i) {
			crc = (uint16_t)(crc << 1 ^ (crc & 0x8000u ? 0x1021u : 0));
		}
	}
	return crc;
}

static void add_crc(unsigned from) {
	const uint16_t crc = crc_of(raw + from, raw_n - from);
	add((uint8_t)(crc >> 8));
	add((uint8_t)crc);
}

static void make_mfm(void) {
	add_n(0, MFM_SYNC);
	add_n(MFM_MARK, 3);
	add(0xfe);
	add(drive.track);
	add(drive.head);
	add((uint8_t)(raw_sector + 1u));
	add(2); // 512 bytes
	add_crc(MFM_ID);
	add_n(0x4e, 22);
	add_n(0, 12);
	add_n(MFM_MARK, 3);
	add(0xfb);
	memcpy(raw + raw_n, track_data[drive.head] + raw_sector * SECTOR, SECTOR);
	raw_n += SECTOR;
	add_crc(MFM_DATA);
	add_n(0x4e, 54);
}

// The sector after s on the disk. GCR ones are interleaved: 0, 6, 1, 7... Mac OS
// looks for sector 0 right after the last one it has formatted.
static unsigned sector_after(unsigned s) {
	const unsigned n = sectors_of(drive.track);
	if (high_density()) {
		return (s + 1u) % n;
	}
	const unsigned half = (n + 1u) / 2u;
	if (s < half) {
		return s + half < n ? s + half : 0;
	}
	return (s - half + 1u) % half;
}

static bool mfm_mark(unsigned at) {
	return (at >= MFM_ID && at < MFM_ID + 3u) || (at >= MFM_DATA && at < MFM_DATA + 3u);
}

// The sector under the head in raw; false: nothing to be read there. mfm: what
// the controller reads.
static bool have_raw(bool mfm) {
	if (!disk() || drive.motor_off || mfm != high_density() || !have_track()) {
		return false;
	}
	const int here = drive.track * 2 + drive.head;
	if (raw_track != here) { // the same place on it: the start of a sector
		raw_track = here;
		raw_sector %= sectors_of(drive.track);
		raw_at = raw_n = 0;
	}
	if (raw_at >= raw_n) {
		if (raw_n) {
			raw_sector = sector_after(raw_sector);
		}
		raw_at = raw_n = 0;
		if (mfm) {
			make_mfm();
		} else {
			make_gcr();
		}
	}
	return true;
}

// ---- what the Mac writes

static struct {
	uint32_t last;  // GCR: the last nibbles
	uint8_t marks;  // MFM: the marks before
	enum { W_NONE, W_HEADER, W_DATA, W_TYPE } state;
	unsigned n;
	uint8_t sector;
	uint8_t bytes[SECTOR + TAGS];
	gcr_sum_t sum;
	uint8_t group[4];
} writing;

// The sector at s has gone past: the next one comes.
static void past_sector(unsigned s) {
	raw_track = drive.track * 2 + drive.head;
	raw_sector = s;
	raw_n = raw_at = 1;
}

static void write_gcr(uint8_t v) {
	writing.last = writing.last << 8 | v;
	const uint32_t last = writing.last & 0xffffffu;
	if (last == 0xd5aa96u) {
		writing.state = W_HEADER;
		writing.n = 0;
		return;
	}
	if (last == 0xd5aaadu) {
		writing.state = W_TYPE;
		return;
	}
	if (writing.state == W_TYPE) {
		writing.sector = values[v];
		writing.state = W_DATA;
		writing.n = 0;
		writing.sum = (gcr_sum_t){0};
		return;
	}
	if (writing.state != W_DATA) {
		return;
	}
	writing.group[writing.n % 4u] = values[v];
	++writing.n;
	const bool last_group = writing.n == GCR_NIBBLES - 4u;
	if (writing.n == GCR_NIBBLES) {
		const uint8_t *g = writing.group; // the checksum's four are one off a group
		const uint8_t a = (uint8_t)((g[3] >> 4 & 3u) << 6 | g[0]);
		const uint8_t b = (uint8_t)((g[3] >> 2 & 3u) << 6 | g[1]);
		const uint8_t c = (uint8_t)((g[3] & 3u) << 6 | g[2]);
		writing.state = W_NONE;
		if (a == writing.sum.a && b == writing.sum.b && c == writing.sum.c) {
			put_sector(writing.sector, writing.bytes + TAGS);
			past_sector(writing.sector);
		} else {
			TRACE("floppy: a sector's checksum is wrong\n");
		}
	} else if (writing.n < GCR_NIBBLES - 4u ? writing.n % 4u == 0 : last_group) {
		const uint8_t *g = writing.group;
		const uint8_t in[3] = {(uint8_t)((g[0] >> 4 & 3u) << 6 | g[1]), (uint8_t)((g[0] >> 2 & 3u) << 6 | g[2]),
			(uint8_t)((g[0] & 3u) << 6 | (last_group ? 0 : g[3]))};
		uint8_t out[3];
		const unsigned at = (writing.n - 1u) / 4u * 3u;
		gcr_step(&writing.sum, in, out, true, last_group);
		memcpy(writing.bytes + at, out, last_group ? 2 : 3);
	}
}

static void write_mfm(uint8_t v, bool mark) {
	if (mark) {
		if (writing.state != W_TYPE) {
			writing.marks = 0;
		}
		writing.state = W_TYPE;
		++writing.marks;
		return;
	}
	switch (writing.state) {
	case W_TYPE:
		writing.n = 0;
		writing.state = v == 0xfe ? W_HEADER : v == 0xfb || v == 0xfa ? W_DATA : W_NONE;
		if (writing.state == W_DATA) {
			writing.sector = (uint8_t)raw_sector;
		}
		break;
	case W_HEADER:
		writing.bytes[writing.n++] = v;
		if (writing.n == 4) {
			writing.state = W_NONE;
			past_sector(writing.bytes[2] ? writing.bytes[2] - 1u : 0);
		}
		break;
	case W_DATA:
		writing.bytes[writing.n++] = v;
		if (writing.n == SECTOR) {
			writing.state = W_NONE;
			put_sector(writing.sector, writing.bytes);
			past_sector(writing.sector);
		}
		break;
	default:
		break;
	}
}

// ---- the drive's lines

// MFM bytes written: while the Mac writes, the disk turns by them and not by the
// time. It formats a track from one index pulse to the next, and gives up when
// that is not there after a turn's bytes.
#define TURN_BYTES 12500u
static uint32_t written;
static bool ism_writing(void);

static uint8_t phases; // CA0 to CA2 and the strobe; bits 4 to 7: the ISM's, which it drives

static unsigned line_of(void) {
	return (phases & 7u) | (unsigned)drive.head << 3;
}

static unsigned rpm(void) {
	static const uint16_t zones[5] = {394, 429, 472, 525, 590};
	return drive.mfm ? 300u : zones[drive.track / 16u];
}

// How far the disk has turned, in parts of n.
static unsigned turned(unsigned n) {
	const uint32_t turn_ns = 60000000u / rpm() * 1000u;
	return (unsigned)(mac_now() % turn_ns * n / turn_ns);
}

static bool sense(bool selected) {
	if (!selected) {
		return true;
	}
	const bool turning = disk() && !drive.motor_off;
	switch (line_of()) {
	case 0x0:
		return drive.outward;
	case 0x2:
		return drive.motor_off;
	case 0x3:
		return drive.changed;
	case 0x4: // the index pulse
	case 0xc:
		return !turning || (ism_writing() ? written % TURN_BYTES * 100u / TURN_BYTES : turned(100)) >= 2;
	case 0x7: // there is a drive
		return false;
	case 0x8:
		return !disk();
	case 0x9:
		return !disk() || disk()->write;
	case 0xa:
		return drive.track != 0;
	case 0xb:
		return turning && turned(120) & 1u;
	case 0xd:
		return drive.mfm;
	case 0xe:
		return !turning; // ready at once
	case 0xf: // the hole of a 1.4 MB disk
		return !high_density();
	default: // no step under way, a SuperDrive, two sides
		return true;
	}
}

static void set_phases(uint8_t v, bool selected) {
	const bool strobe = v & ~phases & 8u;
	phases = v;
	if (!strobe || !selected) {
		return;
	}
	TRACE("floppy: command %x at track %u\n", line_of(), drive.track);
	switch (line_of()) {
	case 0x0:
		drive.outward = false;
		break;
	case 0x4:
		drive.outward = true;
		break;
	case 0x1:
		if (drive.outward) {
			drive.track -= drive.track > 0;
		} else {
			drive.track += drive.track < TRACKS - 1u;
		}
		break;
	case 0x2:
		drive.motor_off = false;
		break;
	case 0x6:
		drive.motor_off = true;
		break;
	case 0x7:
		drive.ejected = true;
		drive.motor_off = true;
		forget_tracks();
		break;
	case 0x9:
		drive.mfm = true;
		break;
	case 0xc:
		drive.changed = false;
		break;
	case 0xd:
		drive.mfm = false;
		break;
	default:
		break;
	}
}

// ---- the IWM

#define IWM_ENABLE 0x10u
#define IWM_SECOND 0x20u // the other drive: there is none
#define IWM_Q6 0x40u
#define IWM_Q7 0x80u
static struct {
	uint8_t lines; // from bit 4 on
	uint8_t mode;
	uint8_t knock; // so far into the knock that opens the ISM
	uint8_t idle;  // looks at the handshake since the last byte written
} iwm;

// ---- the ISM

#define ISM_CLEAR 0x01u // the FIFO
#define ISM_DRIVE 0x02u
#define ISM_SECOND 0x04u
#define ISM_ACTION 0x08u
#define ISM_WRITE 0x10u
#define ISM_ON 0x40u // it, and not the IWM
#define ISM_MOTOR 0x80u
static struct {
	uint8_t mode, setup, error, param_at;
	uint8_t param[16];
} ism;

static bool ism_writing(void) {
	return (ism.mode & (ISM_ON | ISM_WRITE)) == (ISM_ON | ISM_WRITE);
}

static bool selected(void) {
	return ism.mode & ISM_ON ? (ism.mode & (ISM_MOTOR | ISM_DRIVE)) == (ISM_MOTOR | ISM_DRIVE)
		: (iwm.lines & (IWM_ENABLE | IWM_SECOND)) == IWM_ENABLE;
}

static void iwm_touch(unsigned reg) {
	const uint8_t bit = (uint8_t)(1u << (reg >> 1));
	if (reg < 8) {
		set_phases(reg & 1u ? phases | bit : (uint8_t)(phases & ~bit), selected());
		return;
	}
	const bool wrote = iwm.lines & IWM_Q7;
	iwm.lines = reg & 1u ? iwm.lines | bit : (uint8_t)(iwm.lines & ~bit);
	if (!wrote && iwm.lines & IWM_Q7) {
		memset(&writing, 0, sizeof writing);
		iwm.idle = 0;
	}
}

static uint8_t iwm_read(unsigned reg) {
	iwm_touch(reg);
	switch (iwm.lines & (IWM_Q7 | IWM_Q6)) {
	case 0:
		if (!(iwm.lines & IWM_ENABLE)) {
			return 0xff;
		}
		return selected() && have_raw(false) ? raw[raw_at++] : 0;
	case IWM_Q6:
		return (uint8_t)((iwm.mode & 0x1fu) | (iwm.lines & IWM_ENABLE ? 0x20u : 0) | (sense(selected()) ? 0x80u : 0));
	case IWM_Q7: // always room for a byte; without one for a while, the last is out
		iwm.idle += iwm.idle < 4;
		return iwm.idle < 4 ? 0xff : 0xbf;
	default:
		return 0xff;
	}
}

static void iwm_write(unsigned reg, uint8_t v) {
	iwm_touch(reg);
	const uint8_t was = iwm.knock;
	if (reg == 15) {
		static const uint8_t knock[4] = {0x40, 0, 0x40, 0x40};
		if ((v & 0x40u) == knock[iwm.knock] && ++iwm.knock == 4) {
			iwm.knock = 0;
			ism.mode |= ISM_ON;
			TRACE("floppy: ISM\n");
			return;
		}
	}
	if (iwm.knock == was) {
		iwm.knock = 0;
	}
	if ((iwm.lines & (IWM_Q7 | IWM_Q6)) == (IWM_Q7 | IWM_Q6) && reg & 1u) {
		if (!(iwm.lines & IWM_ENABLE)) {
			iwm.mode = v;
		} else if (selected() && !drive.motor_off && disk() && !high_density()) {
			iwm.idle = 0;
			write_gcr(v);
		}
	}
}

static bool ism_reading(void) {
	return (ism.mode & (ISM_ACTION | ISM_WRITE)) == ISM_ACTION && selected() && have_raw(true);
}

// The controller waits for the marks before a header or the data.
static void ism_find_mark(void) {
	while (ism_reading() && !mfm_mark(raw_at)) {
		++raw_at;
	}
}

static uint8_t ism_read(unsigned reg) {
	switch (reg & 7u) {
	case 0: // a byte; not a mark
	case 1: // a byte or a mark
		if (!ism_reading()) {
			ism.error |= ism.error ? 0 : 0x04;
			return 0xff;
		}
		if (!(reg & 1u) && mfm_mark(raw_at) && !ism.error) {
			ism.error |= 0x02;
		}
		return raw[raw_at++];
	case 2: {
		const uint8_t v = ism.error;
		ism.error = 0;
		return v;
	}
	case 3: {
		const uint8_t v = ism.param[ism.param_at];
		ism.param_at = (ism.param_at + 1u) & 15u;
		return v;
	}
	case 4:
		return phases;
	case 5:
		return ism.setup;
	case 6:
		return ism.mode;
	default: { // the handshake
		uint8_t v = (uint8_t)((sense(selected()) ? 0x0cu : 0) | (ism.error ? 0x20u : 0));
		if (ism.mode & ISM_WRITE) {
			v |= 0xc0;
		} else if (ism_reading()) {
			// Two bytes there. Bit 1: the CRC does not come out with the next one.
			v |= 0xc0u | (mfm_mark(raw_at) ? 1u : 0) | (raw_at == MFM_ID_END - 1u || raw_at == MFM_DATA_END - 1u ? 0 : 2u);
		}
		return v;
	}
	}
}

static void ism_write(unsigned reg, uint8_t v) {
	const uint8_t was = ism.mode;
	switch (reg & 7u) {
	case 0:
	case 1:
		if (ism.mode & ISM_WRITE && selected() && high_density() && !drive.motor_off) {
			write_mfm(v, reg & 1u);
		}
		++written;
		break;
	case 2: // the CRC goes out
		written += 2;
		break;
	case 3:
		ism.param[ism.param_at] = v;
		ism.param_at = (ism.param_at + 1u) & 15u;
		break;
	case 4:
		set_phases(v, selected());
		break;
	case 5:
		ism.setup = v;
		break;
	case 6:
		ism.mode &= (uint8_t)~v;
		ism.param_at = 0;
		break;
	default:
		ism.mode |= v;
		break;
	}
	if (ism.mode != was) {
		TRACE("floppy: ISM mode %02x\n", ism.mode);
	}
	if ((ism.mode & ~was) & ISM_WRITE) {
		memset(&writing, 0, sizeof writing);
	}
	if ((ism.mode & ~was) & ISM_ACTION) {
		ism_find_mark();
	}
}

// ---- the Mac's side

uint8_t mac_swim_read(unsigned reg) {
	return ism.mode & ISM_ON ? ism_read(reg) : iwm_read(reg);
}

void mac_swim_write(unsigned reg, uint8_t v) {
	if (ism.mode & ISM_ON) {
		ism_write(reg, v);
	} else {
		iwm_write(reg, v);
	}
}

void mac_swim_head(bool upper) {
	drive.head = upper;
}

void mac_floppy_changed(void) {
	drive.ejected = false;
	drive.changed = true;
	forget_tracks();
	raw_track = -1;
	raw_sector = 0;
}

bool mac_floppy_ejected(void) {
	return drive.ejected;
}

void mac_swim_reset(void) {
	memset(&iwm, 0, sizeof iwm);
	memset(&ism, 0, sizeof ism);
	memset(&writing, 0, sizeof writing);
	const bool ejected = drive.ejected; // it stays out over a restart
	memset(&drive, 0, sizeof drive);
	drive.ejected = ejected;
	drive.motor_off = drive.changed = drive.mfm = true;
	phases = 0;
	forget_tracks();
	raw_track = -1;
	raw_sector = 0;
	for (unsigned i = 0; i < COUNT(nibbles); ++i) {
		values[nibbles[i]] = (uint8_t)i;
	}
}
