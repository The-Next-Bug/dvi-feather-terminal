// The firmware update's flow (fwflow.h, bd o62.2.6; out of src/ui/fwpanel.c).
#include "fwflow.h"

#include <stdio.h>
#include <string.h>

#include "ff.h"

static const char *const paths[FWPANEL_SOURCES] = {"0:" FWPANEL_FILE, "1:" FWPANEL_FILE};
static const char *const old_paths[FWPANEL_SOURCES] = {"0:" FWPANEL_FILE_OLD, "1:" FWPANEL_FILE_OLD};

#if DVT_TESTING
const char *fwpanel_path(fwpanel_source_t source) {
	return paths[source];
}
#endif

const char *fwpanel_source_name(fwpanel_source_t source) {
	return source == FWPANEL_USB ? "the USB stick" : "the SD card";
}

void fwpanel_open(fwpanel_t *p) {
	*p = (fwpanel_t){.state = FWPANEL_SEARCH, .step = "Looking for FIRMWARE.UF2 on the SD card and USB stick..."};
}

fwpanel_action_t fwpanel_pick(fwpanel_t *p, fwpanel_source_t source) {
	if (p->state != FWPANEL_PICK) {
		return FWPANEL_NONE;
	}
	p->source = source;
	p->state = FWPANEL_CHECK;
	p->step = "Checking it...";
	return FWPANEL_WORK;
}

fwpanel_action_t fwpanel_confirm(fwpanel_t *p) {
	if (p->state != FWPANEL_ASK) {
		return FWPANEL_NONE;
	}
	p->state = FWPANEL_STAGE;
	p->step = "Writing it to flash beside the running firmware";
	return FWPANEL_WORK;
}

const char *fwpanel_warning(const fwpanel_t *p) {
	static char text[64];
	const firmware_id_t *id = &p->found;
	text[0] = '\0';
	if (p->running && id->name[0] && strncmp(id->board, p->running->board, sizeof id->board) != 0) {
		snprintf(text, sizeof text, "Made for another board: %.*s", (int)sizeof id->board, id->board);
	} else if (id->name[0] && !(id->flags & FIRMWARE_ID_UPDATES)) {
		snprintf(text, sizeof text, "It cannot update itself: only BOOTSEL and USB get you back.");
	}
	return text;
}

static void fail(fwpanel_t *p, const char *step) {
	p->state = FWPANEL_FAILED;
	p->step = step;
}

// The staging's progress callback context.
typedef struct {
	fwpanel_t *p;
	const fwpanel_platform_t *plat;
} progress_ctx_t;

static void progress(void *ctx, uint32_t done, uint32_t total) {
	progress_ctx_t *c = ctx;
	// Shown again only when the bar grows: showing holds up the writing.
	unsigned before = c->p->total ? (unsigned)((uint64_t)c->p->done * FWPANEL_BAR_WIDTH / c->p->total) : 0;
	c->p->done = done;
	c->p->total = total;
	if (!total || (unsigned)((uint64_t)done * FWPANEL_BAR_WIDTH / total) != before) {
		c->plat->show(c->p);
	}
}

// Rename the installed file to FIRMWARE.OLD on its volume (replacing an
// older one). False if it could not be renamed.
static bool retire_file(fwpanel_source_t source) {
	f_unlink(old_paths[source]);
	return f_rename(paths[source], old_paths[source]) == FR_OK;
}

static bool found(fwpanel_source_t source) {
	FILINFO info;
	return f_stat(paths[source], &info) == FR_OK && !(info.fattrib & AM_DIR);
}

// Check p->source's file and ask.
static void check(fwpanel_t *p, const fwpanel_platform_t *plat) {
	bool usb = p->source == FWPANEL_USB;
	if (!plat->check(paths[p->source], &p->found, p->info, sizeof p->info)) {
		fail(p, usb ? "FIRMWARE.UF2 on the USB stick cannot be installed:"
			: "FIRMWARE.UF2 on the SD card cannot be installed:");
		return;
	}
	p->state = FWPANEL_ASK;
	p->running = plat->running;
	if (p->found.name[0] && strcmp(p->found.name, p->running->name) != 0) {
		p->step = usb ? "Another firmware: install it from the USB stick and restart (Y/N)?"
			: "Another firmware: install it from the SD card and restart (Y/N)?";
		return;
	}
	p->step = usb ? "Install it from the USB stick and restart (Y/N)?"
		: "Install it from the SD card and restart (Y/N)?";
}

// Look on the card and the stick: the file on one is checked, on both the
// user picks.
static void search(fwpanel_t *p, const fwpanel_platform_t *plat) {
	bool card = p->mounted = plat->mount(p->info, sizeof p->info); // info: why not
	bool stick = plat->stick && plat->stick();
	bool on_card = card && found(FWPANEL_SD);
	bool on_stick = stick && found(FWPANEL_USB);
	if (on_card && on_stick) {
		p->state = FWPANEL_PICK;
		p->step = "FIRMWARE.UF2 is on both the SD card and the USB stick.";
		snprintf(p->info, sizeof p->info, "Install which one?");
	} else if (on_card || on_stick) {
		p->source = on_stick ? FWPANEL_USB : FWPANEL_SD;
		check(p, plat);
	} else if (!card && !stick) {
		fail(p, "No SD card or USB stick to update from:"); // the card's reason
	} else {
		fail(p, "No FIRMWARE.UF2 to install:");
		snprintf(p->info, sizeof p->info, "none in the root of %s",
			card && stick ? "the SD card or the USB stick"
			: card ? "the SD card (and no USB stick)" : "the USB stick (and no SD card)");
	}
}

fwpanel_action_t fwpanel_run(fwpanel_t *p, const fwpanel_platform_t *plat) {
	if (p->state == FWPANEL_SEARCH || p->state == FWPANEL_CHECK) {
		plat->show(p);
		if (p->state == FWPANEL_SEARCH) {
			search(p, plat);
		} else {
			check(p, plat);
		}
		return FWPANEL_REDRAW;
	}
	if (p->state != FWPANEL_STAGE) {
		return FWPANEL_NONE;
	}
	plat->show(p);
	progress_ctx_t ctx = {p, plat};
	if (!plat->stage(paths[p->source], progress, &ctx, p->info, sizeof p->info)) {
		fail(p, "Writing it failed (nothing was changed):");
		return FWPANEL_REDRAW;
	}
	bool renamed = retire_file(p->source);
	// Leave the card's file system clean: the board restarts from here.
	plat->unmount(true);
	p->mounted = false;
	snprintf(p->info, sizeof p->info, "The board restarts with it in a few seconds.%s",
		renamed ? "" : " (FIRMWARE.UF2 not renamed)");
	p->step = "Installing the new firmware: do not power off.";
	// The USB host has been seen not working after this restart until a
	// power cycle (cause not known yet; the restart is a watchdog reboot,
	// not a power-on).
	p->note = "Afterwards, if USB devices do not work, power the board off and on.";
	plat->show(p);
	plat->commit();
	// Only on the host: as after a failure.
	fail(p, "The firmware was not installed.");
	return FWPANEL_REDRAW;
}

void fwpanel_close(fwpanel_t *p, const fwpanel_platform_t *plat) {
	if (p->mounted) {
		plat->unmount(false);
	}
	p->mounted = false;
}
