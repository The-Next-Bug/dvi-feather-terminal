// The Firmware widget (bios_widgets.h, bd o62.2.6): the update, as a
// sub-pane on the Exit tab over the flow in fwflow.c, which does the work.
// Its rows come and go with the flow's state; the slow steps (looking on the
// card and the stick, checking, writing) run from the main loop (poll), one
// at a time, the pane shown before each.
#include <stdio.h>
#include <string.h>

#include "bios_widgets.h"

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
#define BAR 40 // the progress bar's steps

enum {
	FW_RUNNING,
	FW_STEP,
	FW_INFO,
	FW_FILE,
	FW_FOUND,
	FW_BOARD,
	FW_WARNING,
	FW_ANOTHER,
	FW_PROGRESS,
	FW_PICK_SD,
	FW_PICK_USB,
	FW_INSTALL,
	FW_INSTALL_YES, // the question's Y
	FW_AGAIN,
};

static const bios_field_t update_fields[] = {
	{.kind = BIOS_FIELD_INFO, .name = "Running", .id = FW_RUNNING},
	{.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = FW_STEP},
	{.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = FW_INFO},
	{.kind = BIOS_FIELD_INFO, .name = "File", .id = FW_FILE},
	{.kind = BIOS_FIELD_INFO, .name = "Its firmware", .id = FW_FOUND},
	{.kind = BIOS_FIELD_INFO, .name = "Made for", .id = FW_BOARD},
	{.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = FW_WARNING},
	{.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = FW_ANOTHER},
	{.kind = BIOS_FIELD_INFO, .flags = BIOS_WIDE, .id = FW_PROGRESS},
	{.kind = BIOS_FIELD_ACTION, .name = "Install the SD card's", .id = FW_PICK_SD,
		.help = "Check FIRMWARE.UF2 on the SD card, then say which firmware it is before installing it."},
	{.kind = BIOS_FIELD_ACTION, .name = "Install the USB stick's", .id = FW_PICK_USB,
		.help = "Check FIRMWARE.UF2 on the USB stick, then say which firmware it is before installing it."},
	{.kind = BIOS_FIELD_ACTION, .name = "Install it and restart", .id = FW_INSTALL,
		.help = "Write it to flash beside the running firmware, then restart with it. Do not power off "
			"meanwhile. The file stays, for the next board. Asks first."},
	{.kind = BIOS_FIELD_ACTION, .name = "Look again", .id = FW_AGAIN,
		.help = "Look for FIRMWARE.UF2 on the SD card and the USB stick again: after putting one in."},
};

static const bios_pane_t update_pane = {
	.title = "Firmware update",
	.fields = update_fields,
	.n = COUNT(update_fields),
};

static const bios_field_t fields[] = {
	{.kind = BIOS_FIELD_PANE, .name = "Update the firmware", .pane = &update_pane,
		.help = "Install FIRMWARE.UF2 from the root of the SD card or a USB stick: this firmware's newer "
			"version, or another firmware for this board."},
};

// The update while its pane is open: one at a time.
static struct {
	fwpanel_t flow;
	fwpanel_platform_t plat; // the board's, shown through the frame
	bios_t *bios;
	bool open, work;
	char question[80];
} fw;

static bool present(const bios_t *b) {
	return bios_board(b) && bios_board(b)->update;
}

// The long steps hold up the main loop: the pane is shown before each and
// as the writing goes on.
static void show(const fwpanel_t *p) {
	(void)p;
	bios_draw(fw.bios);
	const bios_board_t *board = bios_board(fw.bios);
	if (board->show) {
		board->show();
	}
}

static void pane_open(bios_t *b, const bios_widget_t *w, const bios_pane_t *pane, bool open) {
	(void)w;
	(void)pane;
	if (open) {
		fw.bios = b;
		fw.plat = *bios_board(b)->update;
		fw.plat.show = show;
		fwpanel_open(&fw.flow);
		fw.open = fw.work = true; // the search
	} else if (fw.open) {
		fwpanel_close(&fw.flow, &fw.plat);
		fw.open = fw.work = false;
	}
}

static bool poll(bios_t *b, const bios_widget_t *w) {
	(void)b;
	(void)w;
	if (!fw.open || !fw.work) {
		return false;
	}
	fw.work = false;
	fwpanel_run(&fw.flow, &fw.plat); // staging ends in the restart
	return true;
}

static bool another(void) {
	const fwpanel_t *p = &fw.flow;
	return p->found.name[0] && p->running && strncmp(p->found.name, p->running->name, sizeof p->found.name) != 0;
}

static bool other_board(void) {
	const fwpanel_t *p = &fw.flow;
	return p->found.name[0] && p->running && strncmp(p->found.board, p->running->board, sizeof p->found.board) != 0;
}

static void action(bios_t *b, const bios_widget_t *w, uint8_t id) {
	(void)w;
	fwpanel_action_t a = FWPANEL_NONE;
	switch (id) {
	case FW_PICK_SD:
	case FW_PICK_USB:
		a = fwpanel_pick(&fw.flow, id == FW_PICK_SD ? FWPANEL_SD : FWPANEL_USB);
		break;
	case FW_INSTALL:
		snprintf(fw.question, sizeof fw.question, another() ? "Install %.*s %.*s in place of this firmware and restart? Y / N"
			: "Install %.*s %.*s and restart? Y / N",
			(int)sizeof fw.flow.found.name, fw.flow.found.name[0] ? fw.flow.found.name : "it",
			(int)sizeof fw.flow.found.version, fw.flow.found.version);
		bios_ask(b, w, fw.question, FW_INSTALL_YES);
		break;
	case FW_INSTALL_YES:
		a = fwpanel_confirm(&fw.flow);
		break;
	case FW_AGAIN:
		fwpanel_close(&fw.flow, &fw.plat);
		fwpanel_open(&fw.flow);
		a = FWPANEL_WORK;
		break;
	default:
		break;
	}
	if (a == FWPANEL_WORK) {
		fw.work = true;
	}
}

static bool shown(const bios_t *b, const bios_widget_t *w, const bios_field_t *f) {
	(void)b;
	(void)w;
	if (f->kind == BIOS_FIELD_PANE) {
		return true;
	}
	const fwpanel_state_t s = fw.flow.state;
	const bool asking = s == FWPANEL_ASK;
	switch (f->id) {
	case FW_RUNNING:
		return true;
	case FW_STEP:
		return !asking;
	case FW_INFO:
		return s == FWPANEL_FAILED || (s == FWPANEL_STAGE && fw.flow.note);
	case FW_FILE:
	case FW_FOUND:
		return asking;
	case FW_BOARD:
		return asking && fw.flow.found.name[0];
	case FW_WARNING:
		return asking && fwpanel_warning(&fw.flow)[0];
	case FW_ANOTHER:
		return asking && another();
	case FW_PROGRESS:
		return s == FWPANEL_STAGE && (fw.flow.total || fw.flow.note);
	case FW_PICK_SD:
	case FW_PICK_USB:
		return s == FWPANEL_PICK;
	case FW_INSTALL:
		return asking;
	case FW_AGAIN:
		return s == FWPANEL_PICK || asking || s == FWPANEL_FAILED;
	default:
		return false;
	}
}

static void id_text(const firmware_id_t *id, char *text, size_t n) {
	snprintf(text, n, "%.*s %.*s", (int)sizeof id->name, id->name, (int)sizeof id->version, id->version);
}

static void info(const bios_t *b, const bios_widget_t *w, uint8_t id, char *text, size_t n) {
	(void)w;
	const fwpanel_t *p = &fw.flow;
	const firmware_id_t *running = bios_board(b)->update->running;
	text[0] = '\0';
	switch (id) {
	case FW_RUNNING:
		if (running) {
			id_text(running, text, n);
		}
		break;
	case FW_STEP:
		snprintf(text, n, "%s",
			p->state == FWPANEL_SEARCH ? "Looking on the SD card and the USB stick..."
			: p->state == FWPANEL_PICK ? "FIRMWARE.UF2 is on both: install which one?"
			: p->state == FWPANEL_STAGE && !p->note ? "Writing it to flash beside the running firmware..."
			: p->step ? p->step : "");
		break;
	case FW_INFO:
		snprintf(text, n, "%s", p->info);
		break;
	case FW_FILE:
		snprintf(text, n, "on %s", fwpanel_source_name(p->source));
		break;
	case FW_FOUND:
		if (p->found.name[0]) {
			id_text(&p->found, text, n);
		} else {
			snprintf(text, n, "an older build: no name in it");
		}
		break;
	case FW_BOARD:
		snprintf(text, n, "%.*s", (int)sizeof p->found.board, p->found.board);
		break;
	case FW_WARNING:
		if (other_board()) {
			// Without the board's name, which may not fit (Main has it).
			snprintf(text, n, "Not made for this board: it may not start.");
		} else {
			snprintf(text, n, "%s", fwpanel_warning(p));
		}
		break;
	case FW_ANOTHER:
		snprintf(text, n, "Another firmware: it takes this one's place.");
		break;
	case FW_PROGRESS:
		if (p->note) {
			snprintf(text, n, "%s", p->note);
		} else if (p->total && n > BAR + 8) {
			const unsigned steps = (unsigned)((uint64_t)p->done * BAR / p->total);
			text[0] = '[';
			for (unsigned i = 0; i < BAR; ++i) {
				text[1 + i] = i < steps ? '#' : '.';
			}
			snprintf(text + 1 + BAR, n - 1 - BAR, "] %3u%%", (unsigned)((uint64_t)p->done * 100 / p->total));
		}
		break;
	default:
		break;
	}
}

const bios_widget_t bios_firmware_widget = {
	.title = "Firmware",
	.tab = BIOS_TAB_EXIT,
	.pane = {.fields = fields, .n = COUNT(fields)},
	.present = present,
	.shown = shown,
	.action = action,
	.info = info,
	.pane_open = pane_open,
	.poll = poll,
};
