// The mac program around the machine (maclc.h, bd isx.4).

#include "maclc.h"

#include <stdio.h>
#include <string.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "ff.h"
#include "machine_tag.h"
#include "romslots.h"
#include "w_storage.h"

// ---- its ROM: Apple's, so never the firmware's to install

static const rom_t known_roms[] = {
	{"Macintosh LC", MAC_ROM_SIZE, 0x71681726},
	{"Macintosh LC II (it needs a 68030)", MAC_ROM_SIZE, 0xa92145b3},
};
static const romslot_t rom_slots[] = {
	{"ROM", "The Macintosh LC's ROM", 0xa00000, MAC_ROM_SIZE, "MACLC.ROM", known_roms, COUNT(known_roms),
		.needed = true},
};
static romslots_config_t roms = {
	.slots = rom_slots,
	.n = COUNT(rom_slots),
	.memory = NULL, // maclc_memory
	.base = 0xa00000,
	.size = MAC_ROM_SIZE,
};

// ---- its disks: SCSI IDs 0 to 6 (the Mac is 7), each a hard disk of any
// size (.HDA) or a CD-ROM (.ISO), read by sectors of 512 bytes. A new disk is
// blank: Mac OS's own disk set-up puts a driver and a volume on it. System 7
// takes volumes up to 2 GB. And its floppy drive, a SuperDrive: images of the
// sectors, or Disk Copy 4.2's, which have a header and (GCR) the sectors' tags,
// and are not written: the header has a checksum of it all.

#define HARD_DISK(name, cylinders) {name, "HD", cylinders, 16, 63, 512, 1, false, \
	(uint32_t)(cylinders) * 16 * 63 * 512, false, true, 0, false, 0, 0, false}

enum { KIND_HARD_DISK, KIND_CD, KIND_FLOPPY }; // by the extensions

#define FLOPPY(name, short_name, sides, sectors) {name, short_name, 80, sides, sectors, 512, 1, true, \
	80u * (sides) * (sectors) * 512u, false, false, KIND_FLOPPY, false, 0, 0, false}
#define DISK_COPY(name, short_name, sides, sectors, tags) {name, short_name, 80, sides, sectors, 512, 1, true, \
	80u * (sides) * (sectors) * 512u, false, false, KIND_FLOPPY, true, 84, tags, false}

static const drives_geometry_t geometry[] = {
	HARD_DISK("20 MB hard disk", 41),
	HARD_DISK("40 MB hard disk", 82),
	HARD_DISK("80 MB hard disk", 163),
	HARD_DISK("160 MB hard disk", 326),
	HARD_DISK("250 MB hard disk", 508),
	HARD_DISK("500 MB hard disk", 1016),
	HARD_DISK("1 GB hard disk", 2032),
	HARD_DISK("2 GB hard disk", 4063),
	{.name = "hard disk", .short_name = "HD", .tracks = 1, .sides = 16, .sectors = 63, .sector_size = 512,
		.first_sector = 1, .size = 512, .any_size = true},
	{.name = "CD-ROM", .short_name = "CD", .tracks = 1, .sides = 1, .sectors = 4, .sector_size = 512,
		.first_sector = 1, .size = 2048, .any_size = true, .kind = KIND_CD, .read_only = true},
	FLOPPY("1.4 MB floppy", "1440", 2, 18), // from here on: FLOPPIES
	FLOPPY("800 KB floppy", "800", 2, 10), // on average: 12 to 8 sectors a track
	FLOPPY("400 KB floppy", "400", 1, 10),
	DISK_COPY("1.4 MB Disk Copy image", "DC1440", 2, 18, 0),
	DISK_COPY("800 KB Disk Copy image", "DC800", 2, 10, 1600 * 12),
	DISK_COPY("400 KB Disk Copy image", "DC400", 1, 10, 800 * 12),
	DISK_COPY("800 KB Disk Copy image", "DC800N", 2, 10, 0),
	DISK_COPY("400 KB Disk Copy image", "DC400N", 1, 10, 0),
};
#define SCSI_FORMATS 10u // the last is the CD-ROM's
#define CDS DRIVES_TAKES(SCSI_FORMATS)
#define SCSI_DISKS ((DRIVES_TAKES(SCSI_FORMATS) << 1) - 2u)
#define FLOPPIES (((1u << (COUNT(geometry) - SCSI_FORMATS)) - 1u) << (SCSI_FORMATS + 1u))
#define FLOPPY_UNIT 0x10u
// The CD-ROM drive, where Apple's are, and only that. It is there without a disc
// too: Mac OS's CD driver only looks for drives when it starts, so that is what
// makes it possible to put the first CD in later.
#define CD_ID 3u
static const drives_slot_t slots[] = {
	{"0", SCSI_DISKS, .unit = 0, .fixed = true, .image = "HD0"},
	{"1", SCSI_DISKS, .unit = 1, .fixed = true},
	{"2", SCSI_DISKS, .unit = 2, .fixed = true},
	{"3", CDS, .unit = CD_ID, .fixed = true, .what = "CD-ROM"},
	{"4", SCSI_DISKS, .unit = 4, .fixed = true},
	{"5", SCSI_DISKS, .unit = 5, .fixed = true},
	{"6", SCSI_DISKS, .unit = 6, .fixed = true},
	{"FD", FLOPPIES, .unit = FLOPPY_UNIT, .fixed = true},
};
_Static_assert(COUNT(slots) == MAC_SCSI_IDS + 1, "a drive each, and the floppy's");
static bool changeable(unsigned drive, drives_format_t f);
const drives_config_t maclc_disks = {
	.dir = "/MAC",
	.ext = "HDA",
	.more = {{"ISO", KIND_CD}, {"DSK", KIND_FLOPPY}, {"IMG", KIND_FLOPPY}},
	.drives = COUNT(slots),
	.formats = COUNT(geometry),
	.blank = 0,
	.geometry = geometry,
	.slots = slots,
	.changeable = changeable,
};

#define CD_SECTORS 4u // of 512 bytes in a CD's block

static bool disk_read(const mac_disk_t *d, uint32_t block, unsigned count, uint8_t *buf) {
	const unsigned n = d->cd ? CD_SECTORS : 1u;
	return drives_read_lba((unsigned)d->drive, block * n, count * n, buf) == DRIVES_ST_OK;
}

static bool disk_write(const mac_disk_t *d, uint32_t block, unsigned count, const uint8_t *buf) {
	return drives_write_lba((unsigned)d->drive, block, count, buf) == DRIVES_ST_OK;
}

const keyroute_escape_t maclc_escape = {KEYROUTE_USAGE_F12, HIDKEYS_MOD_CTRL | HIDKEYS_MOD_ALT, 0, false};

// ---- the machine

static mac_config_t config;
static uint8_t pram[MAC_PRAM_SIZE];
static uint32_t ram_there;
static bool started;

void maclc_memory(uint8_t *ram, uint32_t ram_size, uint8_t *rom, uint8_t *vram) {
	config.ram = ram;
	ram_there = ram_size;
	config.rom = rom;
	config.vram = vram;
	config.pram = pram;
	config.monitor = MAC_MONITOR_13;
	roms.memory = rom;
}

void maclc_serial(const mac_serial_t *serial) {
	config.serial = serial;
}

void maclc_localtalk(const mac_localtalk_t *localtalk) {
	config.localtalk = localtalk;
}

bool maclc_appletalk(void) {
	return bios_serial.mode == SETTINGS_LINE_MODEM && bios_serial.use == MACLC_USE_PRINTER;
}

uint32_t maclc_ram_size(void) {
	return config.ram_size;
}

// The parameter RAM (the start-up disk, the colors, the volume) is on the card,
// written a second or two after the Mac has changed it.
#define PRAM_US 1000000u
static uint8_t pram_saved[MAC_PRAM_SIZE], pram_seen[MAC_PRAM_SIZE];
static uint64_t pram_at;
static FIL pram_file; // too big for the small stack

static void pram_path(char path[DRIVES_PATH_MAX]) {
	snprintf(path, DRIVES_PATH_MAX, "%s/PRAM.BIN", drives_dir());
}

static void pram_load(void) {
	char path[DRIVES_PATH_MAX];
	UINT n = 0;
	pram_path(path);
	memset(pram, 0, sizeof pram);
	if (f_open(&pram_file, path, FA_READ) == FR_OK) {
		if (f_read(&pram_file, pram, sizeof pram, &n) != FR_OK || n != sizeof pram) {
			memset(pram, 0, sizeof pram); // the ROM makes it anew
		}
		f_close(&pram_file);
	}
	memcpy(pram_saved, pram, sizeof pram);
	memcpy(pram_seen, pram, sizeof pram);
}

static void pram_poll(void) {
	const uint64_t now = config.clock_us();
	if (now < pram_at) {
		return;
	}
	pram_at = now + PRAM_US;
	const bool still = memcmp(pram_seen, pram, sizeof pram) == 0;
	memcpy(pram_seen, pram, sizeof pram);
	if (!still || memcmp(pram_saved, pram, sizeof pram) == 0) {
		return;
	}
	memcpy(pram_saved, pram, sizeof pram); // not again and again if it fails
	char path[DRIVES_PATH_MAX];
	UINT n;
	pram_path(path);
	if (f_open(&pram_file, path, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK) {
		f_write(&pram_file, pram, sizeof pram, &n);
		f_close(&pram_file);
	}
}

static void take_settings(void) {
	config.khz = maclc_settings.speed == MACLC_SPEED_LC ? MAC_KHZ : 0;
}

// ---- the SCSI drives

static mac_disk_t disks[MAC_SCSI_IDS];
static struct {
	uint8_t mounts;   // drives_mounts, when the Mac was told
	uint32_t sectors;
	char ejected[DRIVES_NAME_MAX + 1]; // the CD the Mac has put out; "": none
} told[MAC_SCSI_IDS];

static mac_disk_t floppy;
static uint8_t floppy_mounts; // drives_mounts, when the Mac was told

static void take_floppy(void) {
	const unsigned d = drives_of_unit(FLOPPY_UNIT);
	floppy = (mac_disk_t){
		.read = disk_read,
		.write = drives_read_only(d) ? NULL : disk_write,
		.blocks = drives_sectors(d),
		.drive = (int)d,
	};
	config.floppy = &floppy;
	if (drives_mounts(d) != floppy_mounts) {
		floppy_mounts = drives_mounts(d);
		mac_floppy_changed();
	}
}

// A floppy the Mac puts out is out of its drive in set-up too (DRIVES.CFG is left
// as it is), and one picked then goes in. While one is in, another needs a reset:
// as on a Mac, only Mac OS puts it out.
static void poll_floppy(void) {
	const unsigned d = drives_of_unit(FLOPPY_UNIT);
	if (floppy.blocks && mac_floppy_ejected()) {
		if (drives_mounts(d) == floppy_mounts) {
			drives_unmount(d);
		}
		floppy.blocks = 0;
	}
	if (!floppy.blocks && drives_sectors(d)) {
		take_floppy();
	}
}

// The drives as the images are now: their sizes and kinds. Also at a reset,
// which is all a hard disk changed in set-up asks for.
static void take_disks(void) {
	take_floppy();
	for (unsigned id = 0; id < MAC_SCSI_IDS; ++id) {
		const unsigned d = drives_of_unit(id);
		const uint32_t sectors = drives_sectors(d);
		const bool cd = drives_kind(d) == KIND_CD || id == CD_ID;
		disks[id] = (mac_disk_t){
			.read = disk_read,
			.write = cd ? NULL : disk_write,
			.blocks = cd ? sectors / CD_SECTORS : sectors,
			.cd = cd,
			.drive = (int)d,
		};
		config.scsi[id] = sectors || cd ? &disks[id] : NULL;
		told[id].mounts = drives_mounts(d);
		told[id].sectors = sectors;
		told[id].ejected[0] = 0;
	}
}

static bool changeable(unsigned drive, drives_format_t f) {
	const drives_geometry_t *g = drives_geometry(f);
	const unsigned id = slots[drive].unit;
	if (id == FLOPPY_UNIT) {
		return started && !floppy.blocks;
	}
	return started && config.scsi[id] && disks[id].cd && !mac_disc_locked(id) && (f == DRIVES_NONE || (g && g->kind == KIND_CD));
}

// The CDs, between the Mac and set-up. One the Mac puts out is out of its drive
// in set-up too, to be picked again or another one. DRIVES.CFG is left as it is,
// and the disc goes back in when the Mac starts anew: Mac OS puts CDs out at
// every restart and shut-down.
static void poll_discs(void) {
	for (unsigned id = 0; id < MAC_SCSI_IDS; ++id) {
		if (!disks[id].cd) {
			continue;
		}
		const unsigned d = drives_of_unit(id);
		if (mac_disc_ejected(id)) {
			if (!told[id].ejected[0] && drives_name(d) && drives_mounts(d) == told[id].mounts) {
				strcpy(told[id].ejected, drives_name(d));
				drives_unmount(d);
				told[id].sectors = disks[id].blocks = 0;
			}
		} else if (told[id].ejected[0]) {
			if (!drives_name(d)) {
				drives_mount(d, told[id].ejected);
			}
			told[id].ejected[0] = 0;
		}
		const uint32_t sectors = drives_sectors(d);
		if ((drives_mounts(d) == told[id].mounts && sectors == told[id].sectors) || (sectors && drives_kind(d) != KIND_CD)) {
			continue; // the same, or a hard disk, for which the Mac is reset
		}
		const bool renamed = mac_disc_locked(id) && sectors == told[id].sectors;
		told[id].mounts = drives_mounts(d);
		told[id].sectors = sectors;
		told[id].ejected[0] = 0;
		disks[id].blocks = sectors / CD_SECTORS;
		if (!renamed) {
			mac_disc_changed(id);
		}
	}
}

static void cold_boot(void) {
	take_settings();
	const uint32_t wanted = (uint32_t)maclc_settings.ram_mb << 20;
	config.ram_size = wanted > ram_there ? ram_there : wanted;
	take_disks();
	pram_load();
	mac_init(&config);
}

void maclc_start(uint64_t (*clock_us)(void), uint32_t (*wall_secs)(void)) {
	config.clock_us = clock_us;
	config.wall_secs = wall_secs;
	started = true;
	cold_boot();
}

void maclc_key(void *ctx, const key_event_t *ev) {
	(void)ctx;
	if (started) {
		mac_key(ev);
	}
}

void maclc_mouse(void *ctx, const mouse_event_t *ev) {
	static int left_x, left_y; // eighths not moved yet
	(void)ctx;
	left_x += ev->dx * maclc_settings.mouse_speed;
	left_y += ev->dy * maclc_settings.mouse_speed;
	mac_mouse(left_x / 8, left_y / 8, ev->buttons & 1u);
	left_x %= 8;
	left_y %= 8;
}

// ---- the picture

static gfx_vga_t picture;
static uint32_t picture_changed; // mac_picture's count shown
static struct {
	unsigned w, h, bottom;
} output;

static void show_picture(void) {
	const mac_picture_t *p = mac_picture();
	gfx_vga_packed_t *g = &picture.packed;
	picture_changed = p->changed;
	if (p->bpp > 8) {
		g->cols = 0; // thousands of colors: only on the smaller monitor, which this is not
		return;
	}
	unsigned h = output.h > output.bottom ? output.h - output.bottom : output.h;
	gfx_place_center(&g->place, output.w, h < p->h ? p->h : h, p->w, p->h, 1, 1);
	g->place.out_h = (uint16_t)output.h;
	g->planes = (const uint32_t *)(const void *)config.vram;
	g->mask = MAC_VRAM_SIZE / 4u - 1u;
	g->stride = p->stride / 4u;
	g->cols = (uint16_t)(p->w * p->bpp / 32u);
	g->char_h = 1;
	g->bpp = (uint8_t)p->bpp;
	g->chunky = true;
	picture.text.place = g->place;
	picture.packed_shown = true;
	static uint16_t colors[256];
	for (unsigned v = 0; v < 1u << p->bpp; ++v) {
		const uint32_t c = p->colors[v << (8u - p->bpp) | 0xffu >> p->bpp];
		colors[v] = (uint16_t)((c >> 8 & 0xf800u) | (c >> 5 & 0x07e0u) | (c >> 3 & 0x001fu));
	}
	gfx_vga_packed_chunky(g, colors);
}

gfx_vga_t *maclc_video(unsigned w, unsigned h, unsigned bottom) {
	output.w = w;
	output.h = h;
	output.bottom = bottom;
	show_picture();
	return &picture;
}

void maclc_run(uint32_t max_us) {
	poll_discs();
	poll_floppy();
	mac_run(max_us);
	if (mac_picture()->changed != picture_changed) {
		show_picture();
	}
	pram_poll();
}

static void reset(void) {
	take_disks();
	mac_reset();
}

const shell_machine_t maclc_machine = {
	.reset = reset,
	.cold_boot = cold_boot,
	.roms = &roms,
};

// ---- its set-up: the platform's widgets, the Storage tab, and the Machine tab

maclc_settings_t maclc_settings;
static maclc_settings_t opened;

enum { ACTION_RESET, ACTION_COLD_BOOT };

static const bios_choice_t ram_sizes = {3, {2, 4, 6}, {"2 MB", "4 MB", "6 MB"}};
static const bios_choice_t speeds = {2, {MACLC_SPEED_FULL, MACLC_SPEED_LC}, {"as fast as it goes", "the LC's, at most"}};
static const bios_choice_t mouse_speeds = {8, {1, 2, 3, 4, 6, 8, 12, 16},
	{"1/8", "1/4", "3/8", "1/2", "3/4", "1", "1 1/2", "2"}};

static const bios_field_t machine_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Memory", .offset = BIOS_AT(maclc_settings_t, ram_mb),
		.key = MACLC_KEY_RAM, .flags = BIOS_LIVE, .choice = &ram_sizes,
		.help = "From the next cold boot. The more there is, the longer the Mac takes to test it at power-on."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Speed", .offset = BIOS_AT(maclc_settings_t, speed),
		.key = MACLC_KEY_SPEED, .flags = BIOS_LIVE, .choice = &speeds,
		.help = "From the next cold boot. A real LC runs at 16 MHz."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Mouse speed", .offset = BIOS_AT(maclc_settings_t, mouse_speed),
		.key = MACLC_KEY_MOUSE_SPEED, .flags = BIOS_LIVE, .choice = &mouse_speeds,
		.help = "How far the Mac's mouse moves for the USB one's motion. Today's mice are finer than Apple's was: "
			"a lower speed makes up for it. Mac OS's Mouse control panel has a speed of its own."},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = ACTION_RESET,
		.help = "As its reset button, when set-up closes. Better use Restart in the Finder's Special menu."},
	{.kind = BIOS_FIELD_ACTION, .name = "Cold boot", .id = ACTION_COLD_BOOT,
		.help = "As from power-on, its ROM loaded again, when set-up closes."},
};

static void machine_defaults(void *work) {
	*(maclc_settings_t *)work = (maclc_settings_t){.ram_mb = 6, .speed = MACLC_SPEED_FULL, .mouse_speed = 4};
}

static void machine_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	bios_after(b, id == ACTION_COLD_BOOT ? BIOS_AFTER_COLD_BOOT : BIOS_AFTER_RESET);
	bios_message(b, id == ACTION_COLD_BOOT ? "Done: the machine boots cold when set-up closes."
		: "Done: the machine resets when set-up closes.");
}

static const bios_widget_t machine_widget = {
	.title = "The Macintosh",
	.tab = BIOS_TAB_MACHINE,
	.pane = {.fields = machine_fields, .n = COUNT(machine_fields)},
	.section = SETTINGS_SECTION_MACHINE(MACHINE_TAG_MAC),
	.work = &maclc_settings,
	.opened = &opened,
	.size = sizeof maclc_settings,
	.defaults = machine_defaults,
	.action = machine_action,
};

static const line_use_t line_uses[] = {
	[MACLC_USE_MODEM] = {.name = "modem port", .needs = LINE_BYTES,
		.sees = "The Mac's modem port, at the rate above until a program sets its own; a WiFi modem's rate stays."},
	[MACLC_USE_PRINTER] = {.name = "printer port", .needs = LINE_DIAL,
		.sees = "AppleTalk on the Mac's printer port, over the modem's WiFi (LToUDP). Nothing on the modem port."},
};
static const bios_line_uses_t line = {.uses = line_uses, .n = COUNT(line_uses), .key = MACLC_KEY_LINE_USE};

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&bios_line_widget,
	&bios_storage_widget,
	&machine_widget,
};

const bios_config_t maclc_bios = {
	.title = "Macintosh LC set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.clear_all = true,
	.machine = MACHINE_TAG_MAC,
	.line = &line,
};
