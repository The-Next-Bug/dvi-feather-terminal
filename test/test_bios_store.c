// bios-ui's widgets bound to the settings store (src/bios-ui/bios_store.h,
// bd o62.7.2): the tables made from a config and checked, keyview's whole
// config saved and read back, made-up widgets sharing sections.
#include "test.h"

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "bios_store.h"
#include "bios_widgets.h"
#include "dvt_macros.h"
#include "keyview_bios.h"
#include "machine_tag.h"
#include "settings.h"

// ---- two slots in RAM

static uint8_t flash[SETTINGS_STORE_SLOTS][SETTINGS_RECORD_MAX];

static const uint8_t *slot_read(void *ctx, unsigned slot) {
	(void)ctx;
	return flash[slot];
}

static bool slot_write(void *ctx, unsigned slot, const uint8_t *rec) {
	(void)ctx;
	memcpy(flash[slot], rec, SETTINGS_RECORD_MAX);
	return true;
}

static const settings_slots_t slots = {.read = slot_read, .write = slot_write};

static void erase(void) {
	memset(flash, 0xff, sizeof flash);
}

// The body of the newer record, and its length.
static const uint8_t *body(unsigned *len) {
	const uint8_t *s[SETTINGS_STORE_SLOTS] = {flash[0], flash[1]};
	settings_store_target_t next;
	const int newest = settings_store_newest(s, &next);
	uint32_t seq;
	const uint8_t *b = NULL;
	*len = 0;
	if (newest >= 0) {
		settings_store_valid(s[newest], &seq, &b, len);
	}
	return b;
}

static uint16_t get16(const uint8_t *p) {
	return (uint16_t)(p[0] | p[1] << 8);
}

// ---- every platform widget (bios_widgets.h), as a firmware would list them

static const bios_widget_t *const platform[] = {
	&bios_main_widget,
	&bios_time_widget,
	&bios_summary_widget,
	&bios_display_widget,
	&bios_clock_widget,
	&bios_sound_widget,
	&bios_diag_widget,
	&bios_hardware_widget,
	&bios_firmware_widget,
	&bios_line_widget, // not in BIOS_PLATFORM_WIDGETS until every firmware moves its line
};
static const bios_config_t platform_config = {
	.title = "test", .widgets = platform, .n = COUNT(platform), .machine = MACHINE_TAG_KEYVIEW};

// Whether a choice row's value is one of its choices.
static bool in_choices(const bios_widget_t *w, const bios_field_t *f) {
	const uint8_t v = *bios_value(w, f);
	for (unsigned i = 0; i < f->choice->n; ++i) {
		if (f->choice->values[i] == v) {
			return true;
		}
	}
	return false;
}

// The platform's tables: no fault, the sections in the order of their tags,
// the keys of 2c; every widget's defaults among its choices.
static void test_bios_store_platform(void) {
	static bios_store_t s;
	CHECK(bios_store_init(&s, &platform_config) == NULL);
	CHECK(s.longest <= SETTINGS_BODY_MAX);
	static const uint16_t tags[] = {SETTINGS_SECTION_DISPLAY, SETTINGS_SECTION_CLOCK, SETTINGS_SECTION_SOUND,
		SETTINGS_SECTION_LINE, SETTINGS_SECTION_DIAG, SETTINGS_SECTION_MACHINE(MACHINE_TAG_KEYVIEW)};
	static const uint8_t fields[] = {5, 3, 4, 15, 1, 0}; // no uses: the Line's not stored; the network's (WIFI_MODEM)
	CHECK_EQ(s.schema.n, COUNT(tags));
	for (unsigned i = 0; i < COUNT(tags) && i < s.schema.n; ++i) {
		CHECK_EQ(s.sections[i].tag, tags[i]);
		CHECK_EQ(s.sections[i].n, fields[i]);
	}
	CHECK_EQ(s.sections[4].fields[0].key, BIOS_DIAG_USB_LOG); // 01 retired
	CHECK_EQ(s.sections[0].fields[4].key, BIOS_DISPLAY_STATUS);
	CHECK(s.sections[0].fields[4].data == &bios_display);

	bios_store_defaults(&platform_config);
	for (unsigned i = 0; i < COUNT(platform); ++i) {
		const bios_widget_t *w = platform[i];
		for (unsigned j = 0; j < w->pane.n; ++j) {
			const bios_field_t *f = &w->pane.fields[j];
			if (f->key && f->kind == BIOS_FIELD_CHOICE && !in_choices(w, f)) {
				fprintf(stderr, "%s's %s: its default is not a choice\n", w->title, f->name);
				CHECK(false);
			}
		}
	}
}

// keyview's whole config: saved, changed, read back as saved; its own
// section there, with the Line's use.
static void test_bios_store_keyview(void) {
	erase();
	CHECK(!bios_store_bind(&keyview_bios, &slots)); // nothing yet: the defaults
	bios_display_t d;
	bios_display_defaults(&d);
	CHECK(memcmp(&bios_display, &d, sizeof d) == 0);

	bios_display = (bios_display_t){.display = SETTINGS_DISPLAY_720X480, .colors = 2 /* amber */,
		.palette = 1, .blank_after = 30, .status_line = 0};
	bios_clock = (bios_clock_t){.clock = SETTINGS_CLOCK_12H, .seconds = 1, .date = SETTINGS_DATE_ISO};
	bios_sound = (bios_sound_t){.bell = 1, .chip = 2, .dac = 0, .stereo = SETTINGS_STEREO_ABC};
	bios_diag = (bios_diag_t){.usb_log = SETTINGS_USB_LOG_SD};
	bios_serial = (bios_serial_t){.mode = SETTINGS_LINE_MODEM, .baud = 4, .framing = 2, .flow = 2, .modem = 1,
		.printer_text = 0, .printer_idle = 5, .printer_target = "pr:631/ipp", .use = 1};
	const bios_serial_t serial = bios_serial;
	const bios_display_t display = bios_display;
	const bios_clock_t clock = bios_clock;
	const bios_sound_t sound = bios_sound;
	const bios_diag_t diag = bios_diag;
	CHECK(keyview_bios.save(NULL));

	bios_store_defaults(&keyview_bios);
	CHECK(bios_store_bind(&keyview_bios, &slots));
	CHECK(memcmp(&bios_display, &display, sizeof display) == 0);
	CHECK(memcmp(&bios_clock, &clock, sizeof clock) == 0);
	CHECK(memcmp(&bios_sound, &sound, sizeof sound) == 0);
	CHECK(memcmp(&bios_diag, &diag, sizeof diag) == 0);
	CHECK(memcmp(&bios_serial, &serial, sizeof serial) == 0);

	// The record: the platform's five sections, keyview's last with the
	// Line's use (key 01, 1).
	unsigned len;
	const uint8_t *b = body(&len);
	CHECK(b != NULL);
	uint16_t last = 0;
	unsigned at = 0;
	while (b && at < len) {
		last = get16(b + at);
		if (last == SETTINGS_SECTION_DISPLAY) {
			CHECK_EQ(get16(b + at + 2), 5 * 5); // five choices
		}
		at += SETTINGS_ITEM_HEADER + get16(b + at + 2);
	}
	CHECK_EQ(last, SETTINGS_SECTION_MACHINE(MACHINE_TAG_KEYVIEW));
	CHECK_EQ(get16(b + len - 7), SETTINGS_ITEM_HEADER + 1); // the section: one field
	CHECK_EQ(get16(b + len - 5), KEYVIEW_LINE_USE);
	CHECK_EQ(get16(b + len - 3), 1);
	CHECK_EQ(b[len - 1], 1);

	// A second save goes to the other slot; both read back the newer.
	bios_diag.usb_log = SETTINGS_USB_LOG_OFF;
	CHECK(keyview_bios.save(NULL));
	bios_diag.usb_log = SETTINGS_USB_LOG_SD;
	CHECK(bios_store_bind(&keyview_bios, &slots));
	CHECK_EQ(bios_diag.usb_log, SETTINGS_USB_LOG_OFF);
}

// ---- made-up widgets: a section shared by two, a row kept in another
// section, and what the checks refuse

typedef struct {
	uint8_t speed;
	char name[9];
} one_t;

typedef struct {
	uint8_t level;
	uint8_t use; // kept in the machine's section, as the Line's use row (o62.3.4)
	uint8_t address[4];
} two_t;

static one_t one;
static two_t two;
static uint8_t one_opened[sizeof one], two_opened[sizeof two];

static const bios_choice_t speeds = {3, {2, 4, 8}, {"2", "4", "8"}};
static const bios_choice_t levels = {2, {0, 1}, {"off", "on"}};

static void one_defaults(void *w) {
	*(one_t *)w = (one_t){.speed = 4, .name = "abc"};
}

static void two_defaults(void *w) {
	*(two_t *)w = (two_t){.level = 1, .use = 0, .address = {10, 0, 0, 1}};
}

#define MACHINE SETTINGS_SECTION_MACHINE(MACHINE_TAG_GFXTEST)

static const bios_field_t one_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Speed", .offset = BIOS_AT(one_t, speed), .key = 0x01, .choice = &speeds},
	{.kind = BIOS_FIELD_TEXT, .name = "Name", .offset = BIOS_AT(one_t, name), .max = 8, .key = 0x02},
	{.kind = BIOS_FIELD_ACTION, .name = "Do it"},
};
static const bios_field_t two_sub[] = {
	{.kind = BIOS_FIELD_ADDRESS, .name = "Address", .offset = BIOS_AT(two_t, address), .key = 0x23},
};
static const bios_pane_t two_pane = {.title = "More", .fields = two_sub, .n = COUNT(two_sub)};
static const bios_field_t two_fields[] = {
	{.kind = BIOS_FIELD_CHOICE, .name = "Level", .offset = BIOS_AT(two_t, level), .key = 0x05, .choice = &levels},
	{.kind = BIOS_FIELD_CHOICE, .name = "Use", .offset = BIOS_AT(two_t, use), .key = 0x03, .choice = &levels,
		.section = MACHINE},
	{.kind = BIOS_FIELD_PANE, .name = "More", .pane = &two_pane},
};

static const bios_widget_t one_widget = {.title = "One", .tab = BIOS_TAB_MACHINE,
	.pane = {.fields = one_fields, .n = COUNT(one_fields)}, .section = MACHINE, .work = &one,
	.opened = one_opened, .size = sizeof one, .defaults = one_defaults};
static const bios_widget_t two_widget = {.title = "Two", .tab = BIOS_TAB_LINE,
	.pane = {.fields = two_fields, .n = COUNT(two_fields)}, .section = SETTINGS_SECTION_LINE, .work = &two,
	.opened = two_opened, .size = sizeof two, .defaults = two_defaults};

static const bios_widget_t *const made_up[] = {&one_widget, &two_widget};
static const bios_config_t made_up_config = {
	.title = "made up", .widgets = made_up, .n = COUNT(made_up), .machine = MACHINE_TAG_GFXTEST};

// A section's fields by key, from two widgets and a sub-pane; read back.
static void test_bios_store_shared(void) {
	static bios_store_t s;
	CHECK(bios_store_init(&s, &made_up_config) == NULL);
	CHECK_EQ(s.schema.n, 2);
	CHECK_EQ(s.sections[0].tag, SETTINGS_SECTION_LINE);
	CHECK_EQ(s.sections[0].n, 2); // Level, and the sub-pane's Address
	CHECK_EQ(s.sections[1].tag, MACHINE);
	CHECK_EQ(s.sections[1].n, 3); // one's Speed and Name, two's Use
	CHECK(s.sections[1].fields[2].data == &two);

	erase();
	CHECK(!bios_store_load(&s, &slots));
	CHECK_EQ(one.speed, 4);
	CHECK_EQ(two.address[3], 1);
	one = (one_t){.speed = 8, .name = "zxcvbnm"};
	two = (two_t){.level = 0, .use = 1, .address = {192, 168, 7, 9}};
	CHECK(bios_store_save(&s, &slots));
	bios_store_defaults(&made_up_config);
	CHECK(bios_store_load(&s, &slots));
	CHECK_EQ(one.speed, 8);
	CHECK(strcmp(one.name, "zxcvbnm") == 0);
	CHECK_EQ(two.level, 0);
	CHECK_EQ(two.use, 1);
	CHECK_EQ(two.address[2], 7);

	// Use is in the machine's section: keys 01, 02, 03 in it, in order.
	unsigned len;
	const uint8_t *b = body(&len);
	const unsigned line = SETTINGS_ITEM_HEADER + get16(b + 2);
	CHECK_EQ(get16(b + line), MACHINE);
	const uint8_t *m = b + line + SETTINGS_ITEM_HEADER;
	CHECK_EQ(get16(m), 0x01);
	CHECK_EQ(get16(m + 5), 0x02);
	CHECK_EQ(get16(m + 5 + 4 + 7), 0x03);
}

// Two firmwares on one board sharing the record (bd o62.7.3): keyview, and a
// made-up one with the platform's Display and Diagnostics and a machine
// section of its own (one_widget's, GFXTEST's tag). Each reads the platform's
// sections the other wrote; a save keeps them and drops the other's machine
// section, its own taking its place.
static const bios_widget_t *const other[] = {&bios_display_widget, &bios_diag_widget, &one_widget};
static const bios_config_t other_config = {
	.title = "other", .widgets = other, .n = COUNT(other), .machine = MACHINE_TAG_GFXTEST};

// The machine section's tag in the newer record (0: none).
static uint16_t machine_section(void) {
	unsigned len;
	const uint8_t *b = body(&len);
	for (unsigned at = 0; b && at < len; at += SETTINGS_ITEM_HEADER + get16(b + at + 2)) {
		if ((get16(b + at) & 0xc000u) == 0xc000u) {
			return get16(b + at);
		}
	}
	return 0;
}

static void test_bios_store_two_firmwares(void) {
	static bios_store_t o;
	CHECK(bios_store_init(&o, &other_config) == NULL);
	erase();

	// keyview saves first.
	CHECK(!bios_store_bind(&keyview_bios, &slots));
	bios_display.display = SETTINGS_DISPLAY_720X576;
	bios_display.blank_after = 10;
	bios_diag.usb_log = SETTINGS_USB_LOG_SD;
	bios_sound.bell = 1;
	bios_clock.clock = SETTINGS_CLOCK_12H;
	CHECK(keyview_bios.save(NULL));
	CHECK_EQ(machine_section(), SETTINGS_SECTION_MACHINE(MACHINE_TAG_KEYVIEW));

	// The other firmware starts: keyview's platform values, its own
	// machine's defaults (keyview's section skipped).
	bios_store_defaults(&keyview_bios);
	CHECK(bios_store_load(&o, &slots));
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_720X576);
	CHECK_EQ(bios_display.blank_after, 10);
	CHECK_EQ(bios_diag.usb_log, SETTINGS_USB_LOG_SD);
	CHECK_EQ(one.speed, 4);
	CHECK(strcmp(one.name, "abc") == 0);

	// It saves: its machine's section in place of keyview's, Display and
	// Diagnostics as it has them, and nothing of the sections it does not
	// list (Clock, Sound): those go back to their defaults for keyview.
	bios_display.colors = 3;
	one.speed = 8;
	CHECK(bios_store_save(&o, &slots));
	CHECK_EQ(machine_section(), MACHINE);

	bios_store_defaults(&keyview_bios);
	CHECK(bios_store_bind(&keyview_bios, &slots));
	// Which sections the record held: the other's, not the Line keyview
	// has (system_start then takes the line from the old record).
	CHECK(bios_store_bound_found(SETTINGS_SECTION_DISPLAY));
	CHECK(!bios_store_bound_found(SETTINGS_SECTION_LINE));
	CHECK_EQ(bios_display.display, SETTINGS_DISPLAY_720X576);
	CHECK_EQ(bios_display.colors, 3);
	CHECK_EQ(bios_diag.usb_log, SETTINGS_USB_LOG_SD);
	bios_clock_t clock;
	bios_clock_defaults(&clock);
	CHECK(memcmp(&bios_clock, &clock, sizeof clock) == 0);

	// keyview saves again: the other's machine section dropped; the other
	// then reads its machine's defaults, the platform's values as they were.
	CHECK(keyview_bios.save(NULL));
	CHECK_EQ(machine_section(), SETTINGS_SECTION_MACHINE(MACHINE_TAG_KEYVIEW));
	CHECK(bios_store_bind(&keyview_bios, &slots));
	CHECK(bios_store_bound_found(SETTINGS_SECTION_LINE));
	one.speed = 2;
	CHECK(bios_store_load(&o, &slots));
	CHECK_EQ(one.speed, 4);
	CHECK_EQ(bios_display.colors, 3);
}

// One wrong row in a widget of a config: init says what, and nothing is
// read or written.
static const char *init_with(const bios_field_t *f) {
	static bios_field_t fields[2];
	fields[0] = (bios_field_t){.kind = BIOS_FIELD_CHOICE, .name = "Speed", .offset = BIOS_AT(one_t, speed),
		.key = 0x01, .choice = &speeds};
	fields[1] = *f;
	static bios_widget_t w;
	w = one_widget;
	w.pane = (bios_pane_t){.fields = fields, .n = 2};
	static const bios_widget_t *list[1];
	list[0] = &w;
	static bios_config_t c;
	c = (bios_config_t){.title = "wrong", .widgets = list, .n = 1, .machine = MACHINE_TAG_GFXTEST};
	static bios_store_t s;
	const char *fault = bios_store_init(&s, &c);
	if (fault) {
		erase();
		CHECK(!bios_store_save(&s, &slots));
		CHECK(flash[0][0] == 0xff && flash[1][0] == 0xff);
	}
	return fault;
}

static bool says(const char *fault, const char *what) {
	return fault && strstr(fault, what);
}

static void test_bios_store_checks(void) {
	const bios_choice_t *c = &levels;
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_CHOICE, .offset = BIOS_AT(one_t, name), .key = 0x01,
		.choice = c}), "twice"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_CHOICE, .offset = BIOS_AT(one_t, name), .choice = c}),
		"without a key"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_ACTION, .key = 0x07}), "holds no value"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_CHOICE, .key = 0x8001, .choice = c}), "7FFFh"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_CHOICE, .key = 0x02}), "without its choices"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_TEXT, .offset = BIOS_AT(one_t, name), .key = 0x02,
		.max = BIOS_TEXT_MAX + 1}), "max"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_TEXT, .offset = BIOS_AT(one_t, name), .key = 0x02,
		.max = 9}), "past its widget's struct"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_ADDRESS, .offset = BIOS_AT(one_t, name) + 6,
		.key = 0x02}), "past its widget's struct"));
	CHECK(says(init_with(&(bios_field_t){.kind = BIOS_FIELD_CHOICE, .offset = BIOS_AT(one_t, name), .key = 0x02,
		.choice = c, .section = 0x0042}), "no section's"));
	// Fine: a text that fits, a row in another section with the same key.
	CHECK(init_with(&(bios_field_t){.kind = BIOS_FIELD_TEXT, .offset = BIOS_AT(one_t, name), .key = 0x02,
		.max = 8}) == NULL);
	CHECK(init_with(&(bios_field_t){.kind = BIOS_FIELD_CHOICE, .offset = BIOS_AT(one_t, name), .key = 0x01,
		.choice = c, .section = SETTINGS_SECTION_LINE}) == NULL);
	CHECK(init_with(&(bios_field_t){.kind = BIOS_FIELD_INFO, .name = "Info"}) == NULL);
}

int main(void) {
	RUN(test_bios_store_platform);
	RUN(test_bios_store_keyview);
	RUN(test_bios_store_shared);
	RUN(test_bios_store_two_firmwares);
	RUN(test_bios_store_checks);
	return tests_done();
}
