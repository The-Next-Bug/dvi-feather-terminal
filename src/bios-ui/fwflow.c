// The firmware update's flow (fwflow.h, bd o62.2.6).
#include "fwflow.h"

#include <stdio.h>
#include <string.h>

#include "bios_internal.h"
#include "ff.h"

static const char *const paths[FWFLOW_SOURCES] = {"0:" FWFLOW_FILE, "1:" FWFLOW_FILE};

const char *fwflow_source_name(fwflow_source_t source) {
	return source == FWFLOW_USB ? "the USB stick" : "the SD card";
}

void fwflow_open(fwflow_t *p) {
	*p = (fwflow_t){.state = FWFLOW_SEARCH, .step = "Looking on the SD card and the USB stick..."};
}

fwflow_action_t fwflow_pick(fwflow_t *p, fwflow_source_t source) {
	if (p->state != FWFLOW_PICK) {
		return FWFLOW_NONE;
	}
	p->source = source;
	p->state = FWFLOW_CHECK;
	p->step = "Checking it...";
	return FWFLOW_WORK;
}

fwflow_action_t fwflow_confirm(fwflow_t *p) {
	if (p->state != FWFLOW_ASK) {
		return FWFLOW_NONE;
	}
	p->state = FWFLOW_STAGE;
	p->step = "Writing it to flash beside the running firmware...";
	return FWFLOW_WORK;
}

const char *fwflow_warning(const fwflow_t *p) {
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

static void fail(fwflow_t *p, const char *step) {
	p->state = FWFLOW_FAILED;
	p->step = step;
}

static void progress(void *ctx, uint32_t done, uint32_t total) {
	fwflow_progress_t *c = ctx;
	// Shown again only when the bar grows: showing holds up the writing.
	unsigned before = c->p->total ? (unsigned)((uint64_t)c->p->done * FWFLOW_BAR_WIDTH / c->p->total) : 0;
	c->p->done = done;
	c->p->total = total;
	if (!total || (unsigned)((uint64_t)done * FWFLOW_BAR_WIDTH / total) != before) {
		c->plat->show(c->p);
	}
}

static bool found(fwflow_source_t source) {
	FILINFO info;
	return f_stat(paths[source], &info) == FR_OK && !(info.fattrib & AM_DIR);
}

// Check p->source's file and ask.
static void check(fwflow_t *p, const fwflow_platform_t *plat) {
	bool usb = p->source == FWFLOW_USB;
	if (!plat->check(paths[p->source], &p->found, p->info, sizeof p->info)) {
		fail(p, usb ? "FIRMWARE.UF2 on the USB stick cannot be installed:"
			: "FIRMWARE.UF2 on the SD card cannot be installed:");
		return;
	}
	p->state = FWFLOW_ASK;
	p->running = plat->running;
	p->step = NULL;
}

// Look on the card and the stick: the file on one is checked, on both the
// user picks.
static void search(fwflow_t *p, const fwflow_platform_t *plat) {
	bool card = p->mounted = plat->mount(p->info, sizeof p->info); // info: why not
	bool stick = plat->stick && plat->stick();
	bool on_card = card && found(FWFLOW_SD);
	bool on_stick = stick && found(FWFLOW_USB);
	if (on_card && on_stick) {
		p->state = FWFLOW_PICK;
		p->step = "FIRMWARE.UF2 is on both: install which one?";
	} else if (on_card || on_stick) {
		p->source = on_stick ? FWFLOW_USB : FWFLOW_SD;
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

fwflow_action_t fwflow_run(fwflow_t *p, const fwflow_platform_t *plat) {
	if (p->state == FWFLOW_SEARCH || p->state == FWFLOW_CHECK) {
		plat->show(p);
		if (p->state == FWFLOW_SEARCH) {
			search(p, plat);
		} else {
			check(p, plat);
		}
		return FWFLOW_REDRAW;
	}
	if (p->state != FWFLOW_STAGE) {
		return FWFLOW_NONE;
	}
	plat->show(p);
	fwflow_progress_t ctx = {p, plat};
	if (!plat->stage(paths[p->source], progress, &ctx, p->info, sizeof p->info)) {
		fail(p, "Writing it failed (nothing was changed):");
		return FWFLOW_REDRAW;
	}
	// The file stays as it is, so that the same card or stick updates the
	// next board too (user, 2026-12-15). Leave the card's file system
	// clean: the board restarts from here.
	plat->unmount(true);
	p->mounted = false;
	snprintf(p->info, sizeof p->info, "The board restarts with it in a few seconds.");
	p->step = "Installing the new firmware: do not power off.";
	// The USB host has been seen not working after this restart until a
	// power cycle (cause not known yet; the restart is a watchdog reboot,
	// not a power-on).
	p->note = "Afterwards, if USB devices do not work, power the board off and on.";
	plat->show(p);
	plat->commit();
	// Only on the host: as after a failure.
	fail(p, "The firmware was not installed.");
	return FWFLOW_REDRAW;
}

void fwflow_close(fwflow_t *p, const fwflow_platform_t *plat) {
	if (p->mounted) {
		plat->unmount(false);
	}
	p->mounted = false;
}
