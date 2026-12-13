// The machines the harness can run (harness.h): one entry each, saying what
// its program's main.c does on a board.
#include "harness.h"

#include "demobox.h"
#include "gfx.h"
#include "model4.h"
#include "trs80.h"
#include "trs80_picture.h"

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

// The TRS-80 (apps/trs80), its ROM the user's own or the test's
// (trs80_rom.py).
static void trs80_switch_on(uint64_t (*clock_us)(void)) {
	static uint8_t ram[128 * 1024];
	model4_start(clock_us, ram, sizeof ram / 1024);
}

static void trs80_guest(video_guest_t *guest, unsigned w, unsigned h, unsigned bottom) {
	*guest = (video_guest_t){.frame = trs80_picture_frame, .line = gfx_cells_line,
		.ctx = trs80_picture_init(w, h, bottom)};
}

static void trs80_pass(uint32_t max_us) {
	trs80_run(max_us);
	trs80_picture_update();
}

static const harness_machine_t trs80 = {
	.name = "trs80",
	.machine = &model4_machine,
	.disks = &model4_disks,
	.files = TRS80_ROMS,
	.start = trs80_switch_on,
	.video = trs80_guest,
	.status = trs80_picture_status,
	.run = trs80_pass,
	.key = trs80_key,
	.character = trs80_picture_char,
	.cols = 80,
	.rows = 24,
};

const harness_machine_t *const harness_machines[] = {&demobox, &trs80, NULL};
