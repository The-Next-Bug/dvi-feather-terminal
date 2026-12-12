// The Z80 machine on the host for the tests (machine_host.h).

#include "machine_host.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cpmdisks.h"
#include "datetime.h"
#include "xfer.h"

char screen[HOST_SCREEN_SIZE];
size_t screen_len;
bool host_echo;
const char *host_cpr_reply;
unsigned host_hwinfo_extra;
void (*host_console_hook)(uint8_t c);
char aux_sent[HOST_AUX_SIZE];
const char *aux_input;
size_t aux_len;
ay8910_t host_ay;
uint8_t host_ay_log[HOST_AY_LOG][2];
size_t host_ay_writes;
static bool host_ay_ready;

void host_ay_clear(void) {
	host_ay_writes = 0;
}

static void sound_write(uint8_t reg, uint8_t value) {
	if (!host_ay_ready) {
		ay_init(&host_ay, AY_CLOCK_RC2014, 32000);
		host_ay_ready = true;
	}
	if (host_ay_writes < HOST_AY_LOG) {
		host_ay_log[host_ay_writes][0] = reg;
		host_ay_log[host_ay_writes][1] = value;
	}
	++host_ay_writes;
	ay_write(&host_ay, reg, value);
}

static uint8_t sound_read(uint8_t reg) {
	return ay_read(&host_ay, reg);
}

uint64_t host_clock_us(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}

static void console_out(uint8_t c) {
	if (host_console_hook) {
		host_console_hook(c);
	}
	if (c == 0) { // padding (CPUTEST sends it), as a terminal ignores it
		return;
	}
	if (host_echo) {
		putchar(c);
		if (c == '\n') {
			fflush(stdout);
		}
	}
	if (screen_len == sizeof screen - 1) { // long runs: keep the newer half
		memmove(screen, screen + sizeof screen / 2, sizeof screen / 2);
		screen_len -= sizeof screen / 2;
	}
	screen[screen_len++] = (char)c;
	screen[screen_len] = '\0';
	if (host_cpr_reply && c == 'n' && screen_len >= 4 && memcmp(screen + screen_len - 4, "\x1b[6n", 4) == 0) {
		for (const char *r = host_cpr_reply; *r; ++r) {
			machine_key((uint8_t)*r);
		}
	}
}

unsigned host_aux_busy, host_aux_waits, host_aux_overruns;
static unsigned aux_busy_left;

static bool aux_out_ready(void) {
	if (aux_busy_left) {
		--aux_busy_left;
		++host_aux_waits;
		return false;
	}
	return true;
}

#define AUX_SAVED_RATE 115200 // SET-UP's, back on a set to 0
#define AUX_MIN_RATE 120      // the board's UART goes no slower

unsigned host_aux_rate = AUX_SAVED_RATE, host_aux_rate_sets;

static unsigned aux_rate(void) {
	return host_aux_rate;
}

static bool aux_set_rate(unsigned rate) {
	++host_aux_rate_sets;
	if (!rate) {
		host_aux_rate = AUX_SAVED_RATE;
		return true;
	}
	if (rate < AUX_MIN_RATE) {
		return false;
	}
	host_aux_rate = rate;
	return true;
}

static void aux_out(uint8_t c) {
	if (aux_busy_left) {
		++host_aux_overruns;
	}
	aux_busy_left = host_aux_busy;
	if (aux_len < sizeof aux_sent - 1) {
		aux_sent[aux_len++] = (char)c;
		aux_sent[aux_len] = '\0';
	}
}

static bool aux_in(uint8_t *c) {
	if (!aux_input || !*aux_input) {
		return false;
	}
	*c = (uint8_t)*aux_input++;
	return true;
}

char host_printed[HOST_PRINTED_SIZE];
size_t host_printed_len;
unsigned host_printer_busy, host_printer_waits, host_printer_ends;
static unsigned printer_busy_left;

static void printer_out(uint8_t c) {
	printer_busy_left = host_printer_busy;
	if (host_printed_len < sizeof host_printed - 1) {
		host_printed[host_printed_len++] = (char)c;
		host_printed[host_printed_len] = '\0';
	}
}

static bool printer_ready(void) {
	if (printer_busy_left) {
		--printer_busy_left;
		++host_printer_waits;
		return false;
	}
	return true;
}

static void printer_end(void) {
	++host_printer_ends;
}

void host_printer_clear(void) {
	host_printed_len = 0;
	host_printed[0] = '\0';
	host_printer_waits = host_printer_ends = 0;
	printer_busy_left = 0;
}

static uint8_t disk_read(unsigned drive, unsigned track, unsigned sector, uint8_t *buf) {
	return drives_read(drive, track, sector, buf);
}

static uint8_t disk_write(unsigned drive, unsigned track, unsigned sector, const uint8_t *buf) {
	return drives_write(drive, track, sector, buf);
}

static uint8_t disk_format(unsigned drive) {
	return (uint8_t)drives_format(drive);
}

static uint8_t disk_mounts(unsigned drive) {
	return drives_mounts(drive);
}

// Port 12's items (machine.h) as a board might have them: one of each
// status, a detail that wraps, and a record at a number HWINFO does not
// know of (as newer firmware could add).
static size_t hwinfo(uint8_t item, uint8_t *buf) {
	switch (item) {
	case HWINFO_FIRMWARE:
		return hwinfo_text(buf, "Host test firmware");
	case HWINFO_BOARD:
		return hwinfo_text(buf, "host-board");
	case HWINFO_CPU:
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "CPU", "RP2350A at 400 MHz, 4 MB flash");
	case HWINFO_PSRAM:
		return hwinfo_record(buf, HWINFO_ST_NOT_FOUND, "PSRAM", "none answered on CS1 (GP8)");
	case HWINFO_SD_CARD:
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "SD card",
			"SDHC/SDXC, 29.7 GB; SPI0: GP4 MISO, GP5 CS, GP6 SCK, GP7 MOSI");
	case HWINFO_USB_STICK:
		return hwinfo_record(buf, HWINFO_ST_ABSENT, "USB stick", "none");
	case HWINFO_RTC:
		return hwinfo_record(buf, HWINFO_ST_PRESENT, "Real-time clock", "DS3231 on I2C1: GP10 SDA, GP11 SCL");
	case 34: // no firmware item is planned today; HWINFO.COM still shows the status
		return hwinfo_record(buf, HWINFO_ST_PLANNED, "Planned thing", "GP21: not supported yet");
	case 200:
		return hwinfo_record(buf, 9, "Future thing", "a status HWINFO does not know");
	default:
		if (item >= 40 && item < 40 + host_hwinfo_extra) {
			char name[16];
			snprintf(name, sizeof name, "Extra %u", item - 40);
			return hwinfo_record(buf, HWINFO_ST_PRESENT, name, "filler");
		}
		return 0;
	}
}

// The wall clock: the time since the host's start plus an offset in
// microseconds, so that a set zeroes the seconds' fraction as a real clock
// chip's write does.
uint64_t host_time_offset_us = (uint64_t)DATETIME_DEFAULT_DAYS * DATETIME_DAY * 1000000u;
unsigned host_time_sets;

void host_reset(void) {
	clear_screen();
	host_echo = false;
	host_cpr_reply = NULL;
	host_hwinfo_extra = 0;
	host_console_hook = NULL;
	aux_input = NULL;
	aux_len = 0;
	aux_sent[0] = '\0';
	host_aux_busy = host_aux_waits = host_aux_overruns = 0;
	aux_busy_left = printer_busy_left = 0;
	host_aux_rate = AUX_SAVED_RATE;
	host_aux_rate_sets = 0;
	host_printer_clear();
	host_printer_busy = host_printer_waits = host_printer_ends = 0;
	host_ay_clear();
	host_time_offset_us = (uint64_t)DATETIME_DEFAULT_DAYS * DATETIME_DAY * 1000000u;
	host_time_sets = 0;
}

static uint32_t time_get(void) {
	return (uint32_t)((host_time_offset_us + host_clock_us()) / 1000000u);
}

static void time_set(uint32_t secs) {
	host_time_offset_us = (uint64_t)secs * 1000000u - host_clock_us();
	++host_time_sets;
}

const machine_platform_t host_platform = {
	.clock_us = host_clock_us,
	.console_out = console_out,
	.aux_out = aux_out,
	.aux_in = aux_in,
	.aux_out_ready = aux_out_ready,
	.aux_rate = aux_rate,
	.aux_set_rate = aux_set_rate,
	.printer_out = printer_out,
	.printer_ready = printer_ready,
	.printer_end = printer_end,
	.disk_read = disk_read,
	.disk_write = disk_write,
	.disk_format = disk_format,
	.disk_mounts = disk_mounts,
	.xfer = xfer_command,
	.hwinfo = hwinfo,
	.time_get = time_get,
	.time_set = time_set,
	.sound_write = sound_write,
	.sound_read = sound_read,
};

void clear_screen(void) {
	screen_len = 0;
	screen[0] = '\0';
}

// The callers' budgets are wall-clock seconds for an idle host; on a loaded
// one (ctest beside a parallel build) the Z80 gets less of it. A run that
// gets there returns at once, so the slack costs only a failing test's time.
#define RUN_UNTIL_SLACK 4

machine_state_t run_until_any(const char *const texts[], double seconds, int *which) {
	size_t from = screen_len;
	uint64_t end = host_clock_us() + (uint64_t)(seconds * RUN_UNTIL_SLACK * 1e6);
	while (host_clock_us() < end) {
		machine_state_t st = machine_run(10000);
		if (screen_len < from) { // the older half was dropped
			from = 0;
		}
		for (int i = 0; texts[i]; ++i) {
			if (strstr(screen + from, texts[i])) {
				*which = i;
				return MACHINE_RUNNING;
			}
		}
		if (st == MACHINE_STOPPED) {
			return st;
		}
	}
	fprintf(stderr, "timed out waiting for \"%s\"; console:\n%s\n", texts[0], screen);
	return MACHINE_STOPPED;
}

machine_state_t run_until(const char *text, double seconds) {
	const char *const texts[] = {text, NULL};
	int which;
	return run_until_any(texts, seconds, &which);
}

machine_state_t run_ms(unsigned ms) {
	uint64_t end = host_clock_us() + ms * 1000ull;
	while (host_clock_us() < end) {
		if (machine_run(1000) == MACHINE_STOPPED) {
			return MACHINE_STOPPED;
		}
	}
	return MACHINE_RUNNING;
}

bool type(const char *s) {
	bool ok = true;
	while (*s) {
		ok = machine_key((uint8_t)*s++) && ok;
	}
	return ok;
}
