// letni-pc's program around the machine (letnipc.h, bd adn.4).

#include "letnipc.h"

#include <stddef.h>
#include <string.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "letnipc_install.h"
#include "machine_tag.h"
#include "pc.h"
#include "pc_fat12.h"
#include "romslots.h"
#include "w_storage.h"

// ---- its ROMs: SeaBIOS (lib/seabios, src/pc/seabios/build.sh), which
// ends at 1 MB, and its VGA BIOS, which SeaBIOS runs from C0000h. Any
// file will do; the known one is the firmware's (letnipc_install.h).

#define BIOS_ADDRESS (0x100000u - PC_BIOS_MAX)
#define VGABIOS_ADDRESS 0xc0000u
#define VGABIOS_SIZE 0x8000u

static const romslot_t rom_slots[] = {
	{"BIOS", "The BIOS (SeaBIOS)", BIOS_ADDRESS, PC_BIOS_MAX, "BIOS.BIN", &letnipc_roms[0], 1, .needed = true},
	{"VGA", "The VGA BIOS", VGABIOS_ADDRESS, VGABIOS_SIZE, "VGABIOS.BIN", &letnipc_roms[1], 1, .needed = true},
};
static romslots_config_t roms = {
	.slots = rom_slots,
	.n = COUNT(rom_slots),
	.memory = NULL, // letnipc_memory
	.base = LETNIPC_ROM_BASE,
	.size = LETNIPC_ROM_SPACE,
};

// ---- its drives: floppies A: and B:, of any standard size, changed while
// the PC runs, and hard disks C: and D:, images of any size by sectors of
// 512 bytes (at least 1 MB: the last geometry below). The hard disks before
// it are the sizes set-up makes: 16 heads and 63 sectors, whole cylinders.

#define HARD_DISK(name, cylinders) {name, "HD", cylinders, 16, 63, 512, 1, false, \
	(uint32_t)(cylinders) * 16 * 63 * 512, false, true}

static const drives_geometry_t geometry[] = {
	DRIVES_GEOMETRY("360 KB floppy", "360K", 40, 2, 9, 512, 1, true),
	DRIVES_GEOMETRY("720 KB floppy", "720K", 80, 2, 9, 512, 1, true),
	DRIVES_GEOMETRY("1.2 MB floppy", "1.2M", 80, 2, 15, 512, 1, true),
	DRIVES_GEOMETRY("1.44 MB floppy", "1.4M", 80, 2, 18, 512, 1, true),
	HARD_DISK("20 MB hard disk", 40),
	HARD_DISK("40 MB hard disk", 80),
	HARD_DISK("100 MB hard disk", 200),
	HARD_DISK("250 MB hard disk", 500),
	HARD_DISK("500 MB hard disk", 1000),
	HARD_DISK("1 GB hard disk", 2000),
	HARD_DISK("2 GB hard disk", 4000),
	{.name = "hard disk", .short_name = "HD", .tracks = 2, .sides = 16, .sectors = 63, .sector_size = 512,
		.first_sector = 1, .size = 2u * 16 * 63 * 512, .any_size = true},
};
#define FLOPPIES (DRIVES_TAKES(1) | DRIVES_TAKES(2) | DRIVES_TAKES(3) | DRIVES_TAKES(4))
#define HARD_DISKS (DRIVES_TAKES(5) | DRIVES_TAKES(6) | DRIVES_TAKES(7) | DRIVES_TAKES(8) | DRIVES_TAKES(9) | \
	DRIVES_TAKES(10) | DRIVES_TAKES(11) | DRIVES_TAKES(12))
static const drives_slot_t slots[] = {
	{"A", FLOPPIES, .unit = LETNIPC_UNIT_A},
	{"B", FLOPPIES, .unit = LETNIPC_UNIT_B},
	{"C", HARD_DISKS, .unit = LETNIPC_UNIT_C, .fixed = true, .image = "FREEDOS"},
	{"D", HARD_DISKS, .unit = LETNIPC_UNIT_D, .fixed = true},
};
const drives_config_t letnipc_disks = {
	.dir = "/LETNIPC",
	.ext = "IMG",
	.drives = COUNT(slots),
	.formats = COUNT(geometry),
	.blank = 0,
	.geometry = geometry,
	.slots = slots,
	.fresh = pc_fat12_fresh,
};

const keyroute_escape_t letnipc_escape = {KEYROUTE_USAGE_F12, HIDKEYS_MOD_CTRL | HIDKEYS_MOD_ALT, 0, false};

// ---- the machine

static pc_config_t config;
// The VGA's planes (SRAM: core 1 reads them): all of a VGA's 256 KB
// (bd adn.5).
_Alignas(uint32_t) uint8_t letnipc_vram[LETNIPC_VRAM_SIZE];
static uint8_t fonts[PC_FONTS_SIZE]; // its packed fonts
static uint8_t lent[LETNIPC_LEND_MAX] DVT_PSRAM_BSS(letnipc); // what was there
static size_t lent_size;

void *letnipc_vram_lend(size_t size) {
	lent_size = size < sizeof lent ? size : sizeof lent;
	memcpy(lent, letnipc_vram, lent_size);
	return letnipc_vram;
}

void letnipc_vram_reclaim(void) {
	memcpy(letnipc_vram, lent, lent_size);
}

void letnipc_memory(uint8_t *ram, uint32_t ram_size, uint8_t *rom_space) {
	config.ram = ram;
	config.ram_size = ram_size;
	roms.memory = rom_space;
	letnipc_roms_init();
}

uint32_t letnipc_ram_size(void) {
	return config.ram_size;
}

static void cold_boot(void) {
	const romslot_state_t *vga = romslots_state(1);
	config.bios = roms.memory + (BIOS_ADDRESS - LETNIPC_ROM_BASE);
	config.bios_size = PC_BIOS_MAX;
	config.vgabios = vga->on && vga->length ? roms.memory + (vga->address - LETNIPC_ROM_BASE) : NULL;
	config.vgabios_size = vga->length;
	config.ide[0] = (int)drives_of_unit(LETNIPC_UNIT_C);
	config.ide[1] = (int)drives_of_unit(LETNIPC_UNIT_D);
	config.floppy[0] = (int)drives_of_unit(LETNIPC_UNIT_A);
	config.floppy[1] = (int)drives_of_unit(LETNIPC_UNIT_B);
	pc_init(&config);
}

static void take_settings(void) {
	pc_mouse_speed(letnipc_settings.mouse_speed);
	config.boot_floppy = letnipc_settings.boot == LETNIPC_BOOT_A;
	config.sound_card = letnipc_settings.sound;
}

static void reset(void) {
	pc_reset();
}

void letnipc_start(uint64_t (*clock_us)(void), uint32_t (*wall_secs)(void)) {
	take_settings();
	config.clock_us = clock_us;
	config.wall_secs = wall_secs;
	config.cpu_gen = 3; // the 386, the CPU the SingleStepTests check (bd adn.13)
	config.vram = letnipc_vram;
	config.vram_size = sizeof letnipc_vram;
	config.fonts = fonts;
	cold_boot();
}

void letnipc_run(uint32_t max_us) {
	pc_run(max_us);
}

void letnipc_key(void *ctx, const key_event_t *ev) {
	pc_key(ctx, ev);
}

void letnipc_mouse(void *ctx, const mouse_event_t *ev) {
	pc_mouse(ctx, ev);
}

gfx_vga_t *letnipc_video(unsigned w, unsigned h, unsigned bottom) {
	return pc_video(w, h, bottom);
}

const shell_machine_t letnipc_machine = {
	.disks = {
		.builtin = letnipc_is_builtin,
		.replaces = letnipc_replaces,
		.install = letnipc_install,
	},
	.reset = reset,
	.cold_boot = cold_boot,
	.roms = &roms,
};

// ---- its set-up: the platform's widgets, the Storage tab for its drive
// and ROMs, and the Machine tab: the mouse's speed and what it boots
// from, kept in the settings store's X86 section, its reset and cold boot.

letnipc_settings_t letnipc_settings;
static letnipc_settings_t opened;

enum { ACTION_RESET, ACTION_COLD_BOOT };

static const bios_choice_t mouse_speeds = {8, {1, 2, 3, 4, 6, 8, 12, 16},
	{"1/8", "1/4", "3/8", "1/2", "3/4", "1", "1 1/2", "2"}};

static const bios_choice_t boots = {2, {LETNIPC_BOOT_A, LETNIPC_BOOT_C}, {"A:, then C:", "C: only"}};

static const bios_choice_t cards = {3, {PC_SOUND_NONE, PC_SOUND_ADLIB, PC_SOUND_SB16},
	{"none", "AdLib", "Sound Blaster 16"}};

static const bios_field_t machine_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Boot from", .offset = BIOS_AT(letnipc_settings_t, boot),
		.key = LETNIPC_KEY_BOOT, .flags = BIOS_LIVE, .choice = &boots,
		.help = "Where the PC starts from at its next restart. A: is passed over when it has no disk."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Sound card", .offset = BIOS_AT(letnipc_settings_t, sound),
		.key = LETNIPC_KEY_SOUND, .flags = BIOS_LIVE, .choice = &cards,
		.help = "From the PC's next restart. The Sound Blaster is at 220h, IRQ 5, DMA 1 and 5, and has the AdLib's FM too. The PC speaker always works."},
	{.kind = BIOS_FIELD_CHOICE, .name = "Mouse speed", .offset = BIOS_AT(letnipc_settings_t, mouse_speed),
		.key = LETNIPC_KEY_MOUSE_SPEED, .flags = BIOS_LIVE, .choice = &mouse_speeds,
		.help = "How far the PC's mouse moves for the USB one's motion. Today's mice are finer than those "
			"DOS and Windows 3 were made for: a lower speed makes up for it."},
	{.kind = BIOS_FIELD_ACTION, .name = "Reset the machine", .id = ACTION_RESET,
		.help = "As its reset button, when set-up closes: the memory stays."},
	{.kind = BIOS_FIELD_ACTION, .name = "Cold boot", .id = ACTION_COLD_BOOT,
		.help = "As from power-on, its ROMs loaded again, when set-up closes."},
};

static void machine_defaults(void *work) {
	*(letnipc_settings_t *)work = (letnipc_settings_t){.mouse_speed = 4, .boot = LETNIPC_BOOT_A, .sound = PC_SOUND_SB16};
}

static void machine_apply(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	take_settings();
}

static void machine_action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	bios_after(b, id == ACTION_COLD_BOOT ? BIOS_AFTER_COLD_BOOT : BIOS_AFTER_RESET);
	bios_message(b, id == ACTION_COLD_BOOT ? "Done: the machine boots cold when set-up closes."
		: "Done: the machine resets when set-up closes.");
}

static const bios_widget_t machine_widget = {
	.title = "The PC",
	.tab = BIOS_TAB_MACHINE,
	.pane = {.fields = machine_fields, .n = COUNT(machine_fields)},
	.section = SETTINGS_SECTION_MACHINE(MACHINE_TAG_X86),
	.work = &letnipc_settings,
	.opened = &opened,
	.size = sizeof letnipc_settings,
	.defaults = machine_defaults,
	.apply = machine_apply,
	.action = machine_action,
};

static const bios_widget_t *const widgets[] = {
	BIOS_PLATFORM_WIDGETS,
	&bios_storage_widget,
	&machine_widget,
};

const bios_config_t letnipc_bios = {
	.title = "letni-pc set-up",
	.widgets = widgets,
	.n = COUNT(widgets),
	.save = bios_store_bound_save,
	.clear_all = true,
	.machine = MACHINE_TAG_X86,
};
