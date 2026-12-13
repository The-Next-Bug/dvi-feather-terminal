// The machines the harness can run (harness.h): one entry each, saying what
// its program's main.c does on a board.
#include "harness.h"

#include "demobox.h"
#include "gfx.h"

static void demobox_picture(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom) {
	*guest = (video_guest_t){.line = gfx_cells_line, .ctx = demobox_video(w, h, bottom)};
}

static const harness_machine_t demobox = {
	.name = "demobox",
	.machine = &demobox_machine,
	.disks = &demobox_disks,
	.files = DEMOBOX_ROMS,
	.start = demobox_start,
	.video = demobox_picture,
	.run = demobox_run,
	.key = demobox_key,
	.character = demobox_char,
	.cols = DEMOBOX_COLS,
	.rows = DEMOBOX_ROWS,
	.speaker = demobox_speaker,
};

const harness_machine_t *const harness_machines[] = {&demobox, NULL};
