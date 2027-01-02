// The commands, their bytes and errors are FreHD's (Frederic Vecoven's
// trs_extra.c, github.com/fvecoven/FreHDv1, GPL-3.0), written from what it and
// its programs do: none of its code is here.

#include "trs80_frehd.h"

#include <stdio.h>
#include <string.h>

#include "datetime.h"
#include "drives.h"
#include "trs80.h"
#include "trs80_boot.h"
#include "trs80_hard.h"
#include "xferfile.h"

enum {
	CMD_VERSION,
	CMD_GET_TIME,
	CMD_SET_TIME,
	CMD_OPEN,
	CMD_READ,
	CMD_WRITE,
	CMD_CLOSE,
	CMD_BOOTLOADER,
	CMD_OPEN_DIR,
	CMD_READ_DIR,
	CMD_MOUNT,
	CMD_SEEK,
	CMD_DRIVES,
	CMD_FLOPPY,
	CMD_HEADER,
	CMD_ERASE = 0x40, // ours, not FreHD's: a file deleted, its path as CMD_OPEN's without the mode
};

#define DONE (HARD_ST_READY | HARD_ST_SEEK_DONE)
#define DISK_FULL 20 // after FatFs's own

// The version it answers as: what it can do is that one's.
#define VERSION_MAJOR 2
#define VERSION_MINOR 17

#define MOUNT_CREATE 0x02
#define MOUNT_READ_ONLY 0x04

#define NAME_MAX 12

static struct {
	uint8_t command, error;
	uint8_t size; // 0: 256
	uint8_t at;
	bool waiting; // for size bytes, to go on with the command
	bool list_images, list_more; // the listing is the images', and goes on with /XFER
	uint8_t buf[256];
	// What FREHD_COMMAND reads: FEh first, then these
	const uint8_t *boot;
	unsigned boot_left;
	bool boot_first;
} f;

// Whether hard disk 0 has a system, as of this mount and these writes.
static struct {
	bool known, is;
	uint8_t mounts, writes;
	unsigned drive;
} sys;

void trs80_frehd_reset(void) {
	xfer_reset();
	memset(&f, 0, sizeof f);
}

// ---- starting from the hard disk

#define BOOT_SECTOR 1  // on cylinder 0
#define SYS0_SECTOR 4  // on the directory's cylinder: its entry
#define ENTRY_SYSTEM 0x50 // in use, and a system file

static bool read_system(unsigned drive) {
	drives_hdv_t k;
	uint8_t *const sector = f.buf; // no command is under way in the ROM's code
	if (!drives_hdv(drive, &k) || k.sectors != DRIVES_HDV_SECTORS ||
		drives_read_lba(drive, BOOT_SECTOR, 1, sector) != DRIVES_ST_OK) {
		return false;
	}
	// The start of every boot sector of the two: NOP, CP the directory's
	// cylinder, DI. LDOS's BACKUP leaves the one FORMAT or set-up wrote, so
	// the rest says nothing; SYS0 does.
	const uint8_t cylinder = sector[2];
	if (sector[0] != 0x00 || sector[1] != 0xfe || sector[3] != 0xf3 || !cylinder || cylinder >= k.cylinders) {
		return false;
	}
	return drives_read_lba(drive, (uint32_t)cylinder * k.heads * k.sectors + SYS0_SECTOR, 1, sector) == DRIVES_ST_OK &&
		(sector[0] & ENTRY_SYSTEM) == ENTRY_SYSTEM && memcmp(sector + 5, "SYS0    SYS", 11) == 0;
}

// Asked at every look at drive 0: the card only after a change.
static bool can_start(void) {
	drives_dmk_t dmk;
	const unsigned drive = trs80_hard_drive(0);
	if (drive >= DRIVES || drives_dmk(0, &dmk)) {
		return false;
	}
	const uint8_t mounts = drives_mounts(drive), writes = trs80_hard_writes();
	if (!sys.known || sys.drive != drive || sys.mounts != mounts || sys.writes != writes) {
		sys.is = read_system(drive);
		sys.known = true;
		sys.drive = drive;
		sys.mounts = mounts;
		sys.writes = writes;
	}
	return sys.is;
}

const uint8_t *trs80_frehd_boot_track(unsigned *len) {
	if (!can_start()) {
		return NULL;
	}
	*len = trs80_boot_track_len;
	return trs80_boot_track;
}

static void boot_out(uint8_t data) {
	const bool loader = data == TRS80_BOOT_LOADER;
	f.boot = loader ? trs80_boot_loader : trs80_boot_sector;
	f.boot_left = !can_start() ? 0 : loader ? sizeof trs80_boot_loader : sizeof trs80_boot_sector;
	f.boot_first = f.boot_left;
}

static uint8_t boot_in(void) {
	if (f.boot_first) {
		f.boot_first = false;
		return 0xfe;
	}
	if (!f.boot_left) {
		return 0xff;
	}
	--f.boot_left;
	return *f.boot++;
}

// ---- its commands

static unsigned size(void) {
	return f.size ? f.size : 256;
}

static void status(uint8_t s) {
	trs80_hard_status(s);
}

static bool result(FRESULT r) {
	f.error = (uint8_t)r;
	status(r == FR_OK ? DONE | HARD_ST_DRQ : DONE | HARD_ST_ERROR);
	return r == FR_OK;
}

static void put32(uint32_t v) {
	for (unsigned i = 0; i < 4; ++i) {
		f.buf[i] = (uint8_t)(v >> 8 * i);
	}
	f.size = 4;
}

// The name or path the program sent, from byte `from`, in capitals, without
// its volume and the slashes before it; NULL if it is too long.
static const char *name_sent(unsigned from, uint8_t *volume) {
	static char text[32];
	unsigned n = 0;
	*volume = 0;
	if (from + 1 < size() && (f.buf[from] == '0' || f.buf[from] == '1') && f.buf[from + 1] == ':') {
		*volume = (uint8_t)(f.buf[from] - '0');
		from += 2;
	}
	while (from < size() && f.buf[from] == '/') {
		++from;
	}
	for (; from < size() && f.buf[from]; ++from) {
		if (n + 1 == sizeof text) {
			return NULL;
		}
		const char c = (char)f.buf[from];
		text[n++] = (char)(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
	}
	text[n] = '\0';
	return text;
}

static void get_time(void) {
	uint32_t secs;
	datetime_t t = {.year = 2000, .month = 1, .mday = 1};
	if (trs80_wall_clock(&secs)) {
		datetime_from_secs(secs, &t);
	}
	f.buf[0] = t.sec;
	f.buf[1] = t.min;
	f.buf[2] = t.hour;
	f.buf[3] = (uint8_t)(t.year % 100);
	f.buf[4] = t.mday;
	f.buf[5] = t.month;
	f.size = 6;
}

// The name of a file in /XFER the program sent, from byte `from`; NULL if it
// is too long.
static const char *file_sent(unsigned from, uint8_t *volume) {
	static const char folder[] = "XFER/";
	const char *name = name_sent(from, volume);
	if (name && strncmp(name, folder, sizeof folder - 1) == 0) {
		name += sizeof folder - 1;
	}
	return name;
}

static void erase_file(void) {
	uint8_t volume;
	const char *name = file_sent(0, &volume);
	result(name ? xferfile_remove(volume, name) : FR_INVALID_NAME);
}

static void open_file(void) {
	uint8_t volume;
	const char *name = file_sent(1, &volume);
	const uint8_t mode = f.buf[0] & (FA_READ | FA_WRITE | FA_CREATE_NEW | FA_CREATE_ALWAYS | FA_OPEN_ALWAYS);
	if (result(name ? xferfile_open(volume, name, mode) : FR_INVALID_NAME)) {
		put32((uint32_t)f_size(xferfile_file()));
		f.at = 0;
	}
}

static void read_file(FIL *file) {
	UINT n;
	if (result(f_read(file, f.buf, size(), &n))) {
		f.size = (uint8_t)n;
		if (!n) {
			status(DONE); // the end
		}
	}
}

static void write_file(FIL *file) {
	UINT n;
	if (result(f_write(file, f.buf, size(), &n)) && n < size()) {
		result((FRESULT)DISK_FULL);
	}
}

static void open_dir(void) {
	uint8_t volume;
	const char *path = name_sent(0, &volume);
	f.list_more = false;
	f.list_images = false;
	if (!path) {
		result(FR_INVALID_NAME);
	} else if (strcmp(path, "XFER") == 0 || (volume && !*path)) {
		result(xferfile_list(volume, NULL));
	} else if (!volume && (!*path || strcmp(path, drives_dir() + 1) == 0)) {
		f.list_images = true;
		f.list_more = !*path;
		const FRESULT r = xferfile_list(0, drives_dir());
		result(r == FR_NO_PATH ? FR_OK : r); // nothing there yet
	} else {
		xferfile_list_close();
		result(FR_NO_PATH);
	}
}

static bool is_image(const char *name) {
	const char *dot = strchr(name, '.');
	return dot && strcmp(dot, ".HDV") == 0;
}

// The next file of the listing; an empty name after the last.
static FRESULT next_file(FILINFO *info) {
	for (;;) {
		FRESULT r = xferfile_next(info);
		if (r == FR_OK && info->fname[0] && (!f.list_images || is_image(info->fname))) {
			return r;
		}
		if (r == FR_OK && info->fname[0]) {
			continue;
		}
		if (!f.list_more) {
			return f.list_images && r == FR_NO_PATH ? FR_OK : r;
		}
		f.list_more = false;
		f.list_images = false;
		r = xferfile_list(0, NULL);
		if (r != FR_OK) {
			return r == FR_NO_PATH ? FR_OK : r;
		}
	}
}

// As the FILINFO of FreHD's FatFs is in memory: size, date, time, attribute
// and name.
static void read_dir(void) {
	FILINFO info;
	info.fname[0] = '\0';
	if (!result(next_file(&info))) {
		return;
	}
	if (!info.fname[0]) {
		status(DONE);
		return;
	}
	memset(f.buf, 0, 22);
	put32((uint32_t)info.fsize);
	f.buf[4] = (uint8_t)info.fdate;
	f.buf[5] = (uint8_t)(info.fdate >> 8);
	f.buf[6] = (uint8_t)info.ftime;
	f.buf[7] = (uint8_t)(info.ftime >> 8);
	f.buf[8] = info.fattrib;
	snprintf((char *)f.buf + 9, NAME_MAX + 1, "%s", info.fname);
	f.size = 22;
}

static FRESULT mount_result(drives_result_t r) {
	switch (r) {
	case DRIVES_OK:
		return FR_OK;
	case DRIVES_NOT_FOUND:
		return FR_NO_FILE;
	case DRIVES_EXISTS:
		return FR_EXIST;
	case DRIVES_IN_USE:
		return FR_LOCKED;
	case DRIVES_BAD_IMAGE:
	case DRIVES_WRONG_KIND:
		return FR_INVALID_OBJECT;
	default:
		return FR_DISK_ERR;
	}
}

static void mount(void) {
	uint8_t volume;
	const unsigned n = f.buf[0], options = f.buf[1];
	const unsigned d = drives_of_unit(TRS80_HARD_UNIT + n);
	char *name = (char *)name_sent(2, &volume);
	if (size() < 3 || n >= TRS80_HARD_DRIVES || d >= DRIVES) {
		result(FR_INVALID_PARAMETER);
		return;
	}
	char *dot = name ? strchr(name, '.') : NULL;
	if (!name || volume || (dot && !is_image(name))) {
		result(FR_NO_FILE);
		return;
	}
	if (dot) {
		*dot = '\0';
	}
	drives_result_t r = DRIVES_OK;
	if (options & MOUNT_CREATE) {
		r = drives_create_hdv(name, f.buf);
	}
	if (r == DRIVES_OK) {
		r = drives_mount(d, name);
	}
	if (r == DRIVES_OK) {
		trs80_hard_protect(n, options & MOUNT_READ_ONLY);
	}
	result(mount_result(r));
}

static void drives_info(void) {
	uint8_t *p = f.buf;
	memset(f.buf, 0, sizeof f.buf);
	for (unsigned n = 0; n < TRS80_HARD_DRIVES; ++n, p += 19) {
		drives_hdv_t k;
		const unsigned d = trs80_hard_drive(n);
		if (!drives_hdv(d, &k)) {
			continue;
		}
		p[0] = 3; // there, and quick to seek in
		p[1] = trs80_hard_protected(n);
		p[2] = (uint8_t)(k.cylinders >> 8);
		p[3] = (uint8_t)k.cylinders;
		p[4] = k.heads;
		p[5] = k.sectors;
		snprintf((char *)p + 6, NAME_MAX + 1, "%.8s.HDV", drives_name(d));
	}
	f.size = TRS80_HARD_DRIVES * 19;
}

// The command's start; true if it goes on once size bytes came.
static bool start(void) {
	FIL *file = xferfile_file();
	result(FR_OK);
	switch (f.command) {
	case CMD_VERSION:
		memset(f.buf, 0, 6); // the chip's and the program's numbers: none
		f.buf[0] = VERSION_MAJOR;
		f.buf[1] = VERSION_MINOR;
		f.size = 6;
		return false;
	case CMD_GET_TIME:
		get_time();
		return false;
	case CMD_SET_TIME: // taken, but the board's clock is set-up's
		f.size = 6;
		return true;
	case CMD_BOOTLOADER: // there is none to go to
		f.size = 2;
		return true;
	case CMD_OPEN:
	case CMD_OPEN_DIR:
	case CMD_MOUNT:
	case CMD_ERASE:
		return true;
	case CMD_READ:
	case CMD_WRITE:
	case CMD_SEEK:
		if (!file) {
			result(FR_NO_FILE);
			return false;
		}
		if (f.command == CMD_READ) {
			read_file(file);
			return false;
		}
		if (f.command == CMD_WRITE) {
			f.size = 0;
		} else {
			put32((uint32_t)f_tell(file)); // read, or a new one written
		}
		return true;
	case CMD_CLOSE:
		if (result(xferfile_close())) {
			status(DONE);
		}
		return false;
	case CMD_READ_DIR:
		read_dir();
		return false;
	case CMD_DRIVES:
		drives_info();
		return false;
	case CMD_HEADER:
		if (drives_hdv_header(trs80_hard_drive(trs80_hard_selected()), f.buf) != DRIVES_ST_OK) {
			result(FR_NOT_READY);
		}
		f.size = 0;
		return false;
	case CMD_FLOPPY: // disk images in its files: ours are in the floppy drives
		result(FR_NOT_ENABLED);
		return false;
	default:
		return false;
	}
}

static void go_on(void) {
	FIL *file = xferfile_file();
	switch (f.command) {
	case CMD_OPEN:
		open_file();
		break;
	case CMD_OPEN_DIR:
		open_dir();
		break;
	case CMD_MOUNT:
		mount();
		break;
	case CMD_ERASE:
		erase_file();
		break;
	case CMD_WRITE:
		if (file) {
			write_file(file);
		} else {
			result(FR_NO_FILE); // its stick went
		}
		break;
	case CMD_SEEK: {
		const uint32_t at = f.buf[0] | f.buf[1] << 8 | (uint32_t)f.buf[2] << 16 | (uint32_t)f.buf[3] << 24;
		result(file ? f_lseek(file, at) : FR_NO_FILE);
		break;
	}
	default:
		result(FR_OK);
		break;
	}
}

uint8_t trs80_frehd_in(unsigned reg) {
	switch (reg) {
	case FREHD_DATA:
		return f.buf[f.at++];
	case FREHD_SIZE:
		return f.size;
	case FREHD_ERROR:
		return f.error;
	case FREHD_COMMAND:
		return boot_in();
	default:
		return 0xff;
	}
}

bool trs80_frehd_out(unsigned reg, uint8_t data) {
	switch (reg) {
	case FREHD_DATA:
		f.buf[f.at++] = data;
		if (!f.waiting || f.at != f.size) {
			return false;
		}
		f.waiting = false;
		go_on();
		return true;
	case FREHD_SIZE:
		f.size = data;
		return false;
	case FREHD_COMMAND:
		f.command = data;
		f.at = 0;
		f.waiting = start();
		return true;
	case FREHD_ERROR:
		boot_out(data);
		return true;
	default:
		return false;
	}
}
