#include "monitor.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "cpmdisks.h"
#include "cpminstall.h"
#include "diskio.h"
#include "ff.h"
#include "machine.h"
#include "panel.h"
#include "scratch.h"
#include "sdformat.h"
#include "xfer.h"

#define LIST_COLUMNS 5

static const monitor_platform_t *plat;
static FATFS fs;
static FRESULT mount_result = FR_NOT_READY;
static panel_keys_t keys = {.escape_at_once = true}; // a key's sequence is swallowed
static bool can_resume;
static bool autobooting;
static uint32_t autoboot_at;

// Text as it is, any length.
static void put(const char *text) {
	plat->write(text);
}

// Formatted text, up to a line or so (longer is cut short: put long text).
static void say(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void say(const char *fmt, ...) {
	char text[256];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof text, fmt, ap);
	va_end(ap);
	put(text);
}

// ---- the card and the drive assignments ----

static const char *fs_name(void) {
	switch (fs.fs_type) {
	case FS_FAT12:
		return "FAT12";
	case FS_FAT16:
		return "FAT16";
	case FS_FAT32:
		return "FAT32";
	default:
		return "FAT";
	}
}

FATFS *monitor_card_fs(void) {
	return &fs;
}

static void mount_card(void) {
	xfer_reset();
	drives_unmount_all();
	f_unmount("");
	mount_result = f_mount(&fs, "", 1);
	if (mount_result == FR_OK) {
		drives_load_config();
	}
}

// ---- the menu ----

static void show_card(void) {
	const char *info = plat->card_info();
	if (!info && plat->card_pins) {
		say("SD card:  none found (%s)\r\n", plat->card_pins);
	} else if (!info) {
		say("SD card:  none found\r\n");
	} else if (mount_result != FR_OK) {
		say("SD card:  %s, no FAT file system (error %d)\r\n          F12, D, F formats it\r\n", info,
			(int)mount_result);
	} else {
		say("SD card:  %s, %s\r\n", info, fs_name());
	}
	if (plat->usb_info) {
		say("%s", plat->usb_info());
	}
}

static void show_drives(void) {
	for (unsigned d = 0; d < DRIVES; ++d) {
		const char *name = drives_name(d);
		char text[24];
		if (name) {
			snprintf(text, sizeof text, "%s %s", name, drives_geometry(drives_format(d))->short_name);
		} else {
			snprintf(text, sizeof text, "-");
		}
		// 4 a row, 72 columns: every line of the monitor fits in 79 (bd 9cj).
		say("%s %c: %-12s", d % 4 ? "" : d ? "\r\n        " : "Drives: ", 'A' + d, text);
	}
	say("\r\n");
}

static void show_menu(void) {
	say("\r\nZ80 CP/M machine (z80pack Z80 core)\r\n");
	show_card();
	show_drives();
	put("\r\n  Return  boot from drive A\r\n");
	if (can_resume) {
		put("  R       resume the running CPU\r\n");
	}
	put("  L       list the disks\r\n");
	put("  S       CPU speed test\r\n");
	put("  C       check the card again\r\n");
	put("  F12     SET-UP: D mounts, makes and installs disks, formats the card\r\n");
	put("  F11     reset the machine\r\n> ");
}

static void list_disks(void) {
	if (mount_result != FR_OK) {
		say("No card.%s\r\n", drives_ramdisk_format() ? " The RAM disk: F12, D mounts " DRIVES_RAMDISK "." : "");
		return;
	}
	static char names[DRIVES_LIST_MAX][DRIVES_NAME_MAX + 1];
	unsigned n = drives_list(names, DRIVES_LIST_MAX);
	for (unsigned i = 0; i < n; ++i) {
		const drives_geometry_t *g = drives_geometry(drives_image_format(names[i]));
		say("%-9s%-4s%s", names[i], g ? g->short_name : "?", (i + 1) % LIST_COLUMNS ? " " : "\r\n");
	}
	if (n % LIST_COLUMNS) {
		say("\r\n");
	}
	if (n == (drives_ramdisk_format() ? 1u : 0u)) {
		say("No disk images in %s: F12, D, I installs the built-in ones.\r\n", drives_dir());
	}
	if (n) {
		say("(FD 8\" floppy, 4MB/8MB hard disks, ? not a disk image)\r\n");
	}
	if (drives_ramdisk_format()) {
		say("(" DRIVES_RAMDISK ": the RAM disk, in PSRAM: blank at power-on, lost at power-off)\r\n");
	}
}

// ---- the Drives panel's hooks: the card is the monitor's ----

static const char *panel_card_problem(void) {
	return !plat->card_info() ? "No SD card found (the monitor's C checks again)"
		: mount_result != FR_OK ? "No FAT file system on the card: F formats it"
		: NULL;
}

static bool panel_card(char *text, size_t n) {
	LBA_t sectors = 0;
	const char *info = plat->card_info();
	if (!info || disk_ioctl(0, GET_SECTOR_COUNT, &sectors) != RES_OK || !sectors) {
		return false;
	}
	sdformat_t f;
	sdformat_choose((uint32_t)sectors, &f);
	snprintf(text, n, "%s, as %s", info, f.name);
	return true;
}

static bool panel_format(uint8_t *buf) {
	LBA_t sectors = 0;
	if (disk_ioctl(0, GET_SECTOR_COUNT, &sectors) != RES_OK || !sectors) {
		return false;
	}
	sdformat_t f;
	sdformat_choose((uint32_t)sectors, &f);
	drives_flush();
	xfer_reset();
	drives_unmount_all();
	FRESULT r = sdformat_run("", &f, buf, SCRATCH_SIZE); // 8 sectors a write
	mount_card();
	return r == FR_OK && mount_result == FR_OK;
}

// CP/M 2.2 only sees a changed drive after a warm boot (^C at the prompt),
// as with a real floppy swap; CP/M 3 at once.
const drivepanel_program_t monitor_drivepanel = {
	.drives_title = "SET-UP  Drives  (Tab: the disks; CP/M 2.2 sees a change after ^C)",
	.disks_title = "SET-UP  Disks on the card  (Tab: the drives)",
	.no_disks = "No disks on the card: I installs the built-in ones (CP/M and more)",
	.card_problem = panel_card_problem,
	.builtin = cpm_is_builtin,
	.install = cpm_install,
	.card = panel_card,
	.format = panel_format,
};

static monitor_action_t boot(void) {
	if (!drives_name(0)) {
		say("No disk in drive A: F12, D mounts one.\r\n> ");
		return MONITOR_NONE;
	}
	say("\r\nBooting from A: %s\r\n", drives_name(0));
	machine_reset();
	can_resume = true;
	return MONITOR_RUN;
}

static void speed_test(void) {
	say("Running JP loops for a second... ");
	uint32_t khz = machine_benchmark_khz(1000);
	say("%u.%02u MHz\r\n", (unsigned)(khz / 1000), (unsigned)(khz % 1000 / 10));
}

static monitor_action_t menu_key(uint8_t c) {
	switch (toupper(c)) {
	case '\r':
	case '\n':
		return boot();
	case 'R':
		if (!can_resume) {
			break;
		}
		say("R\r\n");
		return MONITOR_RUN;
	case 'L':
		// The list without the menu after it, which would scroll it off a
		// 24-row screen (bd 20w): at most 64 images, 13 rows.
		say("L\r\n");
		list_disks();
		put("(Space: the menu. To rename or delete one: F12, D, Tab)\r\n> ");
		return MONITOR_NONE;
	case ' ':
	case '?':
		say("\r\n");
		break;
	case 'S':
		say("S\r\n");
		speed_test();
		break;
	case 'C':
		say("C\r\n");
		mount_card();
		can_resume = false;
		break;
	default:
		return MONITOR_NONE;
	}
	show_menu();
	return MONITOR_NONE;
}

monitor_action_t monitor_key(uint8_t c, uint32_t now_ms) {
	if (autobooting) {
		autobooting = false;
		show_menu();
		return MONITOR_NONE;
	}
	// Escape and the cursor and function keys do nothing here.
	return panel_keys_input(&keys, c, now_ms) == PANEL_KEY_BYTE ? menu_key(c) : MONITOR_NONE;
}

monitor_action_t monitor_tick(uint32_t now_ms) {
	if (autobooting && (int32_t)(now_ms - autoboot_at) >= 0) {
		autobooting = false;
		return boot();
	}
	return MONITOR_NONE;
}

void monitor_start(const monitor_platform_t *platform, bool autoboot, uint32_t now_ms) {
	plat = platform;
	panel_keys_reset(&keys);
	can_resume = false;
	mount_card();
	if (autoboot && drives_name(0)) {
		say("\r\nZ80 CP/M machine\r\n");
		show_card();
		show_drives();
		say("Booting from A: in %u s, any key for the menu\r\n", MONITOR_AUTOBOOT_MS / 1000);
		autobooting = true;
		autoboot_at = now_ms + MONITOR_AUTOBOOT_MS;
		return;
	}
	autobooting = false;
	show_menu();
	if (mount_result == FR_OK && !drives_name(0)) {
		say("\r\nNo boot disk: F12, D, I installs CP/M 2.2 on the card.\r\n> ");
	}
}

void monitor_enter(const char *reason, bool resume) {
	drives_flush();
	panel_keys_reset(&keys);
	autobooting = false;
	can_resume = resume;
	if (reason) {
		say("\r\n\r\n*** %s\r\n", reason);
	}
	show_menu();
}

void monitor_drives_changed(bool restart) {
	panel_keys_reset(&keys);
	autobooting = false;
	if (restart) {
		can_resume = false;
		put("\r\n\r\n*** The disks were replaced\r\n");
	}
	show_menu();
}
