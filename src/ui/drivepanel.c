#include "drivepanel.h"

#include <stdio.h>
#include <string.h>

#include "scratch.h"

static void read_images(drivepanel_t *p) {
	p->n_images = drives_list(p->images, DRIVES_LIST_MAX);
	for (unsigned i = 0; i < p->n_images; ++i) {
		p->formats[i] = drives_image_look(p->images[i], &p->sizes[i]);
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

void drivepanel_open(drivepanel_t *p, const drivepanel_program_t *program) {
	memset(p, 0, sizeof *p);
	p->program = program;
	read_images(p);
	for (unsigned d = 0; d < DRIVES; ++d) {
		p->choice[d] = p->mounted[d] = index_of(p, drives_name(d));
	}
	read_sets(p);
}

// ---- the disks (bd 5rq) ----

// Keep the selected disk in the list.
static void keep_disk(drivepanel_t *p) {
	if (p->disk >= p->n_images) {
		p->disk = p->n_images ? p->n_images - 1 : 0;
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
	keep_disk(p);
}

static bool chosen_elsewhere(const drivepanel_t *p, unsigned drive, int image) {
	for (unsigned d = 0; d < DRIVES; ++d) {
		if (d != drive && p->choice[d] == image) {
			return true;
		}
	}
	return false;
}

// The next image (or none) for drive, skipping those chosen for another
// drive and those it does not take.
void drivepanel_step_drive(drivepanel_t *p, unsigned drive, int dir) {
	if (drive >= DRIVES) {
		return;
	}
	int n = (int)p->n_images + 1; // index + 1: 0 is none
	int at = p->choice[drive] + 1;
	for (int tries = 0; tries < n; ++tries) {
		at = (at + dir + n) % n;
		if (at == 0 || (fits(p, drive, at - 1) && !chosen_elsewhere(p, drive, at - 1))) {
			break;
		}
	}
	p->choice[drive] = at - 1;
	match_set(p);
}

// The next set's images for the drives.
void drivepanel_step_set(drivepanel_t *p, int dir) {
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

unsigned drivepanel_apply(drivepanel_t *p, bool *failed) {
	unsigned changed = 0;
	*failed = false;
	p->restart = false;
	drives_flush();
	bool restarts[DRIVES]; // asked while the old images are there
	for (unsigned d = 0; d < DRIVES; ++d) {
		restarts[d] = drives_restarts(d, p->choice[d] >= 0 ? p->formats[p->choice[d]] : DRIVES_NONE);
	}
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
		p->restart |= restarts[d];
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
	bool restart = false;
	for (unsigned d = 0; d < DRIVES; ++d) {
		restart |= p->mounted[d] == (int)p->disk && drives_restarts(d, DRIVES_NONE);
	}
	drives_result_t r = drives_remove(name);
	p->restart |= restart && r == DRIVES_OK;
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
	const bool on = !(p->formats[p->disk] & DRIVES_PROTECTED);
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
		snprintf(p->message_buf, sizeof p->message_buf, "Made %s, %s%s", name, drives_can_protect() && !g->hdv ? "a blank disk of " : "a blank ", g->name);
	} else {
		snprintf(p->message_buf, sizeof p->message_buf, "Not made: %s %s", name,
			r == DRIVES_EXISTS ? "is taken" : "could not be written (card full?)");
	}
	relist(p, NULL, NULL, name);
}

// The panel again, after a job that mounts and unmounts drives itself.
static void reopen(drivepanel_t *p) {
	bool restart = p->restart, other_roms = p->other_roms;
	drivepanel_open(p, p->program);
	p->restart = restart;
	p->other_roms = other_roms;
	p->message = p->message_buf;
}

bool drivepanel_has_builtin(const drivepanel_t *p) {
	for (unsigned i = 0; p->program->builtin && i < p->n_images; ++i) {
		if (p->program->builtin(p->images[i])) {
			return true;
		}
	}
	return false;
}

void drivepanel_install(drivepanel_t *p, const drivepanel_progress_t *progress) {
	uint8_t *buf = scratch_acquire();
	p->message = p->message_buf;
	if (!buf) {
		snprintf(p->message_buf, sizeof p->message_buf, "Not installed: busy");
		return;
	}
	write_t c = {p, progress, NULL, 101};
	drives_installed_t r = p->program->install(buf, write_step, &c);
	scratch_release(buf);
	p->restart |= drivepanel_has_builtin(p); // the machine may be using one that was replaced
	p->other_roms |= r.roms > 0;
	reopen(p);
	if (r.failed) {
		snprintf(p->message_buf, sizeof p->message_buf, "%u written, %u could not be (card full?)", r.written + r.roms,
			r.failed);
	} else if (r.roms) {
		snprintf(p->message_buf, sizeof p->message_buf, "Installed: %u disk%s and %u ROM%s written", r.written,
			r.written == 1 ? "" : "s", r.roms, r.roms == 1 ? "" : "s");
	} else {
		snprintf(p->message_buf, sizeof p->message_buf, "Installed: %u disk%s written", r.written,
			r.written == 1 ? "" : "s");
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
	p->restart |= p->program->look_restarts || fixed_mounted();
	p->program->look_again(found, sizeof found);
	p->restart |= fixed_mounted();
	reopen(p);
	strcpy(p->message_buf, found);
}

void drivepanel_run(drivepanel_t *p, drivepanel_action_t work, const drivepanel_progress_t *progress) {
	switch (work) {
	case DRIVEPANEL_RENAME_DISK:
		drivepanel_rename_disk(p);
		break;
	case DRIVEPANEL_DELETE_DISK:
		drivepanel_delete_disk(p);
		break;
	case DRIVEPANEL_PROTECT_DISK:
		drivepanel_protect_disk(p);
		break;
	case DRIVEPANEL_CREATE_DISK:
		drivepanel_create_disk(p, progress);
		break;
	case DRIVEPANEL_INSTALL:
		drivepanel_install(p, progress);
		break;
	case DRIVEPANEL_FORMAT:
		drivepanel_format(p, progress);
		break;
	case DRIVEPANEL_LOOK_AGAIN:
		drivepanel_look_again(p);
		break;
	}
}
