#include "ay8910.h"
#include "harness.h"

#include <errno.h>
#include <math.h>
#include <stdarg.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "datetime.h"
#include "diskcard.h"
#include "diskio_ram.h"
#include "ff.h"
#include "ipv4.h"
#include "mixer.h"
#include "palette.h"
#include "picture.h"
#include "raster.h"
#include "scratch.h"
#include "settings.h"
#include "statusline.h"
#include "test_helpers.h"

#define COLS 80
#define PASS_US 10000u // a pass of the main loop
#define CARD_SECTORS (64u * 1024 * 1024 / 512)
#define STICK_SECTORS (4u * 1024 * 1024 / 512)
#define WORDS_MAX 32 // in a line
#define PRESS_MS 30  // a key's, and the time after it
#define ALL_MS 3600000u // the longest a command may take

static const harness_options_t *options;
static const harness_machine_t *machine;
static unsigned line_no;
static char error_text[256];

static bool fail(const char *format, ...) __attribute__((format(printf, 1, 2)));
static bool fail(const char *format, ...) {
	int n = snprintf(error_text, sizeof error_text, "%s:%u: ", options->name, line_no);
	if (n >= 0 && (size_t)n < sizeof error_text) {
		va_list args;
		va_start(args, format);
		vsnprintf(error_text + n, sizeof error_text - (size_t)n, format, args);
		va_end(args);
	}
	return false;
}

const char *harness_error(void) {
	return error_text;
}

// ---- the board, as shell_board.c has it

static uint64_t now_us;
static bool card_in, stick_in, restarting;

// A microsecond later each time it is looked at: a CPU that runs until its
// time is over must see time pass.
static uint64_t clock_us(void) {
	return now_us++;
}

uint32_t harness_ms(void) {
	return (uint32_t)(now_us / 1000);
}

static unsigned keyboards(void) {
	return 1;
}

bool harness_stick_in(void) {
	return stick_in;
}

bool harness_card_in(void) {
	return card_in;
}

static const char *card_info(void) {
	return card_in ? "SDHC/SDXC, simulated" : NULL;
}

static const char *const *profile_rows(void);

// The board's rows: the host's one, or a board's as shell_board.c gives them
// (made up: a name, then its text).
bool harness_hardware(unsigned i, char name[HWLIST_NAME_MAX + 1], char text[HWLIST_TEXT_MAX]) {
	const char *const *rows = profile_rows();
	for (unsigned k = 0; k < 2 * i; ++k) {
		if (!rows[k]) {
			return false;
		}
	}
	if (!rows[2 * i]) {
		return false;
	}
	snprintf(name, HWLIST_NAME_MAX + 1, "%s", rows[2 * i]);
	snprintf(text, HWLIST_TEXT_MAX, "%s", rows[2 * i + 1]);
	return true;
}

static void show(screen_t *s) {
	(void)s;
}

static void busy(void) {
}

void harness_restart(void) {
	restarting = true; // once the pass is over
}

// The firmware running: its board is the board profile's (board NAME).
static firmware_id_t identity = {.flags = FIRMWARE_ID_UPDATES, .name = "harness", .version = "v0", .board = "host"};

// A firmware file, as the update sees it: on the host a text file standing
// for a UF2 (test/harness/files/FW*.UF2), "harness-uf2 NAME VERSION BOARD",
// then "noupdates" for a firmware that cannot update itself or "badstage"
// for one whose writing fails. Staged in four steps; installed, the board
// restarts.
#define FAKE_UF2 "harness-uf2 "

static bool check(const char *path, firmware_id_t *id, char *info, size_t n) {
	FIL f;
	char text[160] = "";
	UINT got = 0;
	if (f_open(&f, path, FA_READ) != FR_OK) {
		snprintf(info, n, "cannot be read");
		return false;
	}
	f_read(&f, text, sizeof text - 1, &got);
	f_close(&f);
	text[got] = '\0';
	char name[sizeof id->name], version[sizeof id->version], board[sizeof id->board], flags[16] = "";
	if (strncmp(text, FAKE_UF2, strlen(FAKE_UF2)) != 0 ||
		sscanf(text + strlen(FAKE_UF2), "%23s %31s %39s %15s", name, version, board, flags) < 3) {
		snprintf(info, n, "not a UF2 file");
		return false;
	}
	*id = (firmware_id_t){.flags = strcmp(flags, "noupdates") == 0 ? 0 : FIRMWARE_ID_UPDATES};
	snprintf(id->name, sizeof id->name, "%s", name);
	snprintf(id->version, sizeof id->version, "%s", version);
	snprintf(id->board, sizeof id->board, "%s", board);
	return true;
}

static bool stage(const char *path, void (*progress)(void *ctx, uint32_t done, uint32_t total), void *ctx,
	char *info, size_t n) {
	FIL f;
	char text[160] = "";
	UINT got = 0;
	if (f_open(&f, path, FA_READ) == FR_OK) {
		f_read(&f, text, sizeof text - 1, &got);
		f_close(&f);
	}
	text[got] = '\0';
	for (uint32_t done = 0; done <= 4; ++done) {
		if (done == 2 && strstr(text, "badstage")) {
			snprintf(info, n, "the flash did not take it at 512 KB");
			return false;
		}
		progress(ctx, done * 256 * 1024, 4 * 256 * 1024);
	}
	return true;
}

static void commit(void) {
	harness_restart();
}

// Set-up's Clear all: the machine's saved settings erased (its power_on
// then finds none); the restart is the shell's.
static void clear_settings(void) {
	if (machine->clear_settings) {
		machine->clear_settings();
	}
}

// The display as set-up's Display widget changes it (bios_board_t): the
// picture's colors, its mode, the status line.
static struct look {
	uint8_t hue, mono;
	bool status_hidden;
	uint8_t blank_after;
	uint8_t status_debug;
	bool usb_log;
} look = {.hue = PALETTE_HUE_WHITE};

static void look_changed(void) {
	if (machine && machine->bios_changed) {
		machine->bios_changed();
	}
}

// As bios_board.c's set_mode: the program is told (a guest's picture, the
// terminal's 80 of 132 columns).
static void look_video_mode(uint8_t display) {
	harness_set_display(display);
	look_changed();
}

static void look_colors(uint8_t colors, uint8_t palette) {
	look.hue = colors;
	look.mono = palette;
	look_changed();
}

static void look_status(uint8_t line) {
	look.status_hidden = line == 0;
	look.status_debug = line > 1 ? line : 0;
	look_changed();
}

static void look_blank(uint8_t minutes) {
	look.blank_after = minutes;
}

static bool look_debug(uint8_t debug) {
	(void)debug;
	return true; // every one
}

static void look_usb_log(bool on) {
	look.usb_log = on;
}

// The board as the script names it (board host|sock|frankless, before the
// machine is switched on): what set-up's widgets find fitted. The host has
// everything; the Sock no RTC chip and no DAC; the frankless a DS3231 and a
// DAC.
static const char *const host_rows[] = {"Board", "simulated on the host", NULL};
static const char *const sock_rows[] = {
	"Board", "pico2_dvi_sock (simulated)",
	"CPU", "RP2350A at 384 MHz",
	"Flash", "4 MB, quad reads 50 MHz",
	"", "",
	"Video", "1024x600 at 60 Hz, 132 columns of 7x12, the Pico DVI Sock's HSTX pins",
	NULL,
};
static const char *const frankless_rows[] = {
	"Board", "frankless (simulated)",
	"CPU", "RP2350B at 384 MHz",
	"Flash", "16 MB, quad reads 96 MHz",
	"PSRAM", "8192 KB",
	"Video", "1024x600 at 60 Hz, 132 columns of 7x12",
	NULL,
};

static const char *const adalogger_rows[] = {
	"Board", "feather-rp2350-hstx-adalogger (simulated)",
	"CPU", "RP2350A at 384 MHz",
	"Flash", "8 MB, quad reads 50 MHz",
	"Video", "1024x600 at 60 Hz, 132 columns of 7x12",
	NULL,
};

static struct board_profile {
	const char *name; // the command's, and the firmware's board
	const char *rtc; // the clock's chip, NULL: none
	bool dac;
	const char *const *rows; // the hardware list's: name, text, ..., NULL
	bool modem;  // the managed WiFi modem (WIFI_MODEM)
	bool rtscts; // the serial port's CTS and RTS pins
} profile = {"host", "host clock", true, host_rows, true, true};

static const struct board_profile profiles[] = {
	{"host", "host clock", true, host_rows, true, true},
	{"sock", NULL, false, sock_rows, false, true},
	{"frankless", "DS3231", true, frankless_rows, true, true},
	{"adalogger", "PCF8523", false, adalogger_rows, false, false}, // its RTC on the RTS/CTS pins
};

static const char *const *profile_rows(void) {
	return profile.rows;
}

// The board's clock: from 1.1.2026 12:00 at the start, on the simulated
// time.
static uint32_t clock_base = DATETIME_DEFAULT_DAYS * DATETIME_DAY + 12 * 3600;

static uint32_t clock_now(void) {
	return clock_base + (uint32_t)(now_us / 1000000u);
}

static bool clock_real; // set in the script, so that the machines take it

static void clock_set(uint32_t secs) {
	clock_real = true;
	clock_base = secs - (uint32_t)(now_us / 1000000u);
}

bool harness_clock(uint32_t *secs) {
	*secs = clock_now();
	return clock_real;
}

static const char *clock_chip(void) {
	return profile.rtc;
}

static void clock_format(uint8_t clock, uint8_t seconds, uint8_t date) {
	(void)clock;
	(void)seconds;
	(void)date;
}

// The sound: the bell and the sound chip into the mixer, as audio.c's.
static mixer_t mix;
static ay8910_t chip;

static bool sound_dac(void) {
	return profile.dac;
}

static void sound_levels(uint8_t bell, uint8_t level, uint8_t stereo, bool fitted) {
	mix.bell_amp = fitted ? (int16_t)(bell * 0x800) : 0;
	mix.ay_gain = fitted ? (uint16_t)(level * 3276) : 0;
	chip.stereo = stereo;
}

static bool chip_attach(bool on) {
	const bool was = mix.ay != NULL;
	mix.ay = on ? &chip : NULL;
	return was;
}

static void chip_write(uint8_t reg, uint8_t value) {
	ay_write(&chip, reg, value);
}

static uint8_t chip_read(uint8_t reg) {
	return ay_read(&chip, reg);
}

static const chip_io_t *sound_chip(void) {
	static const chip_io_t io = {.now = harness_ms, .attach = chip_attach, .write = chip_write, .read = chip_read};
	return profile.dac ? &io : NULL;
}

static void sound_bell(void) {
	mixer_ring(&mix);
}

// The line (the Line widget): what the board has, and a printer that took a
// job.
static bool line_modem(void) {
	return profile.modem;
}

static bool line_rtscts(void) {
	return profile.rtscts;
}

static bool print_job(char *text, size_t n) {
	snprintf(text, n, "1234 bytes, printed");
	return true;
}

// The managed modem, faked (bd o62.3.2) on a board that has it: started with
// the board, on no network; a join, reset or its defaults keep it busy a
// while (simulated time), then it is on the network given. Its firmware from
// ZIMODEM.ZMI on the card or the stick, a text file standing for one
// (test/harness/files/ZMI*.ZMI): "harness-zmi VERSION", then "badflash" for
// one whose writing fails half-way; written in 4 s.
#define FAKE_ZMI "harness-zmi "
#define FAKE_ZMI_BYTES (1024u * 1024u)

static struct {
	char ssid[SETTINGS_SSID_MAX + 1]; // the network it was given
	char ip[IPV4_TEXT_MAX + 1];
	bool fixed;
	uint64_t busy_until; // a join, reset or defaults: until then
	const char *step;    // ... doing this
	char version[24];
	char message[96];
	char zmi_version[24]; // the file checked last
	bool zmi_bad;
	uint64_t flash_from;  // writing it since then; 0: not
} fake_modem = {.version = "4.0.3"};

static void fake_modem_reset(void) {
	memset(&fake_modem, 0, sizeof fake_modem);
	snprintf(fake_modem.version, sizeof fake_modem.version, "4.0.3");
}

static void fake_modem_busy(const char *step, uint32_t ms, const bios_network_t *n) {
	fake_modem.step = step;
	fake_modem.busy_until = now_us + ms * 1000ull;
	if (n) {
		snprintf(fake_modem.ssid, sizeof fake_modem.ssid, "%s", n->ssid);
		fake_modem.fixed = n->fixed;
		if (n->fixed) {
			ipv4_format(n->address[SETTINGS_ADDR_IP], fake_modem.ip);
		} else {
			snprintf(fake_modem.ip, sizeof fake_modem.ip, "192.168.1.77");
		}
	}
}

// The write, as time goes: done, or failed half-way.
static void fake_modem_flash(uint32_t *done, uint32_t *total) {
	*done = *total = 0;
	if (!fake_modem.flash_from) {
		return;
	}
	const uint64_t took = now_us - fake_modem.flash_from;
	*total = FAKE_ZMI_BYTES;
	*done = took >= 4000000u ? FAKE_ZMI_BYTES : (uint32_t)(took * FAKE_ZMI_BYTES / 4000000u);
	if (fake_modem.zmi_bad && *done >= FAKE_ZMI_BYTES / 2) {
		fake_modem.flash_from = 0;
		snprintf(fake_modem.message, sizeof fake_modem.message, "Not written: the module stopped answering at %u KB",
			FAKE_ZMI_BYTES / 2 / 1024);
		fake_modem_busy("starting", 1000, NULL);
		*done = *total = 0;
	} else if (*done == FAKE_ZMI_BYTES) {
		fake_modem.flash_from = 0;
		snprintf(fake_modem.version, sizeof fake_modem.version, "%s", fake_modem.zmi_version);
		snprintf(fake_modem.message, sizeof fake_modem.message, "Updated: Zimodem %s", fake_modem.zmi_version);
		fake_modem_busy("starting", 1000, NULL);
		*done = *total = 0;
	}
}

static void fake_modem_state(bios_modem_t *m) {
	uint32_t done, total;
	fake_modem_flash(&done, &total);
	const bool busy = total || now_us < fake_modem.busy_until;
	*m = (bios_modem_t){
		.started = true,
		.busy = busy,
		.state = total ? "firmware: writing" : busy ? fake_modem.step : "ready",
		.joined = !busy && fake_modem.ssid[0],
		.ssid = fake_modem.ssid,
		.ip = fake_modem.ip,
		.fixed = fake_modem.fixed,
		.version = fake_modem.version,
		.module = "ESP32-C3 (xhc3f)",
		.message = fake_modem.message,
		.done = done,
		.total = total,
	};
}

static const char *fake_modem_ready(void) {
	bios_modem_t m;
	fake_modem_state(&m);
	return m.busy ? "Wait for the modem's start-up first." : NULL;
}

static const char *fake_modem_join(const bios_network_t *n) {
	if (strchr(n->ssid, '"') || strchr(n->ssid, ',') || strchr(n->password, '"')) {
		return "Zimodem cannot take a comma or quote in the name, a quote in the password.";
	}
	fake_modem.message[0] = '\0';
	fake_modem_busy("joining the network", 2000, n);
	return NULL;
}

static const char *fake_modem_reset_it(const bios_network_t *n) {
	if (fake_modem.flash_from) {
		return fake_modem_ready();
	}
	fake_modem.message[0] = '\0';
	fake_modem_busy("resetting", 1000, n);
	return NULL;
}

static const char *fake_modem_defaults(const bios_network_t *n) {
	if (fake_modem.flash_from) {
		return fake_modem_ready();
	}
	fake_modem.message[0] = '\0';
	fake_modem_busy("its factory settings", 3000, n);
	return NULL;
}

static bool fake_modem_check(char *text, size_t n) {
	static const char *const paths[] = {"0:/ZIMODEM.ZMI", "1:/ZIMODEM.ZMI"};
	static const char *const names[] = {"SD card", "USB stick"};
	for (unsigned v = 0; v < 2; ++v) {
		FIL f;
		if (f_open(&f, paths[v], FA_READ) != FR_OK) {
			continue;
		}
		char file[80] = "", flags[16] = "";
		UINT got = 0;
		f_read(&f, file, sizeof file - 1, &got);
		f_close(&f);
		file[got] = '\0';
		if (strncmp(file, FAKE_ZMI, strlen(FAKE_ZMI)) != 0 ||
			sscanf(file + strlen(FAKE_ZMI), "%23s %15s", fake_modem.zmi_version, flags) < 1) {
			snprintf(text, n, "ZIMODEM.ZMI on the %s: not a firmware container; not used", names[v]);
			return false;
		}
		fake_modem.zmi_bad = strcmp(flags, "badflash") == 0;
		snprintf(text, n, "%s: Zimodem %s for xhc3f", names[v], fake_modem.zmi_version);
		return true;
	}
	snprintf(text, n, "No ZIMODEM.ZMI on the SD card or a USB stick.");
	return false;
}

static const char *fake_modem_update(void) {
	const char *busy = fake_modem_ready();
	if (busy) {
		return busy;
	}
	fake_modem.message[0] = '\0';
	fake_modem.flash_from = now_us ? now_us : 1;
	return NULL;
}

static void fake_modem_put_back(const bios_network_t *saved) {
	fake_modem_busy("joining the network", 2000, saved);
}

static const bios_board_t host_bios = {
	.colors = look_colors, .video_mode = look_video_mode, .video_mode_in_use = harness_display,
	.status_line = look_status, .blank_after = look_blank,
	.time = clock_now, .set_time = clock_set, .clock_chip = clock_chip, .clock_format = clock_format,
	.dac = sound_dac, .levels = sound_levels, .bell = sound_bell, .chip = sound_chip,
	.status_debug = look_debug, .usb_log = look_usb_log,
	.managed_modem = line_modem, .rtscts = line_rtscts, .print_job = print_job,
	.modem = fake_modem_state, .modem_join = fake_modem_join, .modem_reset = fake_modem_reset_it,
	.modem_defaults = fake_modem_defaults, .modem_update_check = fake_modem_check, .modem_update = fake_modem_update,
	.modem_put_back = fake_modem_put_back,
};

const bios_board_t *harness_bios_board(void) {
	return &host_bios;
}

static void output_size(unsigned *w, unsigned *h);
static void picture_off(void);

static const shell_platform_t host = {
	.now = harness_ms, .keyboards = keyboards, .stick = harness_stick_in, .card_info = card_info, .card_pins = "the host",
	.hardware = harness_hardware,
	.show = show, .output = output_size, .picture_off = picture_off, .busy = busy, .restart = harness_restart, .firmware = &identity, .check = check, .stage = stage,
	.commit = commit, .bios = &host_bios, .clear_settings = clear_settings,
};

// ---- the sound, as audio.c makes it: a block every 8 ms

#define BLOCK MIXER_MAX_FRAMES
#define BLOCK_US (BLOCK * 1000000ull / MIXER_RATE)
#define HEARD_BLOCKS 6u // looked at for a tone: 48 ms
#define HEARD (HEARD_BLOCKS * BLOCK)
#define QUIET 16 // of 32767: no sound

static uint64_t sound_at; // when the next block is due
static int16_t heard[HEARD]; // the last blocks, both sides' average, in a ring
static unsigned blocks; // since the script's start
static FILE *wav;
static char wav_path[512];
static uint32_t wav_frames;

static void put_le(uint8_t *p, uint32_t v, unsigned bytes) {
	for (; bytes--; v >>= 8) {
		*p++ = (uint8_t)v;
	}
}

// The header, for the frames there are: 16 bits, stereo.
static bool wav_header(void) {
	uint8_t h[44] = "RIFF....WAVEfmt ";
	put_le(h + 4, 36 + 4 * wav_frames, 4);
	put_le(h + 16, 16, 4);
	put_le(h + 20, 1, 2);
	put_le(h + 22, 2, 2);
	put_le(h + 24, MIXER_RATE, 4);
	put_le(h + 28, 4 * MIXER_RATE, 4);
	put_le(h + 32, 4, 2);
	put_le(h + 34, 16, 2);
	memcpy(h + 36, "data", 4);
	put_le(h + 40, 4 * wav_frames, 4);
	return fseek(wav, 0, SEEK_SET) == 0 && fwrite(h, sizeof h, 1, wav) == 1;
}

static bool wav_close(void) {
	if (!wav) {
		return true;
	}
	bool ok = wav_header() && !ferror(wav);
	ok = fclose(wav) == 0 && ok;
	wav = NULL;
	return ok || fail("cannot write %s", wav_path);
}

static void sound_due(void) {
	for (; now_us >= sound_at; sound_at += BLOCK_US) {
		uint32_t words[BLOCK];
		uint8_t bytes[4 * BLOCK];
		mixer_fill(&mix, words, BLOCK);
		for (unsigned f = 0; f < BLOCK; ++f) {
			int16_t left = (int16_t)(words[f] >> 16), right = (int16_t)words[f];
			heard[blocks % HEARD_BLOCKS * BLOCK + f] = (int16_t)((left + right) / 2);
			put_le(bytes + 4 * f, (uint16_t)left, 2);
			put_le(bytes + 4 * f + 2, (uint16_t)right, 2);
		}
		++blocks;
		if (wav) { // an error shows when it is closed
			wav_frames += (uint32_t)fwrite(bytes, 4, BLOCK, wav);
		}
	}
}

static bool block_silent(unsigned block) {
	for (unsigned f = 0; f < BLOCK; ++f) {
		if (abs(heard[block % HEARD_BLOCKS * BLOCK + f]) >= QUIET) {
			return false;
		}
	}
	return true;
}

// Whether more than half of what was heard, its power, is at hz: a square
// wave has 81 % there. Only what is within about 10 Hz of it counts.
static bool tone_heard(unsigned hz) {
	double sum = 0, power = 0, re = 0, im = 0;
	for (unsigned f = 0; f < HEARD; ++f) {
		sum += heard[f];
	}
	for (unsigned f = 0; f < HEARD; ++f) {
		double v = heard[(blocks * BLOCK + f) % HEARD] - sum / HEARD; // the oldest first
		double angle = 2 * 3.14159265358979 * hz * f / MIXER_RATE;
		power += v * v;
		re += v * cos(angle);
		im += v * sin(angle);
	}
	return power > (double)QUIET * QUIET * HEARD && 2 * (re * re + im * im) / HEARD > power / 2;
}

// ---- the program, as a machine's main.c has it

#define ROWS_STATUS (1u << SHELL_STATUS_ROW)
#define ROWS(top, n) (((1u << ((top) + (n))) - 1) & ~((1u << (top)) - 1))

static screen_t screen = {.lines = SCREEN_LINES};
static video_guest_t guest;
static uint32_t text_rows;
static bool on, running; // the board; the machine
static bool guest_on; // its picture is shown
static uint32_t frames;

static uint32_t status_rows(void) {
	return !machine->status || machine->status(text_height(), text_row_height()) ? ROWS_STATUS : 0;
}

// The board's part of a guest's picture, as shell_board.c has it.
static void output_size(unsigned *w, unsigned *h) {
	*w = text_width();
	*h = text_height();
}

static void picture_off(void) {
	guest_on = false;
	text_rows = ROWS(0, SCREEN_ROWS);
}

static void machine_picture(unsigned w, unsigned h) {
	machine->video(&guest, w, h, status_rows() ? text_row_height() : 0);
	text_rows = status_rows();
	guest_on = true;
}

// As video_set_mode, a guest's picture goes: the shell has it made again once
// set-up closes.
void harness_mode(unsigned w, unsigned h) {
	picture_off();
	text_set_size(w, h);
}

void harness_set_display(uint8_t display) {
	unsigned w = 0, h = 0;
	if (sscanf(settings_display_name(display), "%ux%u", &w, &h) == 2) {
		harness_mode(w, h);
	}
}

uint8_t harness_display(void) {
	char size[20];
	snprintf(size, sizeof size, "%ux%u", text_width(), text_height());
	const settings_field_t *field = &settings_fields[offsetof(settings_t, display)];
	unsigned i = 0;
	while (i + 1 < field->n_choices && strcmp(field->labels[i], size) != 0) {
		++i;
	}
	return field->values[i];
}

static void machine_start(void) {
	machine->start(clock_us);
	mix.speaker = machine->speaker ? machine->speaker() : NULL;
	running = true;
}

screen_t *harness_screen(void) {
	return &screen;
}

// Its status line: this, and the machine's drives as the firmware has them.
static void field_host(void) {
	char text[COLS + 1];
	snprintf(text, sizeof text, "%s on the host  %ux%u  %lu.%lu s", machine->name, text_width(), text_height(),
		(unsigned long)(harness_ms() / 1000), (unsigned long)(harness_ms() / 100 % 10));
	statusline_put(text, false);
}

static statusline_field_t *const *status_fields(void) {
	static statusline_field_t *const fields[] = {field_host, statusline_drives, NULL};
	return fields;
}

static const statusline_config_t status_line = {
	.screen = &screen, .row = SHELL_STATUS_ROW, .between = "  ", .refresh_ms = 100, .fields = status_fields,
};

static void power_on(void) {
	const bool new_board = !restarting;
	clock_real = clock_real && !new_board;
	running = restarting = false;
	chiptune_stop(); // the last script's
	ay_init(&chip, AY_CLOCK_RC2014, MIXER_RATE);
	mix.ay = NULL;
	on = true;
	picture_off();
	if (machine->program) {
		mix.speaker = NULL;
		machine->program->power_on(&screen, &mix, new_board);
		return;
	}
	static shell_config_t config;
	static char title[60];
	snprintf(title, sizeof title, "%s on the host", machine->name);
	settings_t settings; // a new board's
	settings_defaults(&settings);
	look = (struct look){.hue = PALETTE_HUE_WHITE}; // nothing is saved yet: a start shows the defaults
	config = (shell_config_t){
		.screen = &screen, .title = title,
		.starts_now = "Any other key starts the machine now.", .countdown = "The machine starts in %u s.",
		.box_bg = settings_colors(&settings).status_bg, .box_fg = settings_colors(&settings).status_fg,
		.bios = machine->bios, .bios_closed = machine->bios_closed,
		.guest_key = machine->key, .escape = machine->escape, .guest_start = machine_start,
		.uncover = machine->uncover, .picture = machine->video ? machine_picture : NULL,
		.machine = machine->machine,
		.page = machine->page,
	};
	if (machine->power_on) {
		config.bios_unsaved = !machine->power_on(new_board);
	}
	mix.speaker = NULL;
	screen_init(&screen, COLS, PALETTE_TEXT, PALETTE_BACKGROUND);
	drives_init(machine->disks);
	statusline_init(&status_line);
	shell_init(&config, &host);
}

static void shell_pass(void) {
	shell_mode_t mode = shell_poll();
	if (restarting) {
		power_on();
		mode = shell_poll();
	}
	if (mode == SHELL_GUEST) {
		machine->run(PASS_US);
	}
	if (running && mode != SHELL_ROMS) { // that screen has its own
		statusline_poll(harness_ms());
	}
}

static void program_pass(void) {
	machine->program->pass();
	if (restarting) {
		power_on();
	}
}

static void pass(void) {
	const uint64_t end = now_us + PASS_US;
	if (machine->program) {
		program_pass();
	} else {
		shell_pass();
	}
	++frames;
	if (guest_on && guest.frame) { // as core 1 does for every frame
		guest.frame(guest.ctx, frames);
	}
	if (now_us < end) {
		now_us = end;
	}
	sound_due();
}

static void run_ms(uint32_t ms) {
	const uint64_t end = now_us + ms * 1000ull;
	while (now_us < end) {
		pass();
	}
}

// ---- the screen as text

static bool row_shown(unsigned row) {
	return !running || text_rows >> row & 1;
}

static void screen_text(unsigned row, char text[SCREEN_MAX_COLS + 1]) {
	for (unsigned c = 0; c < screen.cols; ++c) {
		uint8_t g = screen_glyph(&screen, c, row);
		text[c] = (char)(!g ? ' ' : g < 32 || g > 126 ? '#' : g);
	}
	text[screen.cols] = '\0';
}

static void machine_text(unsigned row, char text[SCREEN_MAX_COLS + 1]) {
	unsigned c = 0;
	for (; c < machine->cols && c < SCREEN_MAX_COLS; ++c) {
		text[c] = machine->character(c, row);
		text[c] = (char)(text[c] < 32 || text[c] > 126 ? ' ' : text[c]);
	}
	text[c] = '\0';
}

static bool shows(const char *want) {
	char text[SCREEN_MAX_COLS + 1];
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		screen_text(r, text);
		if (row_shown(r) && strstr(text, want)) {
			return true;
		}
	}
	for (unsigned r = 0; running && machine->character && r < machine->rows; ++r) {
		machine_text(r, text);
		if (strstr(text, want)) {
			return true;
		}
	}
	return false;
}

static void print_line(FILE *f, unsigned row, char *text) {
	size_t n = strlen(text);
	while (n && text[n - 1] == ' ') {
		text[--n] = '\0';
	}
	fprintf(f, "%2u|%s\n", row, text);
}

void harness_print(FILE *f) {
	char text[SCREEN_MAX_COLS + 1];
	if (!on) {
		return;
	}
	if (running && machine->character) {
		fprintf(f, "-- the machine's screen\n");
		for (unsigned r = 0; r < machine->rows; ++r) {
			machine_text(r, text);
			print_line(f, r, text);
		}
	}
	fprintf(f, "-- the text rows%s\n", running ? " over it" : "");
	for (unsigned r = 0; r < SCREEN_ROWS; ++r) {
		if (row_shown(r)) {
			screen_text(r, text);
			print_line(f, r, text);
		}
	}
}

// ---- the card and the stick

static uint8_t buf[SCRATCH_SIZE];

static bool format_volume(unsigned drive, const char *volume, size_t sectors, BYTE fmt, FATFS *fs) {
	f_unmount(volume);
	diskio_ram_init_drive(drive, sectors);
	const MKFS_PARM opt = {.fmt = fmt, .au_size = fmt == FM_FAT32 ? 512 : 0};
	if (f_mkfs(volume, &opt, buf, sizeof buf) != FR_OK || f_mount(fs, volume, 1) != FR_OK) {
		return fail("cannot format the simulated %s", drive ? "stick" : "card");
	}
	return true;
}

// FILE or FILE=PATH, to PATH (or FILE) in directory dir of a volume.
static bool copy_file(const char *word, const char *dir) {
	char from[512], to[128], name[128];
	const char *equals = strchr(word, '=');
	snprintf(name, sizeof name, "%.*s", equals ? (int)(equals - word) : (int)strlen(word), word);
	snprintf(from, sizeof from, "%s/%s", options->files ? options->files : machine->files, name);
	const bool absolute = equals && equals[1] == '/'; // NAME=/PATH: there, not in the machine's directory
	snprintf(to, sizeof to, "%s/%s", absolute ? "" : dir, absolute ? equals + 2 : equals ? equals + 1 : word);
	FILE *in = fopen(from, "rb");
	if (!in) {
		return fail("%s: %s", from, strerror(errno));
	}
	for (char *slash = to + (absolute ? 0 : strlen(dir)) + 1; (slash = strchr(slash, '/')) != NULL; ++slash) {
		*slash = '\0';
		f_mkdir(to);
		*slash = '/';
	}
	FIL out;
	bool ok = f_open(&out, to, FA_WRITE | FA_CREATE_ALWAYS) == FR_OK;
	if (ok) {
		UINT done;
		for (size_t got; ok && (got = fread(buf, 1, sizeof buf, in)) > 0;) {
			ok = f_write(&out, buf, (UINT)got, &done) == FR_OK && done == got;
		}
		ok = f_close(&out) == FR_OK && ok;
	}
	fclose(in);
	return ok || fail("cannot write %s", to);
}

static FATFS card_fs, stick_fs; // the card's only while it is being made

// A file of the card's (its path there, e.g. /TRS80/COPY.DMK) into the output
// directory, under its own name: a disk the machine wrote, to look at.
static bool do_save(char **words, unsigned n) {
	(void)n;
	const char *slash = strrchr(words[0], '/');
	char from[128], to[512];
	snprintf(from, sizeof from, "0:%s", words[0]);
	snprintf(to, sizeof to, "%s/%s", options->out, slash ? slash + 1 : words[0]);
	drives_flush();
	FIL in;
	if (f_open(&in, from, FA_READ) != FR_OK) {
		return fail("there is no %s on the card", words[0]);
	}
	FILE *out = fopen(to, "wb");
	bool ok = out != NULL;
	UINT got;
	while (ok && f_read(&in, buf, sizeof buf, &got) == FR_OK && got > 0) {
		ok = fwrite(buf, 1, got, out) == got;
	}
	f_close(&in);
	ok = out && fclose(out) == 0 && ok;
	return ok || fail("cannot write %s", to);
}

// Whether two files on the card are the same.
static bool do_same(char **words, unsigned n) {
	(void)n;
	static uint8_t other[sizeof buf];
	FIL in[2];
	for (unsigned i = 0; i < 2; ++i) {
		char from[128];
		snprintf(from, sizeof from, "0:%s", words[i]);
		if (f_open(&in[i], from, FA_READ) != FR_OK) {
			if (i) {
				f_close(&in[0]);
			}
			return fail("there is no %s on the card", words[i]);
		}
	}
	UINT got[2];
	bool ok;
	do {
		ok = f_read(&in[0], buf, sizeof buf, &got[0]) == FR_OK && f_read(&in[1], other, sizeof other, &got[1]) == FR_OK
			&& got[0] == got[1] && memcmp(buf, other, got[0]) == 0;
	} while (ok && got[0] > 0);
	f_close(&in[0]);
	f_close(&in[1]);
	return ok || fail("%s and %s are not the same", words[0], words[1]);
}

static bool do_card(char **words, unsigned n) {
	if (on && diskcard_mounted()) {
		return fail("the card in is in use");
	}
	const char *dir = ""; // a program's files
	bool ok = format_volume(0, "", CARD_SECTORS, FM_FAT32, &card_fs);
	if (!machine->program && machine->disks) { // a machine in the shell with drives
		if (!on) {
			drives_init(machine->disks);
		}
		dir = drives_dir();
		ok = ok && (drives_make_dir() || fail("cannot make %s", dir));
	}
	for (unsigned i = 0; ok && i < n; ++i) {
		ok = copy_file(words[i], dir);
	}
	f_unmount("");
	card_in = ok;
	return ok;
}

static bool do_nocard(char **words, unsigned n) {
	(void)words;
	(void)n;
	if (on && diskcard_mounted()) {
		return fail("the card in is in use");
	}
	f_unmount("");
	diskio_ram_free_drive(0);
	card_in = false;
	return true;
}

static const char *const drive_errors[] = {
	[DRIVES_NOT_FOUND] = "not found", [DRIVES_BAD_IMAGE] = "not an image", [DRIVES_IN_USE] = "in another drive",
	[DRIVES_WRONG_KIND] = "not a disk for that drive", [DRIVES_EXISTS] = "there already",
	[DRIVES_IO_ERROR] = "a name it cannot have, or no room", [DRIVES_RESERVED] = "a reserved name",
};

static bool do_disk(char **words, unsigned n) {
	if (machine->program) {
		return fail("disk: %s has no drives", machine->name);
	}
	if (on || !card_in) {
		return fail("disk: %s", on ? "only before the machine is switched on" : "there is no card");
	}
	unsigned drive = 0;
	while (drive < drives_count() && strcmp(drives_slot(drive)->label, words[0]) != 0) {
		++drive;
	}
	if (drive == drives_count()) {
		return fail("there is no drive %s", words[0]);
	}
	drives_format_t format = 1;
	const bool blank = n == 3 && strcmp(words[2], "blank") == 0;
	while (n == 3 && !blank && drives_geometry(format) && strcmp(drives_geometry(format)->short_name, words[2]) != 0) {
		++format;
	}
	if (!drives_geometry(format)) {
		return fail("there is no format %s", words[2]);
	}
	if (f_mount(&card_fs, "", 1) != FR_OK) {
		return fail("cannot read the card");
	}
	drives_load_config();
	drives_result_t r = blank ? drives_create_hdv(words[1], buf)
		: n == 3 ? drives_create(words[1], format, buf, sizeof buf, NULL, NULL) : DRIVES_OK;
	if (r == DRIVES_OK) {
		r = drives_mount(drive, words[1]);
	}
	if (r == DRIVES_OK) {
		drives_save_config();
	}
	drives_unmount_all();
	f_unmount("");
	return r == DRIVES_OK || fail("%s: %s", words[1], drive_errors[r]);
}

static bool do_unplug(char **words, unsigned n) {
	(void)words;
	(void)n;
	f_unmount("1:");
	diskio_ram_free_drive(1);
	stick_in = false;
	return true;
}

static bool do_stick(char **words, unsigned n) {
	do_unplug(NULL, 0);
	bool ok = format_volume(1, "1:", STICK_SECTORS, FM_FAT | FM_SFD, &stick_fs);
	for (unsigned i = 0; ok && i < n; ++i) {
		ok = copy_file(words[i], "1:");
	}
	stick_in = ok;
	return ok;
}

// ---- keys

static const struct {
	const char *name;
	uint8_t usage;
} key_names[] = {
	{"return", 0x28}, {"enter", 0x28}, {"esc", 0x29}, {"backspace", 0x2a}, {"tab", 0x2b}, {"space", 0x2c},
	{"capslock", 0x39}, {"printscreen", 0x46}, {"scrolllock", 0x47}, {"pause", 0x48}, {"insert", 0x49},
	{"home", 0x4a}, {"pageup", 0x4b}, {"del", 0x4c}, {"delete", 0x4c}, {"end", 0x4d}, {"pagedown", 0x4e},
	{"right", 0x4f}, {"left", 0x50}, {"down", 0x51}, {"up", 0x52}, {"numlock", 0x53},
	{"kp1", 0x59}, {"kp2", 0x5a}, {"kp3", 0x5b}, {"kp4", 0x5c}, {"kp5", 0x5d}, {"kp6", 0x5e},
	{"kp7", 0x5f}, {"kp8", 0x60}, {"kp9", 0x61}, {"kp0", 0x62},
	{"ctrl", 0xe0}, {"shift", 0xe1}, {"alt", 0xe2}, {"gui", 0xe3},
	{"rctrl", 0xe4}, {"rshift", 0xe5}, {"ralt", 0xe6}, {"rgui", 0xe7},
};

// The usages from 04h on, without Shift and with it. NUL: no character's.
static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890\n\33\b\t -=[]\\\1;'`,./";
static const char shifted[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()\1\1\1\1\1_+{}|\1:\"~<>?";

// The key for a character, 0 if there is none.
static uint8_t char_usage(char c, bool *shift) {
	const char *p = c > 1 ? strchr(plain, c) : NULL;
	const char *s = c > 1 ? strchr(shifted, c) : NULL;
	*shift = !p && s;
	return (uint8_t)(p ? p - plain + 4 : s ? s - shifted + 4 : 0);
}

static uint8_t key_usage(const char *name) {
	bool shift;
	if (name[0] && !name[1]) {
		uint8_t usage = char_usage(name[0], &shift);
		return shift ? 0 : usage;
	}
	if (name[0] == 'f' && name[1] >= '1' && name[1] <= '9') {
		long f = strtol(name + 1, NULL, 10);
		return f <= 12 ? (uint8_t)(0x3a + f - 1) : 0;
	}
	for (unsigned i = 0; i < sizeof key_names / sizeof key_names[0]; ++i) {
		if (strcmp(name, key_names[i].name) == 0) {
			return key_names[i].usage;
		}
	}
	return 0;
}

static void key_event(uint8_t usage, bool down) {
	static uint8_t modifiers;
	if (usage >= HIDKEYS_LEFT_CTRL) {
		uint8_t bit = (uint8_t)(1u << (usage - HIDKEYS_LEFT_CTRL));
		modifiers = (uint8_t)(down ? modifiers | bit : modifiers & ~bit);
	}
	const key_event_t ev = {.usage = usage, .down = down, .modifiers = modifiers, .time_ms = harness_ms()};
	(machine->program ? machine->program->key : shell_usb_key)(NULL, &ev);
}

#define CHORD_KEYS 6

static void press(const uint8_t *keys, unsigned n, uint32_t ms) {
	for (unsigned i = 0; i < n; ++i) {
		key_event(keys[i], true);
	}
	run_ms(ms);
	while (n) {
		key_event(keys[--n], false);
	}
	run_ms(PRESS_MS);
}

static bool chord(const char *text, uint8_t keys[CHORD_KEYS], unsigned *n) {
	char copy[64], *rest;
	snprintf(copy, sizeof copy, "%s", text);
	*n = 0;
	for (char *name = strtok_r(copy, "+", &rest); name; name = strtok_r(NULL, "+", &rest)) {
		uint8_t usage = *n < CHORD_KEYS ? key_usage(name) : 0;
		if (!usage) {
			return fail("there is no key %s", name);
		}
		keys[(*n)++] = usage;
	}
	return *n || fail("there is no key %s", text);
}

static bool number(const char *word, uint32_t max, uint32_t *value) {
	char *end;
	errno = 0;
	unsigned long v = strtoul(word, &end, 10);
	if (word[0] < '0' || word[0] > '9' || *end || errno || v > max) {
		return fail("%s is not a number up to %lu", word, (unsigned long)max);
	}
	*value = (uint32_t)v;
	return true;
}

static bool do_key(char **words, unsigned n) {
	uint8_t keys[CHORD_KEYS];
	unsigned n_keys;
	uint32_t times = 1;
	if (!chord(words[0], keys, &n_keys) || (n > 1 && !number(words[1], 1000, &times))) {
		return false;
	}
	while (times--) {
		press(keys, n_keys, PRESS_MS);
	}
	if (keys[n_keys - 1] == 0x29) {
		run_ms(BIOS_ESC_TIMEOUT_MS); // an Escape alone, not a sequence's start
	}
	return true;
}

static bool do_hold(char **words, unsigned n) {
	uint8_t keys[CHORD_KEYS];
	uint32_t ms;
	if (!chord(words[0], keys, &n) || !number(words[1], ALL_MS, &ms)) {
		return false;
	}
	press(keys, n, ms);
	return true;
}

// The chord's keys go down and stay down (a picture of them held), or up, in
// the other order.
static bool do_down(char **words, unsigned n) {
	uint8_t keys[CHORD_KEYS];
	if (!chord(words[0], keys, &n)) {
		return false;
	}
	for (unsigned i = 0; i < n; ++i) {
		key_event(keys[i], true);
	}
	run_ms(PRESS_MS);
	return true;
}

static bool do_up(char **words, unsigned n) {
	uint8_t keys[CHORD_KEYS];
	if (!chord(words[0], keys, &n)) {
		return false;
	}
	while (n) {
		key_event(keys[--n], false);
	}
	run_ms(PRESS_MS);
	return true;
}

static bool do_type(char **words, unsigned n) {
	(void)n;
	for (const char *c = words[0]; *c; ++c) {
		bool shift;
		uint8_t usage = char_usage(*c, &shift);
		if (!usage) {
			return fail("there is no key for '%c'", *c);
		}
		press(shift ? (uint8_t[]){HIDKEYS_LEFT_CTRL + 1, usage} : &usage, shift ? 2 : 1, PRESS_MS);
	}
	return true;
}

// ---- the rest of the script

// text's bytes: \e is Escape, \r, \n, \a and \\ as in C. False if one is not
// known.
#define BYTES_MAX 512 // a line at most
static bool unescape(const char *command, const char *text, uint8_t bytes[BYTES_MAX], size_t *len) {
	static const char names[] = "erna\\", codes[] = "\x1b\r\n\a\\";
	*len = 0;
	for (const char *c = text; *c; ++c) {
		if (*c != '\\') {
			bytes[(*len)++] = (uint8_t)*c;
			continue;
		}
		const char *name = *++c ? strchr(names, *c) : NULL;
		if (!name) {
			return fail("%s: \\ is followed by one of %s", command, names);
		}
		bytes[(*len)++] = (uint8_t)codes[name - names];
	}
	return true;
}

static bool do_send(char **words, unsigned n) {
	uint8_t bytes[BYTES_MAX];
	size_t len;
	(void)n;
	void (*const host)(const uint8_t *, size_t) = machine->program ? machine->program->host : machine->host;
	if (!host) {
		return fail("send: %s has no host", machine->name);
	}
	if (!unescape("send", words[0], bytes, &len)) {
		return false;
	}
	host(bytes, len);
	pass();
	return true;
}

static bool do_mode(char **words, unsigned n) {
	const settings_field_t *field = &settings_fields[offsetof(settings_t, display)];
	if (on) {
		return fail("mode: only before the machine is switched on");
	}
	(void)n;
	unsigned i = 0;
	while (i < field->n_choices && strcmp(words[0], field->labels[i]) != 0) {
		++i;
	}
	if (i == field->n_choices) {
		return fail("there is no mode %s", words[0]);
	}
	harness_set_display(field->values[i]);
	return true;
}

static bool do_board(char **words, unsigned n) {
	(void)n;
	if (on) {
		return fail("board: only before the machine is switched on");
	}
	for (unsigned i = 0; i < sizeof profiles / sizeof profiles[0]; ++i) {
		if (strcmp(words[0], profiles[i].name) == 0) {
			profile = profiles[i];
			fake_modem_reset();
			snprintf(identity.board, sizeof identity.board, "%s", strcmp(profile.name, "sock") == 0
				? "pico2-dvi-sock" : strcmp(profile.name, "adalogger") == 0 ? "feather-rp2350-hstx-adalogger"
				: profile.name);
			return true;
		}
	}
	return fail("there is no board %s", words[0]);
}

static bool do_run(char **words, unsigned n) {
	uint32_t ms;
	(void)n;
	if (!number(words[0], ALL_MS, &ms)) {
		return false;
	}
	run_ms(ms);
	return true;
}

static bool do_wait(char **words, unsigned n) {
	uint32_t ms;
	(void)n;
	if (!number(words[1], ALL_MS, &ms)) {
		return false;
	}
	const uint64_t end = now_us + ms * 1000ull;
	while (!shows(words[0])) {
		if (now_us >= end) {
			return fail("\"%s\" did not show in %lu ms", words[0], (unsigned long)ms);
		}
		pass();
	}
	return true;
}

static bool do_expect(char **words, unsigned n) {
	(void)n;
	return shows(words[0]) || fail("\"%s\" does not show", words[0]);
}

// text on the status line, lit: every cell of it in the text's colors.
static bool lit(const char *text) {
	const screen_line_t *l = &screen.lines[screen.row_map[SHELL_STATUS_ROW]];
	const size_t len = strlen(text);
	for (size_t col = 0; col + len <= screen.cols; ++col) {
		size_t i = 0;
		while (i < len && l->glyph[col + i] == (uint8_t)text[i] && l->fg[col + i] == PALETTE_TEXT &&
			l->bg[col + i] == PALETTE_BACKGROUND) {
			++i;
		}
		if (i == len) {
			return true;
		}
	}
	return false;
}

static bool wait_lit(char **words, bool on) {
	uint32_t ms;
	if (!number(words[1], ALL_MS, &ms)) {
		return false;
	}
	const uint64_t end = now_us + ms * 1000ull;
	while (lit(words[0]) != on) {
		if (now_us >= end) {
			return fail("\"%s\" on the status line not %s in %lu ms", words[0], on ? "lit" : "dark", (unsigned long)ms);
		}
		pass();
	}
	return true;
}

static bool do_lit(char **words, unsigned n) {
	(void)n;
	return wait_lit(words, true);
}

static bool do_dark(char **words, unsigned n) {
	(void)n;
	return wait_lit(words, false);
}

static bool do_absent(char **words, unsigned n) {
	(void)n;
	return !shows(words[0]) || fail("\"%s\" shows", words[0]);
}

static bool shot(char **words, bool cells) {
	char path[512];
	if (strchr(words[0], '/')) {
		return fail("shot: a name, not a path: %s", words[0]);
	}
	snprintf(path, sizeof path, "%s/%s.ppm", options->out, words[0]);
	picture_t picture = {.screen = &screen, .guest = guest_on ? &guest : NULL, .text_rows = text_rows,
		.frame_no = frames, .cursor = true, .hue = look.hue, .mono = look.mono, .cells = cells};
	if (look.status_hidden) {
		picture.text_rows &= ~ROWS_STATUS;
	}
	if (machine->program) {
		machine->program->look(&picture);
	}
	return picture_write(&picture, path) || fail("%s: %s", path, strerror(errno));
}

static bool do_shot(char **words, unsigned n) {
	(void)n;
	return shot(words, false);
}

// As shot, the screen's rows drawn as a guest program draws them
// (video_cells.c: bold emboldened, 80 columns).
static bool do_cellshot(char **words, unsigned n) {
	(void)n;
	return shot(words, true);
}

static bool do_tone(char **words, unsigned n) {
	uint32_t hz, ms;
	(void)n;
	if (!number(words[0], MIXER_RATE / 2, &hz) || !number(words[1], ALL_MS, &ms)) {
		return false;
	}
	const uint64_t end = now_us + ms * 1000ull;
	while (!tone_heard(hz)) {
		if (now_us >= end) {
			return fail("no tone of %lu Hz in %lu ms", (unsigned long)hz, (unsigned long)ms);
		}
		pass();
	}
	return true;
}

static bool do_sound(char **words, unsigned n) {
	uint32_t ms;
	(void)n;
	if (!number(words[0], ALL_MS, &ms)) {
		return false;
	}
	const uint64_t end = now_us + ms * 1000ull;
	while (now_us < end) {
		unsigned block = blocks;
		pass();
		for (; block < blocks; ++block) {
			if (!block_silent(block)) {
				return true;
			}
		}
	}
	return fail("no sound in %lu ms", (unsigned long)ms);
}

static bool do_silence(char **words, unsigned n) {
	uint32_t ms;
	(void)n;
	if (!number(words[0], ALL_MS, &ms)) {
		return false;
	}
	const uint64_t start = now_us, end = now_us + ms * 1000ull;
	while (now_us < end) {
		unsigned block = blocks;
		pass();
		for (; block < blocks; ++block) {
			if (!block_silent(block)) {
				return fail("a sound after %lu ms", (unsigned long)((now_us - start) / 1000));
			}
		}
	}
	return true;
}

static bool do_record(char **words, unsigned n) {
	if (!wav_close()) {
		return false;
	}
	if (!n) {
		return true;
	}
	if (strchr(words[0], '/')) {
		return fail("record: a name, not a path: %s", words[0]);
	}
	snprintf(wav_path, sizeof wav_path, "%s/%s.wav", options->out, words[0]);
	wav = fopen(wav_path, "wb");
	wav_frames = 0;
	return (wav && wav_header()) || fail("%s: %s", wav_path, strerror(errno));
}

static bool do_text(char **words, unsigned n) {
	(void)words;
	(void)n;
	if (options->print) {
		harness_print(options->print);
	}
	return true;
}

static bool do_machine(char **words, unsigned n) {
	(void)n;
	if (machine) {
		return fail("the machine is %s already", machine->name);
	}
	for (unsigned i = 0; harness_machines[i]; ++i) {
		if (strcmp(words[0], harness_machines[i]->name) == 0) {
			machine = harness_machines[i];
			return true;
		}
	}
	return fail("there is no machine %s", words[0]);
}

// What the machine's printer and its serial line got (harness_printer,
// harness_sent), since the last "printed" and "sent".
typedef struct {
	uint8_t bytes[4096];
	size_t len;
} got_t;
static got_t printer_got, line_got;

static void got_put(got_t *got, uint8_t c) {
	if (got->len < sizeof got->bytes) {
		got->bytes[got->len++] = c;
	}
}

void harness_printer(uint8_t c) {
	got_put(&printer_got, c);
}

void harness_sent(uint8_t c) {
	got_put(&line_got, c);
}

static bool got_check(got_t *got, const char *command, const char *who, const char *wanted) {
	uint8_t want[BYTES_MAX];
	size_t len;
	if (!unescape(command, wanted, want, &len)) {
		return false;
	}
	if (got->len != len || memcmp(got->bytes, want, len) != 0) {
		char text[200] = "";
		size_t at = 0;
		for (size_t i = 0; i < got->len && at < sizeof text - 5; ++i) {
			const uint8_t c = got->bytes[i];
			at += (size_t)snprintf(text + at, sizeof text - at, c >= 0x20 && c < 0x7f ? "%c" : "<%02X>", c);
		}
		return fail("%s got %zu bytes: %s", who, got->len, text);
	}
	got->len = 0;
	return true;
}

static bool do_printed(char **words, unsigned n) {
	(void)n;
	return got_check(&printer_got, "printed", "the printer", words[0]);
}

static bool do_sent(char **words, unsigned n) {
	(void)n;
	return got_check(&line_got, "sent", "the serial line", words[0]);
}

static const struct {
	const char *name;
	uint8_t min, max; // words after it
	bool switches_on; // needs the machine on
	bool (*run)(char **words, unsigned n);
} commands[] = {
	{"machine", 1, 1, false, do_machine},
	{"mode", 1, 1, false, do_mode},
	{"board", 1, 1, false, do_board},
	{"card", 0, WORDS_MAX, false, do_card},
	{"nocard", 0, 0, false, do_nocard},
	{"disk", 2, 3, false, do_disk},
	{"stick", 0, WORDS_MAX, false, do_stick},
	{"unplug", 0, 0, false, do_unplug},
	{"key", 1, 2, true, do_key},
	{"hold", 2, 2, true, do_hold},
	{"down", 1, 1, true, do_down},
	{"up", 1, 1, true, do_up},
	{"type", 1, 1, true, do_type},
	{"send", 1, 1, true, do_send},
	{"run", 1, 1, true, do_run},
	{"wait", 2, 2, true, do_wait},
	{"expect", 1, 1, true, do_expect},
	{"absent", 1, 1, true, do_absent},
	{"lit", 2, 2, true, do_lit},
	{"dark", 2, 2, true, do_dark},
	{"shot", 1, 1, true, do_shot},
	{"cellshot", 1, 1, true, do_cellshot},
	{"save", 1, 1, true, do_save},
	{"same", 2, 2, true, do_same},
	{"printed", 1, 1, true, do_printed},
	{"sent", 1, 1, true, do_sent},
	{"text", 0, 0, true, do_text},
	{"tone", 2, 2, true, do_tone},
	{"silence", 1, 1, true, do_silence},
	{"sound", 1, 1, true, do_sound},
	{"record", 0, 1, true, do_record},
};

// line's words, its text cut up for them.
static bool split(char *line, char *words[WORDS_MAX], unsigned *n) {
	*n = 0;
	for (char *p = line;;) {
		p += strspn(p, " \t\r");
		if (!*p || *p == '#') {
			return true;
		}
		if (*n == WORDS_MAX) {
			return fail("more than %u words", WORDS_MAX);
		}
		const bool quoted = *p == '"';
		p += quoted;
		words[(*n)++] = p;
		p += strcspn(p, quoted ? "\"" : " \t\r");
		if (quoted && !*p) {
			return fail("a \" is missing");
		}
		if (*p) {
			*p++ = '\0';
		}
	}
}

static bool command(char *line) {
	char *words[WORDS_MAX];
	unsigned n;
	if (!split(line, words, &n)) {
		return false;
	}
	if (!n) {
		return true;
	}
	for (unsigned i = 0; i < sizeof commands / sizeof commands[0]; ++i) {
		if (strcmp(words[0], commands[i].name) != 0) {
			continue;
		}
		if (n - 1 < commands[i].min || n - 1 > commands[i].max) {
			return fail("%s: the wrong number of words after it", words[0]);
		}
		if (!machine && commands[i].run != do_machine) {
			return fail("the script starts with machine NAME");
		}
		if (commands[i].switches_on && !on) {
			power_on();
			pass();
		}
		return commands[i].run(words + 1, n - 1);
	}
	return fail("there is no command %s", words[0]);
}

// The machine off, and no card or stick.
static void power_off(void) {
	drives_unmount_all();
	if (on) {
		diskcard_unmount();
	}
	on = running = false;
	do_unplug(NULL, 0);
	f_unmount("");
	diskio_ram_free_drive(0);
	card_in = false;
}

bool harness_run(const char *script, const harness_options_t *o) {
	options = o;
	machine = NULL;
	error_text[0] = '\0';
	power_off();
	text_set_size(TEXT_WIDTH_1024, TEXT_MAX_HEIGHT);
	now_us = 1000000;
	frames = 0;
	mixer_init(&mix);
	mix.speaker_gain = 32767; // as the machine makes it: the board's setting is not here
	sound_at = now_us + BLOCK_US;
	memset(heard, 0, sizeof heard);
	blocks = 0;
	bool ok = true;
	line_no = 0;
	while (ok && *script) {
		char line[1024];
		size_t n = strcspn(script, "\n");
		++line_no;
		if (n >= sizeof line) {
			ok = fail("the line is too long");
			break;
		}
		memcpy(line, script, n);
		line[n] = '\0';
		ok = command(line);
		script += n + (script[n] == '\n');
	}
	if (ok) {
		return wav_close();
	}
	char why[sizeof error_text]; // the script's error, not the file's
	memcpy(why, error_text, sizeof why);
	wav_close();
	memcpy(error_text, why, sizeof why);
	return false;
}
