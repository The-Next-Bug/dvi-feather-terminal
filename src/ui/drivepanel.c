#include "drivepanel.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "scratch.h"

// The text starts inside the box (screen_frame).

// The column of the choices: after the longest label, "A:" or "HD0:".
static unsigned name_col(void) {
	size_t w = 1;
	for (unsigned d = 0; d < drives_count(); ++d) {
		size_t n = strlen(drives_slot(d)->label);
		w = n > w ? n : w;
	}
	return PANEL_LEFT + 5 + (unsigned)w;
}

static void read_images(drivepanel_t *p) {
	p->n_images = drives_list(p->images, DRIVES_LIST_MAX);
	for (unsigned i = 0; i < p->n_images; ++i) {
		p->formats[i] = drives_image_format(p->images[i]);
	}
}

// Whether image (an index) can go in drive. A file that is no image can be
// picked too: the panel says so, and mounting it fails.
static bool fits(const drivepanel_t *p, unsigned drive, int image) {
	return p->formats[image] == DRIVES_NONE || drives_takes(drive, p->formats[image]);
}

static int index_of(const drivepanel_t *p, const char *name) {
	if (name) {
		for (unsigned i = 0; i < p->n_images; ++i) {
			if (strcmp(p->images[i], name) == 0) {
				return (int)i;
			}
		}
	}
	return -1;
}

// The set the choices are (a set with images not on the card: as picked,
// with those drives none), else -1.
static void match_set(drivepanel_t *p) {
	p->set = -1;
	for (unsigned i = 0; i < p->n_sets; ++i) {
		unsigned d = 0;
		while (d < DRIVES && p->set_choice[i][d] == p->choice[d]) {
			++d;
		}
		if (d == DRIVES) {
			p->set = (int)i;
			return;
		}
	}
}

// Read the sets on the card. An image not on the card, or on two drives
// (a set written by hand), is left as none and counted; so is one the
// drive does not take.
static void read_sets(drivepanel_t *p) {
	p->n_sets = drives_sets(p->sets, DRIVES_SETS_MAX);
	for (unsigned i = 0; i < p->n_sets; ++i) {
		char images[DRIVES][DRIVES_NAME_MAX + 1];
		if (!drives_set_read(p->sets[i], images)) {
			memset(images, 0, sizeof images);
		}
		p->set_missing[i] = p->set_misfits[i] = 0;
		for (unsigned d = 0; d < DRIVES; ++d) {
			int at = images[d][0] ? index_of(p, images[d]) : -1;
			for (unsigned e = 0; at >= 0 && e < d; ++e) {
				if (p->set_choice[i][e] == at) {
					at = -1;
				}
			}
			if (images[d][0] && at < 0) {
				++p->set_missing[i];
			} else if (at >= 0 && !fits(p, d, at)) {
				++p->set_misfits[i];
				at = -1;
			}
			p->set_choice[i][d] = (int8_t)at;
		}
	}
	match_set(p);
}

// No disks but the RAM disk.
static bool card_empty(const drivepanel_t *p) {
	return p->n_images == 0 || (p->n_images == 1 && strcmp(p->images[0], DRIVES_RAMDISK) == 0);
}

static const char *card_problem(const drivepanel_t *p) {
	return p->program->card_problem ? p->program->card_problem() : NULL;
}

void drivepanel_open(drivepanel_t *p, const drivepanel_program_t *program) {
	memset(p, 0, sizeof *p);
	p->program = program;
	read_images(p);
	for (unsigned d = 0; d < DRIVES; ++d) {
		p->choice[d] = p->mounted[d] = index_of(p, drives_name(d));
	}
	read_sets(p);
	p->disks_page = card_empty(p);
}

// ---- the Disks page (bd 5rq) ----

// Keep the selected disk in the list and on the screen.
static void show_disk(drivepanel_t *p) {
	if (p->disk >= p->n_images) {
		p->disk = p->n_images ? p->n_images - 1 : 0;
	}
	if (p->disk < p->disk_top) {
		p->disk_top = p->disk;
	} else if (p->disk >= p->disk_top + DRIVEPANEL_DISK_ROWS) {
		p->disk_top = p->disk - DRIVEPANEL_DISK_ROWS + 1;
	}
	if (p->disk_top + DRIVEPANEL_DISK_ROWS > p->n_images) {
		p->disk_top = p->n_images > DRIVEPANEL_DISK_ROWS ? p->n_images - DRIVEPANEL_DISK_ROWS : 0;
	}
}

// Read the images again after renaming, deleting or making one: the drives'
// choices kept by name (from renamed to), the sets read again, select
// selected if it is there.
static void relist(drivepanel_t *p, const char *from, const char *to, const char *select) {
	char chosen[DRIVES][DRIVES_NAME_MAX + 1];
	for (unsigned d = 0; d < DRIVES; ++d) {
		const char *name = p->choice[d] >= 0 ? p->images[p->choice[d]] : "";
		strcpy(chosen[d], from && strcmp(name, from) == 0 ? to : name);
	}
	read_images(p);
	for (unsigned d = 0; d < DRIVES; ++d) {
		p->mounted[d] = index_of(p, drives_name(d));
		p->choice[d] = chosen[d][0] ? index_of(p, chosen[d]) : -1;
	}
	read_sets(p);
	int at = index_of(p, select);
	if (at >= 0) {
		p->disk = (unsigned)at;
	}
	show_disk(p);
}

// The drive name is mounted on ("" if none), as "on C:".
#define MOUNTED_ON_MAX (3 + DRIVES_LABEL_MAX + 2)
static const char *mounted_on(const char *name, char text[MOUNTED_ON_MAX]) {
	text[0] = '\0';
	for (unsigned d = 0; d < drives_count(); ++d) {
		if (drives_name(d) && strcmp(drives_name(d), name) == 0) {
			snprintf(text, MOUNTED_ON_MAX, "on %s:", drives_slot(d)->label);
		}
	}
	return text;
}

// R or D on the selected disk: its prompt, or why not.
static void start_disk_prompt(drivepanel_t *p, drivepanel_prompt_t prompt) {
	if (p->n_images == 0) {
		p->message = "No disks on the card";
	} else if (strcmp(p->images[p->disk], DRIVES_RAMDISK) == 0) {
		p->message = prompt == DRIVEPANEL_PROMPT_RENAME ? "The RAM disk cannot be renamed"
			: "The RAM disk cannot be deleted: it is blank at power-on";
	} else {
		p->prompt = prompt;
		strcpy(p->name, prompt == DRIVEPANEL_PROMPT_RENAME ? p->images[p->disk] : "");
	}
}

// N, I or F: the prompt, the work, or why not.
static drivepanel_action_t start_card_job(drivepanel_t *p, uint8_t c) {
	const drivepanel_program_t *prog = p->program;
	const char *problem = card_problem(p);
	char card[48];
	p->name[0] = '\0';
	if (c == 'F') {
		if (prog->card(card, sizeof card)) {
			p->prompt = DRIVEPANEL_PROMPT_CARD;
		} else {
			p->message = "No card to format";
		}
	} else if (problem) {
		p->message = problem;
	} else if (c == 'N') {
		p->prompt = DRIVEPANEL_PROMPT_NEW;
	} else {
		p->replace = false;
		for (unsigned i = 0; i < p->n_images; ++i) {
			if (prog->builtin(p->images[i])) {
				p->prompt = DRIVEPANEL_PROMPT_REPLACE;
				return DRIVEPANEL_REDRAW;
			}
		}
		return DRIVEPANEL_INSTALL;
	}
	return DRIVEPANEL_REDRAW;
}

static drivepanel_action_t disks_cursor_key(drivepanel_t *p, panel_key_t key) {
	unsigned last = p->n_images ? p->n_images - 1 : 0;
	switch (key) {
	case PANEL_KEY_UP:
		p->disk = p->disk ? p->disk - 1 : 0;
		break;
	case PANEL_KEY_DOWN:
		p->disk = p->disk < last ? p->disk + 1 : last;
		break;
	case PANEL_KEY_PAGE_UP:
		p->disk = p->disk > DRIVEPANEL_DISK_ROWS ? p->disk - DRIVEPANEL_DISK_ROWS : 0;
		break;
	case PANEL_KEY_PAGE_DOWN:
		p->disk = p->disk + DRIVEPANEL_DISK_ROWS < last ? p->disk + DRIVEPANEL_DISK_ROWS : last;
		break;
	case PANEL_KEY_HOME:
		p->disk = 0;
		break;
	case PANEL_KEY_END:
		p->disk = last;
		break;
	case PANEL_KEY_DELETE:
		start_disk_prompt(p, DRIVEPANEL_PROMPT_DELETE);
		break;
	default:
		return DRIVEPANEL_NONE;
	}
	show_disk(p);
	return DRIVEPANEL_REDRAW;
}

static void step_set(drivepanel_t *p, int dir);

static bool chosen_elsewhere(const drivepanel_t *p, unsigned drive, int image) {
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (d != drive && p->choice[d] == image) {
			return true;
		}
	}
	return false;
}

// The next image (or none) for the selected drive, skipping those chosen
// for another drive and those it does not take.
static void step(drivepanel_t *p, int dir) {
	int n = (int)p->n_images + 1; // index + 1: 0 is none
	int at = p->choice[p->drive] + 1;
	for (int tries = 0; tries < n; ++tries) {
		at = (at + dir + n) % n;
		if (at == 0 || (fits(p, p->drive, at - 1) && !chosen_elsewhere(p, p->drive, at - 1))) {
			break;
		}
	}
	p->choice[p->drive] = at - 1;
	match_set(p);
}

void drivepanel_step_drive(drivepanel_t *p, unsigned drive, int dir) {
	if (drive < DRIVES) {
		p->drive = drive;
		step(p, dir);
	}
}

void drivepanel_step_set(drivepanel_t *p, int dir) {
	step_set(p, dir);
}

// The next set's images for the drives.
static void step_set(drivepanel_t *p, int dir) {
	if (p->n_sets == 0) {
		p->message = "No sets on the card yet: S saves these drives as one";
		return;
	}
	int n = (int)p->n_sets;
	int at = p->set < 0 ? (dir > 0 ? 0 : n - 1) : (p->set + dir + n) % n;
	for (unsigned d = 0; d < DRIVES; ++d) {
		p->choice[d] = p->set_choice[at][d];
	}
	p->set = at;
	if (p->set_missing[at]) {
		snprintf(p->message_buf, sizeof p->message_buf, "%u of %s's disks %s not on the card", p->set_missing[at],
			p->sets[at], p->set_missing[at] == 1 ? "is" : "are");
		p->message = p->message_buf;
	} else if (p->set_misfits[at]) {
		snprintf(p->message_buf, sizeof p->message_buf, "%u of %s's disks %s for another kind of drive",
			p->set_misfits[at], p->sets[at], p->set_misfits[at] == 1 ? "is" : "are");
		p->message = p->message_buf;
	}
}

static void start_remove(drivepanel_t *p) {
	if (p->set < 0) {
		p->message = "These drives are not a set: pick one on the Set row to remove it";
		return;
	}
	p->prompt = DRIVEPANEL_PROMPT_REMOVE;
}

static drivepanel_action_t cursor_key(drivepanel_t *p, panel_key_t key) {
	switch (key) {
	case PANEL_KEY_UP: // the Set row, then the drives, round
		if (p->on_set) {
			p->on_set = false;
			p->drive = drives_count() - 1;
		} else if (p->drive == 0) {
			p->on_set = true;
		} else {
			--p->drive;
		}
		return DRIVEPANEL_REDRAW;
	case PANEL_KEY_DOWN:
		if (p->on_set) {
			p->on_set = false;
			p->drive = 0;
		} else if (p->drive + 1 >= drives_count()) {
			p->on_set = true;
		} else {
			++p->drive;
		}
		return DRIVEPANEL_REDRAW;
	case PANEL_KEY_RIGHT:
	case PANEL_KEY_LEFT:
		if (p->on_set) {
			step_set(p, key == PANEL_KEY_RIGHT ? 1 : -1);
		} else {
			step(p, key == PANEL_KEY_RIGHT ? 1 : -1);
		}
		return DRIVEPANEL_REDRAW;
	case PANEL_KEY_DELETE:
		start_remove(p);
		return DRIVEPANEL_REDRAW;
	default:
		return DRIVEPANEL_NONE;
	}
}

// The new disk's format: the next or previous in the table, round.
static void step_format(drivepanel_t *p, int dir) {
	int n = 1;
	while (drives_geometry((drives_format_t)(n + 1))) {
		++n;
	}
	p->new_format = (drives_format_t)((p->new_format - 1 + dir + n) % n + 1);
}

// A key while a prompt is up; Escape is handled by the caller.
static drivepanel_action_t prompt_key(drivepanel_t *p, uint8_t c) {
	if (p->prompt == DRIVEPANEL_PROMPT_REMOVE) {
		p->prompt = DRIVEPANEL_PROMPT_NONE;
		return c == 'y' || c == 'Y' ? DRIVEPANEL_REMOVE_SET : DRIVEPANEL_REDRAW;
	}
	if (p->prompt == DRIVEPANEL_PROMPT_DELETE) {
		p->prompt = DRIVEPANEL_PROMPT_NONE;
		return c == 'y' || c == 'Y' ? DRIVEPANEL_DELETE_DISK : DRIVEPANEL_REDRAW;
	}
	if (p->prompt == DRIVEPANEL_PROMPT_REPLACE) {
		p->prompt = DRIVEPANEL_PROMPT_NONE;
		p->replace = c == 'y' || c == 'Y';
		return p->replace || c == 'n' || c == 'N' ? DRIVEPANEL_INSTALL : DRIVEPANEL_REDRAW;
	}
	if (p->prompt == DRIVEPANEL_PROMPT_CARD && panel_is_enter(c)) {
		p->prompt = DRIVEPANEL_PROMPT_NONE;
		if (strcmp(p->name, "FORMAT") == 0) {
			return DRIVEPANEL_FORMAT;
		}
		p->message = "Not formatted";
		return DRIVEPANEL_REDRAW;
	}
	if (p->prompt == DRIVEPANEL_PROMPT_FORMAT) {
		if (panel_is_enter(c)) {
			p->prompt = DRIVEPANEL_PROMPT_NONE;
			return DRIVEPANEL_CREATE_DISK;
		}
		if (c == ' ') {
			step_format(p, 1);
		}
		return DRIVEPANEL_REDRAW;
	}
	if (panel_is_enter(c) && (p->prompt == DRIVEPANEL_PROMPT_RENAME || p->prompt == DRIVEPANEL_PROMPT_NEW)) {
		if (!drives_set_name_ok(p->name)) { // the same rule as images' names (drives_normalize)
			p->message = "A disk's name is 1-8 letters and digits";
			return DRIVEPANEL_REDRAW;
		}
		if (p->prompt == DRIVEPANEL_PROMPT_NEW) {
			p->prompt = DRIVEPANEL_PROMPT_FORMAT;
			p->new_format = 1;
			return DRIVEPANEL_REDRAW;
		}
		p->prompt = DRIVEPANEL_PROMPT_NONE;
		return strcmp(p->name, p->images[p->disk]) == 0 ? DRIVEPANEL_REDRAW : DRIVEPANEL_RENAME_DISK;
	}
	if (panel_is_enter(c)) {
		if (!drives_set_name_ok(p->name)) {
			p->message = "A set's name is 1-8 letters and digits";
			return DRIVEPANEL_REDRAW;
		}
		p->prompt = DRIVEPANEL_PROMPT_NONE;
		return DRIVEPANEL_SAVE_SET;
	}
	panel_text_key(p->name, DRIVES_NAME_MAX, (uint8_t)toupper(c), isalnum(c));
	return DRIVEPANEL_REDRAW;
}

// Escape: closes a prompt, else the panel.
static drivepanel_action_t escape(drivepanel_t *p) {
	if (p->prompt == DRIVEPANEL_PROMPT_NONE) {
		return DRIVEPANEL_CANCEL;
	}
	p->prompt = DRIVEPANEL_PROMPT_NONE;
	return DRIVEPANEL_REDRAW;
}

drivepanel_action_t drivepanel_input(drivepanel_t *p, uint8_t c, uint32_t now_ms) {
	bool had_message = p->message != NULL;
	p->message = NULL;
	drivepanel_action_t action = DRIVEPANEL_NONE;
	panel_key_t key = panel_keys_input(&p->keys, c, now_ms);
	if (key == PANEL_KEY_ESCAPE) {
		return escape(p);
	}
	if (p->prompt == DRIVEPANEL_PROMPT_FORMAT && (key == PANEL_KEY_LEFT || key == PANEL_KEY_RIGHT)) {
		step_format(p, key == PANEL_KEY_RIGHT ? 1 : -1);
		return DRIVEPANEL_REDRAW;
	}
	if (key != PANEL_KEY_BYTE) {
		action = p->prompt      ? DRIVEPANEL_NONE
			: p->disks_page ? disks_cursor_key(p, key)
			: cursor_key(p, key);
	} else if (p->prompt) {
		action = prompt_key(p, c);
	} else if (c == '\t') {
		p->disks_page = !p->disks_page;
		show_disk(p);
		action = DRIVEPANEL_REDRAW;
	} else if ((c == 'c' || c == 'C') && p->program->look_again) {
		return DRIVEPANEL_LOOK_AGAIN;
	} else if (p->disks_page) {
		if (c == 'r' || c == 'R' || c == 'd' || c == 'D') {
			start_disk_prompt(p, c == 'r' || c == 'R' ? DRIVEPANEL_PROMPT_RENAME : DRIVEPANEL_PROMPT_DELETE);
			action = DRIVEPANEL_REDRAW;
		} else if ((c == 'w' || c == 'W') && drives_can_protect() && p->n_images) {
			action = DRIVEPANEL_PROTECT_DISK;
		} else if (c == 'n' || c == 'N' || ((c == 'i' || c == 'I') && p->program->builtin) ||
			((c == 'f' || c == 'F') && p->program->card)) {
			action = start_card_job(p, (uint8_t)toupper(c));
		}
	} else if (c == ' ') {
		if (p->on_set) {
			step_set(p, 1);
		} else {
			step(p, 1);
		}
		action = DRIVEPANEL_REDRAW;
	} else if (c == 's' || c == 'S') {
		p->prompt = DRIVEPANEL_PROMPT_NAME;
		strcpy(p->name, p->set >= 0 ? p->sets[p->set] : "");
		action = DRIVEPANEL_REDRAW;
	} else if (c == 'r' || c == 'R') {
		start_remove(p);
		action = DRIVEPANEL_REDRAW;
	} else if (panel_is_enter(c)) {
		return DRIVEPANEL_APPLY;
	}
	return action == DRIVEPANEL_NONE && had_message ? DRIVEPANEL_REDRAW : action;
}

drivepanel_action_t drivepanel_tick(drivepanel_t *p, uint32_t now_ms) {
	return panel_keys_tick(&p->keys, now_ms) ? escape(p) : DRIVEPANEL_NONE;
}

unsigned drivepanel_apply(drivepanel_t *p, bool *failed) {
	unsigned changed = 0;
	*failed = false;
	p->restart = false;
	drives_flush();
	// Unmount first: an image may move from one drive to another.
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (p->choice[d] != p->mounted[d]) {
			drives_unmount(d);
		}
	}
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (p->choice[d] == p->mounted[d]) {
			continue;
		}
		++changed;
		p->restart |= drives_slot(d) && drives_slot(d)->fixed;
		if (p->choice[d] >= 0 && drives_mount(d, p->images[p->choice[d]]) != DRIVES_OK) {
			*failed = true;
		}
	}
	if (changed) {
		drives_save_config();
	}
	return changed;
}

void drivepanel_save_set(drivepanel_t *p) {
	char images[DRIVES][DRIVES_NAME_MAX + 1];
	for (unsigned d = 0; d < DRIVES; ++d) {
		strcpy(images[d], p->choice[d] >= 0 ? p->images[p->choice[d]] : "");
	}
	bool replaced = false;
	for (unsigned i = 0; i < p->n_sets; ++i) {
		replaced |= strcmp(p->sets[i], p->name) == 0;
	}
	if (!replaced && p->n_sets == DRIVES_SETS_MAX) {
		snprintf(p->message_buf, sizeof p->message_buf, "No room: %u sets at most (R removes one)",
			DRIVES_SETS_MAX);
	} else if (!drives_set_write(p->name, images)) {
		snprintf(p->message_buf, sizeof p->message_buf, "Set %s could not be saved", p->name);
	} else {
		snprintf(p->message_buf, sizeof p->message_buf, "Saved set %s%s", p->name, replaced ? " (replaced)" : "");
		read_sets(p);
	}
	p->message = p->message_buf;
}

void drivepanel_remove_set(drivepanel_t *p) {
	if (p->set < 0) {
		return;
	}
	char name[DRIVES_NAME_MAX + 1];
	strcpy(name, p->sets[p->set]);
	snprintf(p->message_buf, sizeof p->message_buf,
		drives_set_remove(name) ? "Removed set %s" : "Set %s could not be removed", name);
	p->message = p->message_buf;
	read_sets(p);
}

static const char *disk_error(drives_result_t r) {
	switch (r) {
	case DRIVES_NOT_FOUND:
		return "is not on the card";
	case DRIVES_EXISTS:
		return "is taken";
	case DRIVES_RESERVED:
		return "is the RAM disk's";
	default:
		return "could not be changed (card error)";
	}
}

void drivepanel_rename_disk(drivepanel_t *p) {
	if (p->disk >= p->n_images) {
		return;
	}
	char from[DRIVES_NAME_MAX + 1], to[DRIVES_NAME_MAX + 1];
	strcpy(from, p->images[p->disk]);
	strcpy(to, p->name);
	drives_flush();
	drives_result_t r = drives_rename(from, to);
	if (r == DRIVES_OK) {
		snprintf(p->message_buf, sizeof p->message_buf, "Renamed %s to %s", from, to);
	} else {
		snprintf(p->message_buf, sizeof p->message_buf, "Not renamed: %s %s", r == DRIVES_EXISTS ? to : from,
			disk_error(r));
	}
	p->message = p->message_buf;
	relist(p, r == DRIVES_OK ? from : NULL, to, r == DRIVES_OK ? to : from);
}

void drivepanel_delete_disk(drivepanel_t *p) {
	if (p->disk >= p->n_images) {
		return;
	}
	char name[DRIVES_NAME_MAX + 1];
	strcpy(name, p->images[p->disk]);
	drives_flush();
	drives_result_t r = drives_remove(name);
	if (r == DRIVES_OK) {
		snprintf(p->message_buf, sizeof p->message_buf, "Deleted %s", name);
	} else {
		snprintf(p->message_buf, sizeof p->message_buf, "Not deleted: %s %s", name, disk_error(r));
	}
	p->message = p->message_buf;
	relist(p, NULL, NULL, NULL);
}

void drivepanel_protect_disk(drivepanel_t *p) {
	if (p->disk >= p->n_images) {
		return;
	}
	char name[DRIVES_NAME_MAX + 1];
	strcpy(name, p->images[p->disk]);
	const bool on = !(p->formats[p->disk] & DRIVES_DMK_PROTECTED);
	drives_flush();
	const bool ok = drives_protect(name, on) == DRIVES_OK;
	snprintf(p->message_buf, sizeof p->message_buf, ok && on ? "%s is write protected" : ok ? "%s can be written to"
		: "%s could not be changed", name);
	p->message = p->message_buf;
	relist(p, NULL, NULL, name);
}

typedef struct {
	drivepanel_t *p;
	const drivepanel_progress_t *progress;
	const char *name; // what is being written, and how much of it
	unsigned percent;
} write_t;

static void write_step(void *ctx, const char *name, uint32_t done, uint32_t total) {
	write_t *c = ctx;
	unsigned percent = (unsigned)((uint64_t)done * 100 / total);
	if (c->progress->busy) {
		c->progress->busy();
	}
	if (percent != c->percent || name != c->name) {
		c->percent = percent;
		c->name = name;
		snprintf(c->p->message_buf, sizeof c->p->message_buf, "Writing %s: %u%%", name, percent);
		if (c->progress->show) {
			c->progress->show(c->p);
		}
	}
}

static void create_progress(void *ctx, uint32_t done, uint32_t total) {
	write_t *c = ctx;
	write_step(c, c->name, done, total);
}

void drivepanel_create_disk(drivepanel_t *p, const drivepanel_progress_t *progress) {
	const drives_geometry_t *g = drives_geometry(p->new_format);
	uint8_t *buf = g ? scratch_acquire() : NULL;
	p->message = p->message_buf;
	if (!buf) {
		snprintf(p->message_buf, sizeof p->message_buf, "Not made: busy");
		return;
	}
	char name[DRIVES_NAME_MAX + 1];
	strcpy(name, p->name);
	write_t c = {p, progress, name, 101};
	drives_result_t r = drives_create(name, p->new_format, buf, SCRATCH_SIZE, create_progress, &c);
	scratch_release(buf);
	if (r == DRIVES_OK) {
		snprintf(p->message_buf, sizeof p->message_buf, "Made %s, %s%s", name, drives_can_protect() ? "a blank disk of " : "a blank ", g->name);
	} else {
		snprintf(p->message_buf, sizeof p->message_buf, "Not made: %s %s", name,
			r == DRIVES_EXISTS ? "is taken" : "could not be written (card full?)");
	}
	relist(p, NULL, NULL, name);
}

// The panel again, after a job that mounts and unmounts drives itself.
static void reopen(drivepanel_t *p) {
	bool restart = p->restart;
	drivepanel_open(p, p->program);
	p->disks_page = true;
	p->restart = restart;
	p->message = p->message_buf;
}

void drivepanel_install(drivepanel_t *p, const drivepanel_progress_t *progress) {
	uint8_t *buf = scratch_acquire();
	p->message = p->message_buf;
	if (!buf) {
		snprintf(p->message_buf, sizeof p->message_buf, "Not installed: busy");
		return;
	}
	write_t c = {p, progress, NULL, 101};
	drives_installed_t r = p->program->install(p->replace, buf, write_step, &c);
	scratch_release(buf);
	p->restart |= p->replace;
	reopen(p);
	if (r.failed) {
		snprintf(p->message_buf, sizeof p->message_buf, "%u written, %u could not be (card full?)", r.written, r.failed);
	} else {
		snprintf(p->message_buf, sizeof p->message_buf, "Installed: %u disk%s written, %u already there", r.written,
			r.written == 1 ? "" : "s", r.kept);
	}
}

// A format's progress, as a blank disk's, in its own words.
static void format_step(void *ctx, uint32_t done, uint32_t total) {
	write_t *c = ctx;
	unsigned percent = (unsigned)((uint64_t)done * 100 / total);
	if (c->progress->busy) {
		c->progress->busy();
	}
	if (percent != c->percent) {
		c->percent = percent;
		snprintf(c->p->message_buf, sizeof c->p->message_buf, "Formatting %s: %u%%", c->name, percent);
		if (c->progress->show) {
			c->progress->show(c->p);
		}
	}
}

void drivepanel_format(drivepanel_t *p, const drivepanel_progress_t *progress) {
	uint8_t *buf = scratch_acquire();
	p->message = p->message_buf;
	if (!buf) {
		snprintf(p->message_buf, sizeof p->message_buf, "Not formatted: busy");
		return;
	}
	write_t c = {p, progress, "the card", 101};
	bool ok = p->program->format(buf, format_step, &c);
	scratch_release(buf);
	p->restart = true;
	reopen(p);
	snprintf(p->message_buf, sizeof p->message_buf, "%s", !ok ? "The card could not be formatted"
		: p->program->builtin ? "Formatted: the built-in disks can be installed now" : "Formatted");
}

void drivepanel_drives_text(char *text, size_t n) {
	size_t len = 0;
	snprintf(text, n, "none mounted");
	for (unsigned d = 0; d < drives_count() && len < n; ++d) {
		if (drives_name(d)) {
			len += (size_t)snprintf(text + len, n - len, "%s%s: %s", len ? ", " : "", drives_slot(d)->label, drives_name(d));
		}
	}
}

static bool fixed_mounted(void) {
	for (unsigned d = 0; d < drives_count(); ++d) {
		if (drives_slot(d)->fixed && drives_name(d)) {
			return true;
		}
	}
	return false;
}

void drivepanel_look_again(drivepanel_t *p) {
	char found[sizeof p->message_buf];
	const bool disks_page = p->disks_page;
	p->restart |= p->program->look_restarts || fixed_mounted();
	p->program->look_again(found, sizeof found);
	p->restart |= fixed_mounted();
	reopen(p);
	p->disks_page = disks_page;
	strcpy(p->message_buf, found);
}

bool drivepanel_run(drivepanel_t *p, drivepanel_action_t work, const drivepanel_progress_t *progress) {
	switch (work) {
	case DRIVEPANEL_APPLY: {
		bool failed;
		unsigned changed = drivepanel_apply(p, &failed);
		bool restart = p->restart;
		drivepanel_open(p, p->program); // as now mounted
		p->disks_page = false;
		p->restart = restart;
		p->message = failed ? "A disk could not be mounted (not a disk image?)"
			: !changed ? "No changes"
			: p->program->applied ? p->program->applied
			: "Done";
		return changed > 0;
	}
	case DRIVEPANEL_SAVE_SET:
		drivepanel_save_set(p);
		return false;
	case DRIVEPANEL_REMOVE_SET:
		drivepanel_remove_set(p);
		return false;
	case DRIVEPANEL_RENAME_DISK:
		drivepanel_rename_disk(p);
		return true; // mounted ones too, perhaps
	case DRIVEPANEL_DELETE_DISK:
		drivepanel_delete_disk(p);
		return true;
	case DRIVEPANEL_PROTECT_DISK:
		drivepanel_protect_disk(p);
		return true;
	case DRIVEPANEL_CREATE_DISK:
		drivepanel_create_disk(p, progress);
		return true;
	case DRIVEPANEL_INSTALL:
		drivepanel_install(p, progress);
		return true;
	case DRIVEPANEL_FORMAT:
		drivepanel_format(p, progress);
		return true;
	case DRIVEPANEL_LOOK_AGAIN:
		drivepanel_look_again(p);
		return true;
	default:
		return false;
	}
}

// One row: the marker and label, the choice in reverse, then info.
static void draw_row(screen_t *s, unsigned row, const char *label, bool selected, const char *choice,
	const char *info, uint8_t fg, uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	panel_draw_name(s, row, label, selected, fg, bg);
	snprintf(text, sizeof text, "< %-8s >", choice);
	screen_puts(s, name_col(), row, text, bg, fg);
	snprintf(text, sizeof text, " %s", info);
	screen_puts(s, name_col() + 12, row, text, fg, bg);
}

// The row above a prompt, over a list row: cleared as far as those go.
static void draw_above(screen_t *s, unsigned row, const char *text, uint8_t fg, uint8_t bg) {
	char line[SCREEN_MAX_COLS + 1];
	snprintf(line, sizeof line, "%-73s", text);
	screen_puts(s, PANEL_LEFT + 3, row, line, fg, bg);
}

// The Disks page: a heading, then a window of the list.
static void draw_disks(const drivepanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg) {
	char text[SCREEN_MAX_COLS + 1];
	const char *problem = card_problem(p);
	if (problem || card_empty(p)) {
		snprintf(text, sizeof text, "   %s", problem ? problem : p->program->no_disks);
	} else {
		snprintf(text, sizeof text, "   %u disk%s in %s%s", p->n_images, p->n_images == 1 ? "" : "s", drives_dir(),
			p->n_images > DRIVEPANEL_DISK_ROWS ? " (Up/Down, Page Up/Down scroll)" : "");
	}
	screen_puts(s, PANEL_LEFT, top + 1, text, fg, bg);
	unsigned width = 19; // the formats' column
	for (unsigned i = 0; i < p->n_images; ++i) {
		drives_format_text(p->formats[i], text);
		width = strlen(text) > width ? (unsigned)strlen(text) : width;
	}
	// ^ and v beside the first and last rows: more above or below.
	for (unsigned r = 0; r < DRIVEPANEL_DISK_ROWS && p->disk_top + r < p->n_images; ++r) {
		unsigned i = p->disk_top + r;
		const char *name = p->images[i];
		char where[MOUNTED_ON_MAX], format[DRIVES_TEXT_MAX + 10], info[SCREEN_MAX_COLS + 1];
		mounted_on(name, where);
		drives_format_text(p->formats[i], format);
		strcat(format, strcmp(name, DRIVES_RAMDISK) == 0 ? " in PSRAM" : "");
		snprintf(info, sizeof info, "%-*s %s%s", (int)width, format, where[0] ? "mounted " : "", where);
		bool more = (r == 0 && p->disk_top > 0) || (r == DRIVEPANEL_DISK_ROWS - 1 && i + 1 < p->n_images);
		char label[3] = {more ? (r == 0 ? '^' : 'v') : ' ', ' ', '\0'};
		draw_row(s, top + 2 + r, label, i == p->disk, name, info, fg, bg);
	}
}

void drivepanel_draw(const drivepanel_t *p, screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	if (p->disks_page) {
		screen_frame(s, top, DRIVEPANEL_ROWS, p->program->disks_title, fg, bg, border);
		draw_disks(p, s, top, fg, bg);
		unsigned msg_row = top + DRIVEPANEL_ROWS - 4;
		char text[SCREEN_MAX_COLS + 1];
		if (p->prompt && p->message) { // why the typed name was refused
			draw_above(s, msg_row - 1, p->message, fg, bg);
		}
		if (p->prompt == DRIVEPANEL_PROMPT_RENAME) {
			snprintf(text, sizeof text, "Rename %s to: %s_  (Return renames, Esc cancels)", p->images[p->disk],
				p->name);
			screen_puts(s, PANEL_LEFT + 3, msg_row, text, fg, bg);
		} else if (p->prompt == DRIVEPANEL_PROMPT_NEW) {
			snprintf(text, sizeof text, "Name of the new disk: %s_  (Return goes on, Esc cancels)", p->name);
			screen_puts(s, PANEL_LEFT + 3, msg_row, text, fg, bg);
		} else if (p->prompt == DRIVEPANEL_PROMPT_FORMAT) {
			snprintf(text, sizeof text, "%s: < %s >  (Left/Right format, Return makes it, Esc cancels)", p->name,
				drives_geometry(p->new_format)->name);
			screen_puts(s, PANEL_LEFT + 3, msg_row, text, fg, bg);
		} else if (p->prompt == DRIVEPANEL_PROMPT_DELETE) {
			char where[MOUNTED_ON_MAX];
			mounted_on(p->images[p->disk], where);
			snprintf(text, sizeof text, "Delete %s%s%s and all on it? (Y/N)", p->images[p->disk],
				where[0] ? ", mounted " : "", where);
			screen_puts(s, PANEL_LEFT + 3, msg_row, text, fg, bg);
		} else if (p->prompt == DRIVEPANEL_PROMPT_REPLACE) {
			draw_above(s, msg_row - 1, "Replace the built-in disks on the card, losing changes to them?", fg, bg);
			screen_puts(s, PANEL_LEFT + 3, msg_row, "Y replaces them, N only adds those missing, Esc cancels", fg, bg);
		} else if (p->prompt == DRIVEPANEL_PROMPT_CARD) {
			char card[48];
			if (!p->program->card(card, sizeof card)) {
				strcpy(card, "none");
			}
			snprintf(text, sizeof text, "Format the card (%s)?", card);
			draw_above(s, msg_row - 1, text, fg, bg);
			snprintf(text, sizeof text, "All on it is lost. Type FORMAT and Return: %s_  (Esc cancels)", p->name);
			screen_puts(s, PANEL_LEFT + 3, msg_row, text, fg, bg);
		}
		const bool protect = drives_can_protect();
		snprintf(text, sizeof text, "N new disk%s%s%s%s", protect ? "   W protect" : "",
			!p->program->builtin ? "" : protect ? "   I built-in disks" : "   I install the built-in disks",
			p->program->card ? "   F format card" : "", p->program->look_again ? "   C check the card" : "");
		panel_foot_draw(s, top, DRIVEPANEL_ROWS, p->prompt ? NULL : p->message,
			"Up/Down/PgUp/PgDn disk   R rename   D/Delete delete   Tab drives   Esc back", text, fg, bg);
		return;
	}
	screen_frame(s, top, DRIVEPANEL_ROWS, p->program->drives_title, fg, bg, border);
	draw_row(s, top + 1, "Set", p->on_set, p->set >= 0 ? p->sets[p->set] : "-",
		p->n_sets == 0 ? "no sets on the card yet"
		: p->set < 0  ? "the drives below are no set"
		: "",
		fg, bg);
	for (unsigned d = 0; d < drives_count(); ++d) {
		const drives_slot_t *slot = drives_slot(d);
		char label[DRIVES_LABEL_MAX + 2];
		snprintf(label, sizeof label, "%s:", slot->label);
		char info[SCREEN_MAX_COLS + 1];
		int c = p->choice[d];
		char format[DRIVES_TEXT_MAX] = "";
		const char *where = "";
		if (c >= 0) {
			drives_format_text(p->formats[c], format);
			if (strcmp(p->images[c], DRIVES_RAMDISK) == 0) {
				where = " in PSRAM, lost at power-off";
			}
		}
		snprintf(info, sizeof info, "%s%s%s", format, where, c == p->mounted[d] ? ""
			: slot->fixed ? "  (changed: restarts the machine)" : "  (changed)");
		draw_row(s, top + 2 + d, label, !p->on_set && d == p->drive, c >= 0 ? p->images[c] : "none", info, fg, bg);
	}
	unsigned msg_row = top + DRIVEPANEL_ROWS - 4;
	char text[SCREEN_MAX_COLS + 1];
	if (p->prompt && p->message) { // why the typed name was refused
		draw_above(s, msg_row - 1, p->message, fg, bg);
	}
	if (p->prompt == DRIVEPANEL_PROMPT_NAME) {
		snprintf(text, sizeof text, "Save these drives as set: %s_  (Return saves, Esc cancels)", p->name);
		screen_puts(s, PANEL_LEFT + 3, msg_row, text, fg, bg);
	} else if (p->prompt == DRIVEPANEL_PROMPT_REMOVE) {
		snprintf(text, sizeof text, "Remove set %s from the card? (Y/N)", p->sets[p->set]);
		screen_puts(s, PANEL_LEFT + 3, msg_row, text, fg, bg);
	}
	snprintf(text, sizeof text, "S save as a set   R/Delete remove the set   Tab disks%s",
		p->program->look_again ? "   C check the card" : "");
	panel_foot_draw(s, top, DRIVEPANEL_ROWS, p->prompt ? NULL : p->message,
		"Up/Down row   Left/Right/Space disk or set   Return mount   Esc back", text, fg, bg);
}
