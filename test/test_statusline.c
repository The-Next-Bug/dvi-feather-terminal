// The status line (src/ui/statusline.h): the fields and their separators, the
// drives and the stick lit by accesses and dark again, the clock's room, the
// program's lights, and only changed cells drawn.

#include <stdio.h>
#include <string.h>

#include "diskio_ram.h"
#include "drives.h"
#include "ff.h"
#include "palette.h"
#include "statusline.h"
#include "test.h"

#define ROW (SCREEN_ROWS - 1)

static const drives_geometry_t geometry[] = {DRIVES_GEOMETRY("360 KB floppy", "360", 40, 2, 9, 512, 1, true)};
static const drives_slot_t slots[] = {
	{"A", DRIVES_TAKES_ANY, .unit = 0}, {"B", DRIVES_TAKES_ANY, .unit = 1}, {"HD0", DRIVES_TAKES_ANY, .unit = 2}};
static const drives_config_t disks = {
	.dir = "/PC", .ext = "IMG", .drives = 3, .formats = 1, .geometry = geometry, .slots = slots};

static screen_t screen = {.lines = SCREEN_LINES};
static FATFS fs;
static uint8_t buf[4096];
static const char *text, *clock_now;
static statusline_usb_t stick;
static uint32_t own;
static unsigned measured;
static bool away;

static void field_text(void) {
	statusline_put(text, false);
}

static void field_end(void) {
	statusline_put("end", own != 0);
}

static statusline_field_t *const *fields(void) {
	static statusline_field_t *const list[] = {statusline_drives, statusline_usb, field_text, field_end, NULL};
	return away ? NULL : list;
}

static void measure(uint32_t now) {
	(void)now;
	++measured;
}

static uint32_t lights(uint32_t now) {
	(void)now;
	return own;
}

static unsigned clock_text(char out[DATETIME_CLOCK_MAX + 1]) {
	strcpy(out, clock_now);
	return (unsigned)strlen(out);
}

static void usb(statusline_usb_t *out) {
	*out = stick;
	stick.activity = false;
}

static const statusline_config_t config = {.screen = &screen, .row = ROW, .between = " | ", .refresh_ms = 500,
	.fields = fields, .measure = measure, .lights = lights, .clock = clock_text, .usb = usb};

static void start(void) {
	text = "text";
	clock_now = "";
	stick = (statusline_usb_t){0};
	own = measured = 0;
	away = false;
	screen_init(&screen, 80, PALETTE_TEXT, PALETTE_BACKGROUND);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_init(64u * 1024 * 1024 / 512);
	const MKFS_PARM opt = {.fmt = FM_FAT32, .au_size = 512};
	CHECK_EQ(f_mkfs("", &opt, buf, sizeof buf), FR_OK);
	CHECK_EQ(f_mount(&fs, "", 1), FR_OK);
	drives_init(&disks);
	CHECK_EQ(drives_create("DOS", 1, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_create("DATA", 1, buf, sizeof buf, NULL, NULL), DRIVES_OK);
	CHECK_EQ(drives_mount(0, "DOS"), DRIVES_OK);
	CHECK_EQ(drives_mount(2, "DATA"), DRIVES_OK);
	drives_activity();
	statusline_init(&config);
	statusline_poll(0);
}

// The row, lit cells in brackets, the spaces at its end left out.
static const char *row(void) {
	static char out[3 * SCREEN_MAX_COLS];
	const screen_line_t *l = &screen.lines[screen.row_map[ROW]];
	size_t n = 0, end = 0;
	bool in = false;
	for (unsigned c = 0; c < screen.cols; ++c) {
		const bool lit = l->fg[c] == PALETTE_TEXT;
		CHECK_EQ(l->bg[c], lit ? PALETTE_BACKGROUND : PALETTE_TEXT);
		if (lit != in) {
			out[n++] = lit ? '[' : ']';
			in = lit;
		}
		out[n++] = (char)l->glyph[c];
		if (l->glyph[c] != ' ') {
			end = n;
		}
	}
	out[end] = '\0';
	return out;
}

#define SHOWS(want) CHECK(strcmp(row(), want) == 0 || (printf("%s\n", row()), false))

static void test_fields(void) {
	start();
	SHOWS(" A - HD0 | text | end");
	text = ""; // no text: no separator; at the next refresh
	statusline_poll(480);
	SHOWS(" A - HD0 | text | end");
	statusline_poll(500);
	SHOWS(" A - HD0 | end");
	stick.mounted = true;
	stick.waiting = 1;
	statusline_poll(1000);
	SHOWS(" A - HD0 | USB+1 | end");
	stick = (statusline_usb_t){.unusable = 1};
	statusline_poll(1500);
	SHOWS(" A - HD0 | usb? | end");
}

static void test_lights(void) {
	start();
	CHECK_EQ(drives_read_lba(2, 0, 1, buf), DRIVES_ST_OK);
	statusline_poll(20);
	SHOWS(" A - [HD0] | text | end");
	CHECK_EQ(measured, 1); // drawn between the refreshes, nothing measured again
	statusline_poll(20 + STATUSLINE_LIGHT_MS - 1);
	SHOWS(" A - [HD0] | text | end");
	statusline_poll(20 + STATUSLINE_LIGHT_MS + STATUSLINE_POLL_MS);
	SHOWS(" A - HD0 | text | end");
	CHECK_EQ(drives_write_lba(0, 0, 1, buf), DRIVES_ST_OK);
	stick.mounted = stick.activity = true;
	statusline_poll(300);
	SHOWS(" [A] - HD0 | [USB] | text | end");
	own = 1;
	statusline_poll(310);
	SHOWS(" [A] - HD0 | [USB] | text | [end");
}

// The clock at the right, a space each side; the fields stop before it.
static void test_clock(void) {
	start();
	clock_now = "12:34";
	statusline_poll(10);
	const char *r = row();
	CHECK_EQ(strlen(r), 79);
	CHECK(strcmp(r + 74, "12:34") == 0);
	text = "0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890";
	statusline_poll(500);
	r = row();
	CHECK_EQ(strlen(r), 79);
	CHECK(strcmp(r + 73, " 12:34") == 0 && r[72] != ' ');
}

// Nothing drawn when nothing changed or the row is another's; all of it once
// it was drawn over.
static void test_redraw(void) {
	start();
	screen.dirty = 0;
	statusline_poll(500);
	CHECK_EQ(measured, 2);
	CHECK_EQ(screen.dirty, 0);
	away = true;
	screen_puts(&screen, 0, ROW, "demo", PALETTE_TEXT, PALETTE_BACKGROUND);
	statusline_redraw();
	statusline_poll(600);
	CHECK_EQ(screen.lines[screen.row_map[ROW]].glyph[0], 'd');
	away = false;
	statusline_poll(610); // still asked for
	SHOWS(" A - HD0 | text | end");
}

int main(void) {
	RUN(test_fields);
	RUN(test_lights);
	RUN(test_clock);
	RUN(test_redraw);
	drives_unmount_all();
	f_unmount("");
	diskio_ram_free();
	return tests_done();
}
