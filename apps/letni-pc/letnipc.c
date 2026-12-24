// letni-pc's program around the machine (letnipc.h, bd adn.4).

#include "letnipc.h"

#include <stddef.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "letnipc_install.h"
#include "machine_tag.h"
#include "pc.h"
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

// ---- its drive: C:, an image of any size, by sectors of 512 bytes (the
// geometry below is only the least size: a 1 MB disk). Floppies come with
// their controller (bd adn.3).

static const drives_geometry_t geometry[] = {
	{.name = "hard disk", .short_name = "HD", .tracks = 2, .sides = 16, .sectors = 63, .sector_size = 512,
		.first_sector = 1, .size = 2u * 16 * 63 * 512, .any_size = true},
};
static const drives_slot_t slots[] = {
	{"C", DRIVES_TAKES(1), .unit = LETNIPC_UNIT_C, .fixed = true, .image = "FREEDOS"},
};
const drives_config_t letnipc_disks = {
	.dir = "/LETNIPC",
	.ext = "IMG",
	.drives = COUNT(slots),
	.formats = COUNT(geometry),
	.blank = 0,
	.geometry = geometry,
	.slots = slots,
};

const keyroute_escape_t letnipc_escape = {KEYROUTE_USAGE_F12, HIDKEYS_MOD_CTRL | HIDKEYS_MOD_ALT, 0, false};

// ---- the machine

static pc_config_t config;
// The VGA's planes (SRAM: core 1 reads them): all of a VGA's 256 KB
// (bd adn.5).
static uint8_t vram[LETNIPC_VRAM_SIZE];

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
	config.ide[1] = -1;
	pc_init(&config);
}

static void reset(void) {
	pc_reset();
}

void letnipc_start(uint64_t (*clock_us)(void), uint32_t (*wall_secs)(void)) {
	pc_mouse_speed(letnipc_settings.mouse_speed);
	config.clock_us = clock_us;
	config.wall_secs = wall_secs;
	config.cpu_gen = 3; // the 386, the CPU the SingleStepTests check (bd adn.13)
	config.vram = vram;
	config.vram_size = sizeof vram;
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
// and ROMs, and the Machine tab: the mouse's speed, kept in the settings
// store's X86 section, its reset and cold boot.

letnipc_settings_t letnipc_settings;
static letnipc_settings_t opened;

enum { ACTION_RESET, ACTION_COLD_BOOT };

static const bios_choice_t mouse_speeds = {8, {1, 2, 3, 4, 6, 8, 12, 16},
	{"1/8", "1/4", "3/8", "1/2", "3/4", "1", "1 1/2", "2"}};

static const bios_field_t machine_fields[] = {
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
	*(letnipc_settings_t *)work = (letnipc_settings_t){.mouse_speed = 4};
}

static void machine_apply(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	pc_mouse_speed(letnipc_settings.mouse_speed);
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
