// The board's WiFi modem for every program (wifimodem.h; bd xir.17.2,
// xir.17.4, xir.17.10): src/modem/modem.c on the serial line and the
// module's RST and BOOT lines, the Modem panel's work and the module's
// firmware from ZIMODEM.ZMI. Moved here from the terminal's modem_glue.c so
// that the TRS-80 has the same (bd k3o.17). Cold: in flash (ld/).

#include "wifimodem.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "pico/time.h"

#include "board.h"
#include "modem_lines.h"
#include "modempanel.h"
#include "serial.h"

bool wifimodem_owns_line;

#if WIFI_MODEM

#include "espflash.h"
#include "ff.h"
#include "modem.h"
#include "zmi.h"

static modem_t modem;
static bool started;
static const wifimodem_files_t *files; // where ZIMODEM.ZMI is looked for

// Flashing the module (bd xir.17.10): the flasher has the line meanwhile.
static espflash_t flash;
static bool flashing;
static void flash_poll(uint32_t now);

// The modules the board takes (bd xir.17.12: one footprint, either chip),
// and the one its ROM loader named when it was last flashed.
typedef struct {
	uint8_t zmi_chip;
	espflash_chip_t chip;
	const char *name;    // what a ZIMODEM.ZMI for it names
	uint32_t flash_kb;
	const char *text;    // "ESP8266 (esp12f)"
} module_t;

static const module_t modules[] = {
#ifdef BOARD_MODEM_ESP8266
	{ZMI_CHIP_ESP8266, ESPFLASH_CHIP_ESP8266, BOARD_MODEM_ESP8266_NAME, BOARD_MODEM_ESP8266_FLASH_KB,
		BOARD_MODEM_ESP8266_TEXT},
#endif
#ifdef BOARD_MODEM_ESP32C3
	{ZMI_CHIP_ESP32C3, ESPFLASH_CHIP_ESP32C3, BOARD_MODEM_ESP32C3_NAME, BOARD_MODEM_ESP32C3_FLASH_KB,
		BOARD_MODEM_ESP32C3_TEXT},
#endif
};

// The module fitted: from the start-up's ATI13 (bd xir.17.12.3), or the ROM
// loader's chip when it was flashed. NULL: not known (an older Zimodem).
static const module_t *found_module;

static const module_t *module_for_zmi(uint8_t zmi_chip) {
	for (size_t i = 0; i < sizeof modules / sizeof modules[0]; ++i) {
		if (modules[i].zmi_chip == zmi_chip) {
			return &modules[i];
		}
	}
	return NULL;
}

static const module_t *module_for_chip(espflash_chip_t chip) {
	for (size_t i = 0; i < sizeof modules / sizeof modules[0]; ++i) {
		if (modules[i].chip == chip) {
			return &modules[i];
		}
	}
	return NULL;
}

static const module_t *module_for_name(const char *name) {
	for (size_t i = 0; i < sizeof modules / sizeof modules[0]; ++i) {
		if (strcmp(modules[i].name, name) == 0) {
			return &modules[i];
		}
	}
	return NULL;
}

// What HWINFO and the Modem panel call the module: the one found, one
// ATI13 named that the board does not take, else those the board takes.
static const char *module_text(void) {
	static char text[48];
	if (found_module) {
		return found_module->text;
	}
	if (modem.module[0]) {
		snprintf(text, sizeof text, "module \"%s\" (not this board's)", modem.module);
		return text;
	}
	return BOARD_MODEM_CHIPS_TEXT;
}

bool wifimodem_ssh_capable(void) {
	return !found_module || found_module->chip != ESPFLASH_CHIP_ESP8266;
}

static void io_reset(void *ctx, bool hold) {
	(void)ctx;
	modem_hold_reset(hold);
}

static void io_baud(void *ctx, unsigned baud) {
	(void)ctx;
	serial_configure(baud, 8, 'N', 1); // RTS/CTS stays as system_serial_apply set it
}

static void io_send(void *ctx, const char *text) {
	(void)ctx;
	size_t n = strlen(text);
	while (n) { // short commands: the queue takes them, waiting only if full
		size_t sent = serial_write((const uint8_t *)text, n);
		text += sent;
		n -= sent;
		if (n) {
			serial_poll();
		}
	}
}

static bool io_drained(void *ctx) {
	(void)ctx;
	return serial_tx_drained();
}

static const modem_io_t io = {NULL, io_reset, io_baud, io_send, io_drained};

static_assert(SETTINGS_ADDRESSES == MODEM_ADDRESSES && SETTINGS_ADDR_IP == MODEM_ADDR_IP &&
	SETTINGS_ADDR_MASK == MODEM_ADDR_MASK && SETTINGS_ADDR_GATEWAY == MODEM_ADDR_GATEWAY &&
	SETTINGS_ADDR_DNS == MODEM_ADDR_DNS, "the static addresses in the same order");

// The network for the start-up and the panel's joins: copies, as SET-UP's may
// not be saved (the modem's configuration points at the texts).
static char network[SETTINGS_SSID_MAX + 1], network_password[SETTINGS_PASSWORD_MAX + 1];

static void give_network(modem_config_t *cfg, const wifimodem_network_t *n) {
	snprintf(network, sizeof network, "%s", n->ssid);
	snprintf(network_password, sizeof network_password, "%s", n->password);
	cfg->ssid = network;
	cfg->password = network_password;
	cfg->fixed = n->fixed; // bd xir.17.8
	memcpy(cfg->address, n->address, sizeof cfg->address);
}

static wifimodem_network_t network_of(const settings_t *s) {
	return (wifimodem_network_t){.ssid = s->wifi_ssid, .password = s->wifi_password, .fixed = settings_static_ip(s),
		.address = (const uint8_t (*)[4])s->wifi_address};
}

static void use_network(modem_config_t *cfg, const settings_t *s) {
	const wifimodem_network_t n = network_of(s);
	give_network(cfg, &n);
}

void wifimodem_start(const settings_t *s, bool echo, const wifimodem_files_t *f) {
	files = f;
	if (!settings_wifi(s)) {
		return;
	}
	modem_config_t cfg = {
		.baud = SETTINGS_MODEM_BAUD,
		.echo = echo,
	};
	use_network(&cfg, s);
	modem_init(&modem, &io, &cfg);
	modem_start(&modem, to_ms_since_boot(get_absolute_time()));
	started = true;
	wifimodem_owns_line = true;
}

void wifimodem_poll(void) {
	if (!wifimodem_owns_line) {
		return;
	}
	uint32_t now = to_ms_since_boot(get_absolute_time());
	if (flashing) {
		flash_poll(now);
		return;
	}
	uint8_t buf[64];
	size_t n;
	while ((n = serial_read(buf, sizeof buf)) > 0) {
		for (size_t i = 0; i < n; ++i) {
			modem_feed(&modem, buf[i], now);
		}
	}
	modem_poll(&modem, now);
	serial_poll();
	wifimodem_owns_line = modem_busy(&modem);
	if (modem.state == MODEM_READY && modem.module[0]) {
		const module_t *m = module_for_name(modem.module);
		found_module = m ? m : found_module;
	}
}

const char *wifimodem_notice(void) {
	static char text[40];
	if (!wifimodem_owns_line) {
		return NULL;
	}
	if (flashing) {
		snprintf(text, sizeof text, "WiFi modem: %s %u%%", espflash_step_name(&flash),
			flash.total ? (unsigned)((uint64_t)flash.written * 100 / flash.total) : 0u);
	} else {
		snprintf(text, sizeof text, "WiFi modem: %s", modem_step_name(&modem));
	}
	return text;
}

modem_status_t wifimodem_status(void) {
	if (!started) {
		return MODEM_STATUS_NONE;
	}
	if (flashing) {
		return MODEM_STATUS_STARTING;
	}
	switch (modem.state) {
	case MODEM_STARTING:
		return MODEM_STATUS_STARTING;
	case MODEM_READY:
		return modem_joined(&modem) ? MODEM_STATUS_WIFI : MODEM_STATUS_NO_WIFI;
	case MODEM_FAILED:
		return MODEM_STATUS_FAILED;
	default:
		return MODEM_STATUS_NONE;
	}
}

bool wifimodem_carrier(void) {
	return started && modem_dcd();
}

const char *wifimodem_module(void) {
	return module_text();
}

const char *wifimodem_version(void) {
	return modem.version;
}

const char *wifimodem_ssid(void) {
	return modem.ssid;
}

const char *wifimodem_ip(void) {
	return modem.ip;
}

bool wifimodem_fixed(void) {
	return modem.fixed;
}

const char *wifimodem_step(void) {
	return modem_step_name(&modem);
}

// ---- the module's firmware from ZIMODEM.ZMI (bd xir.17.10) ----
//
// Update firmware on the Modem panel: the file is looked for on the card,
// then the stick, read whole and checked (zmi.h: the container, the ESP
// image, the module: one the board takes, its flash) before anything is
// erased; a second Return resets the module into its ROM loader
// (espflash.h), whose chip must be the file's (bd xir.17.12: either module
// may be fitted), then writes it, a piece of the file at a time from
// wifimodem_poll; then the start-up runs and the version the module
// reports is compared with the file's.

#define ZMI_NAME "ZIMODEM.ZMI"

static FIL zmi_file;
static bool zmi_open;
static zmi_reader_t zmi;
static uint8_t zmi_buf[512];
static UINT zmi_len, zmi_pos;
static bool zmi_eof;
static char zmi_path[16];
static char zmi_version[ZMI_VERSION_MAX + 1];
static uint32_t zmi_image_bytes;
static uint32_t zmi_flash_size;
static const module_t *zmi_module; // the board's entry for the file's chip
static bool chip_checked;          // the loader's chip compared with it
static char chip_problem[96];
static char update_message[128]; // shown in the panel's 76 columns
static modempanel_t panel;       // the set-up's; messages go to it also while it is closed
static bool check_version; // the start-up after a flash: compare its ATI4
static char zmi_found[64]; // the file checked: "SD card: Zimodem 4.0.3 for xhc3f"
// How the last firmware write went (update_message), for the Line widget's
// state (wifimodem_message); NULL: nothing to say.
static const char *outcome;

// The Modem panel's message, and what the Line widget's hooks say.
static const char *said;

static void say(const char *text) {
	panel.rows.message = text;
	said = text;
}

static void zmi_close(void) {
	if (zmi_open) {
		f_close(&zmi_file);
		zmi_open = false;
	}
	files->unmount();
}

// The file on the card ("0:"), else the stick ("1:"): open, true.
static bool zmi_find(const char **where) {
	char info[64];
	bool card = files->mount(info, sizeof info);
	static const char *const paths[] = {"0:/" ZMI_NAME, "1:/" ZMI_NAME};
	static const char *const names[] = {"SD card", "USB stick"};
	for (unsigned v = card ? 0 : 1; v < 2; ++v) {
		if (v == 1 && !files->stick()) {
			break;
		}
		if (f_open(&zmi_file, paths[v], FA_READ) == FR_OK) {
			zmi_open = true;
			snprintf(zmi_path, sizeof zmi_path, "%s", paths[v]);
			*where = names[v];
			return true;
		}
	}
	return false;
}

static void on_part(void *ctx, uint32_t address, uint32_t length) {
	(void)ctx;
	espflash_part(&flash, address, length, to_ms_since_boot(get_absolute_time()));
}

static void on_data(void *ctx, uint32_t address, const uint8_t *data, size_t len) {
	(void)ctx;
	(void)address;
	espflash_data(&flash, data, len, to_ms_since_boot(get_absolute_time()));
}

// Return on Update firmware: find the file and check all of it.
static void update_check(void) {
	const char *where;
	panel.update_ready = false;
	outcome = NULL;
	if (!zmi_find(&where)) {
		zmi_close();
		say("No " ZMI_NAME " on the SD card or a USB stick");
		return;
	}
	zmi_reader_t r;
	zmi_init(&r, NULL, NULL);
	UINT n;
	while (f_read(&zmi_file, zmi_buf, sizeof zmi_buf, &n) == FR_OK && n > 0 && zmi_feed(&r, zmi_buf, n) == ZMI_OK) {
	}
	zmi_result_t res = zmi_finish(&r);
	const module_t *m = res == ZMI_OK ? module_for_zmi(r.info.chip) : NULL;
	if (res == ZMI_OK) {
		res = m ? zmi_check_target(&r.info, m->zmi_chip, m->name, m->flash_kb * 1024u) : ZMI_WRONG_CHIP;
	}
	zmi_close();
	if (res == ZMI_WRONG_CHIP) {
		snprintf(update_message, sizeof update_message, ZMI_NAME " on the %s: for an %s, not on this board", where, zmi_chip_name(r.info.chip));
		say(update_message);
		return;
	}
	if (res != ZMI_OK) {
		snprintf(update_message, sizeof update_message, ZMI_NAME " on the %s: %s; not used", where,
			zmi_result_text(res));
		say(update_message);
		return;
	}
	snprintf(zmi_version, sizeof zmi_version, "%s", r.info.version);
	zmi_image_bytes = r.info.image_bytes;
	zmi_flash_size = r.info.flash_size;
	zmi_module = m;
	snprintf(zmi_found, sizeof zmi_found, "%s: Zimodem %.*s for %s", where, (int)sizeof r.info.version,
		r.info.version, m->name); // the module's own is on the Firmware row
	snprintf(update_message, sizeof update_message, "%s. Return again: write it", zmi_found);
	say(update_message);
	panel.update_ready = true;
}

static void flash_reset(void *ctx, bool hold) {
	(void)ctx;
	modem_hold_reset(hold);
}

static void flash_boot(void *ctx, bool hold) {
	(void)ctx;
	modem_hold_boot(hold);
}

static void flash_send(void *ctx, const uint8_t *data, size_t len) {
	(void)ctx;
	while (len) {
		size_t sent = serial_write(data, len);
		data += sent;
		len -= sent;
		if (len) {
			serial_poll();
		}
	}
}

static const espflash_io_t flash_io = {NULL, flash_reset, flash_boot, io_baud, flash_send};

// The second Return: open the file again and start writing.
static void update_start(uint32_t now) {
	const char *where;
	if (!zmi_find(&where)) {
		zmi_close();
		say(ZMI_NAME " is gone");
		return;
	}
	zmi_init(&zmi, on_data, NULL);
	zmi_set_part_callback(&zmi, on_part);
	zmi_len = zmi_pos = 0;
	zmi_eof = false;
	serial_set_flow(SERIAL_FLOW_NONE); // the ROM loader has none
	espflash_init(&flash, &flash_io);
	espflash_start(&flash, zmi_image_bytes, zmi_flash_size, now);
	chip_checked = false;
	flashing = true;
	wifimodem_owns_line = true;
	panel.flashing = true;
	panel.update_ready = false; // written once: checked again for another
	outcome = NULL;
	say(update_message);
	update_message[0] = '\0'; // the progress, from panel_tick
}

// Done (or failed): the line back to the modem, which starts again.
static void update_end(uint32_t now) {
	zmi_close();
	flashing = false;
	panel.flashing = false;
	serial_set_flow(SERIAL_FLOW_RTSCTS);
	if (flash.state == ESPFLASH_DONE) {
		check_version = true;
		snprintf(update_message, sizeof update_message, "Written; the modem starts (it checks the version)");
	} else {
		snprintf(update_message, sizeof update_message, "Not written: %.90s", flash.problem ? flash.problem : "?");
	}
	say(update_message);
	outcome = update_message;
	modem_start(&modem, now); // a reset with BOOT high: whatever the flash holds runs
	wifimodem_owns_line = true;
}

static void flash_poll(uint32_t now) {
	uint8_t buf[64];
	size_t n;
	while ((n = serial_read(buf, sizeof buf)) > 0) {
		for (size_t i = 0; i < n; ++i) {
			espflash_feed(&flash, buf[i], now);
		}
	}
	espflash_poll(&flash, now);
	// In the loader: the chip fitted must be the file's, before a byte of it.
	if (flash.state == ESPFLASH_READY && !chip_checked) {
		chip_checked = true;
		const module_t *fitted = module_for_chip(flash.chip);
		if (fitted) {
			found_module = fitted;
		}
		if (flash.chip != zmi_module->chip) {
			snprintf(chip_problem, sizeof chip_problem, "it is an %s; the file is for %s",
				espflash_chip_name(flash.chip), zmi_module->text);
			espflash_abort(&flash, chip_problem);
		}
	}
	// The file, a piece at a time: never more than the flasher has room for.
	size_t room;
	while (!zmi_eof && (room = espflash_room(&flash)) > 0) {
		if (zmi_pos == zmi_len) {
			if (f_read(&zmi_file, zmi_buf, sizeof zmi_buf, &zmi_len) != FR_OK || zmi_len == 0) {
				zmi_eof = true;
				break;
			}
			zmi_pos = 0;
		}
		UINT piece = zmi_len - zmi_pos < room ? zmi_len - zmi_pos : (UINT)room;
		if (zmi_feed(&zmi, zmi_buf + zmi_pos, piece) != ZMI_OK) {
			espflash_abort(&flash, "the file changed since its check");
			break;
		}
		zmi_pos += piece;
	}
	if (zmi_eof && flash.state == ESPFLASH_READY) {
		if (zmi_finish(&zmi) == ZMI_OK) {
			espflash_finish(&flash, now);
		} else {
			espflash_abort(&flash, "the file changed since its check");
		}
	}
	serial_poll();
	if (flash.state == ESPFLASH_DONE || flash.state == ESPFLASH_FAILED) {
		update_end(now);
	}
}

// After a flash, the start-up's ATI4 against the file's version.
static void version_service(void) {
	if (!check_version || modem_busy(&modem)) {
		return;
	}
	check_version = false;
	if (modem.state == MODEM_READY && strcmp(modem.version, zmi_version) == 0) {
		snprintf(update_message, sizeof update_message, "Updated: Zimodem %s", zmi_version);
	} else {
		snprintf(update_message, sizeof update_message, "Written; the module reports %.23s, not %.23s",
			modem.version[0] ? modem.version : "nothing", zmi_version);
	}
	say(update_message);
	outcome = update_message;
}

// ---- the Modem panel (modempanel.h) ----

static void panel_status(modempanel_status_t *st) {
	*st = (modempanel_status_t){
		.state = started ? modem_step_name(&modem) : "not started",
		.busy = wifimodem_owns_line,
		.joined = started && modem_joined(&modem),
		.ssid = modem.ssid,
		.ip = modem.ip,
		.fixed = modem.fixed,
		.version = modem.version,
		.rom = modem.rom,
		.module = found_module || modem.module[0] ? module_text() : NULL,
		.problem = modem.problem,
	};
}

// What the panel shows of the modem, to redraw it when that changes.
static char panel_shown[256];

static void panel_fingerprint(char *out, size_t size) {
	snprintf(out, size, "%s|%d|%s|%s|%s|%s|%d|%s", modem_step_name(&modem), wifimodem_owns_line, modem.ip,
		modem.ssid, modem.version, modem.problem ? modem.problem : "", flashing,
		panel.rows.message ? panel.rows.message : "");
}

void wifimodem_panel_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	panel_status(&panel.status);
	panel_fingerprint(panel_shown, sizeof panel_shown);
	modempanel_draw(&panel, s, top, fg, bg, border);
}

void wifimodem_panel_open(const settings_t *edited) {
	modempanel_open(&panel, edited);
	if (!started) { // the Port changed to the modem, not saved yet
		panel.rows.message = "The modem starts once the Port is saved; its network can be set now";
	}
}

int wifimodem_panel_input(uint8_t c, uint32_t now) {
	return modempanel_input(&panel, c, now);
}

// Return on Network to DNS server: the network and its addressing into the
// set-up's edited settings, whose save keeps them, and pushed to the module
// now.
static void panel_join(settings_t *to, bool (*is_saved)(void), uint32_t now) {
	const settings_t *v = &panel.values;
	if (v->wifi_ssid[0] && !modem_network_sendable(v->wifi_ssid, v->wifi_password)) {
		panel.rows.message = "Zimodem cannot take a comma or quote in the name, a quote in the password";
		return;
	}
	settings_set_wifi_ssid(to, v->wifi_ssid);
	settings_set_wifi_password(to, v->wifi_password);
	to->wifi_addressing = v->wifi_addressing;
	memcpy(to->wifi_address, v->wifi_address, sizeof to->wifi_address);
	if (!started) { // the Port changed to the modem, not saved yet
		panel.rows.message = "Kept; F10 or S saves it and restarts the board, then the modem joins it";
		return;
	}
	use_network(&modem.cfg, to);
	modem_join(&modem, now);
	wifimodem_owns_line = modem_busy(&modem);
	const bool saved = is_saved();
	panel.rows.message = v->wifi_ssid[0] ? saved ? "Joining the network"
		: "Joining the network; F10 or S saves it, leaving unsaved goes back"
		: saved ? "The module keeps its own network"
		: "The module keeps its own network; not saved yet: F10 or S saves";
}

int wifimodem_panel_tick(uint32_t now) {
	version_service();
	if (flashing) {
		snprintf(update_message, sizeof update_message, "%s%s%s: %u of %u KB; do not switch off",
			flash.chip ? espflash_chip_name(flash.chip) : "", flash.chip ? ", " : "", espflash_step_name(&flash),
			(unsigned)(flash.written / 1024), (unsigned)(flash.total / 1024));
	}
	int action = modempanel_tick(&panel, now);
	if (action != MODEMPANEL_NONE) {
		return action;
	}
	char now_shown[sizeof panel_shown];
	panel_fingerprint(now_shown, sizeof now_shown);
	return strcmp(now_shown, panel_shown) != 0 ? MODEMPANEL_REDRAW : MODEMPANEL_NONE;
}

// Whether the module was last given another network than the saved one.
static bool network_unsaved(const settings_t *saved) {
	const modem_config_t *c = &modem.cfg;
	return strcmp(c->ssid, saved->wifi_ssid) != 0 || strcmp(c->password, saved->wifi_password) != 0 ||
		c->fixed != settings_static_ip(saved) ||
		(c->fixed && memcmp(c->address, saved->wifi_address, sizeof c->address) != 0);
}

// The module keeps what it joins (Zimodem's AT&W), so one given another
// network by the panel is reset and joins the saved one again. With no
// network saved ("the module keeps its own") the module's own stays as it is.
void wifimodem_unsaved(const settings_t *saved) {
	if (!started || flashing || !network_unsaved(saved)) {
		return;
	}
	use_network(&modem.cfg, saved);
	modem.force_join = true; // the same name with another password too
	modem_start(&modem, to_ms_since_boot(get_absolute_time()));
	wifimodem_owns_line = true;
}

void wifimodem_panel_run(int action, settings_t *edited, bool (*saved)(void)) {
	uint32_t now = to_ms_since_boot(get_absolute_time());
	if (!started && action != MODEMPANEL_CANCEL && action != MODEMPANEL_JOIN) {
		panel.rows.message = "The modem starts once the Port is saved: F10 or S restarts the board";
		return;
	}
	switch (action) {
	case MODEMPANEL_JOIN:
		panel_join(edited, saved, now);
		break;
	case MODEMPANEL_RESET:
		use_network(&modem.cfg, edited); // not one dropped since
		modem_start(&modem, now);
		wifimodem_owns_line = true;
		panel.rows.message = "Resetting it; the line is the modem's until it is set up";
		break;
	case MODEMPANEL_DEFAULTS:
		use_network(&modem.cfg, edited);
		modem_factory(&modem, now);
		wifimodem_owns_line = modem_busy(&modem);
		panel.rows.message = "Its factory settings, then ours: this takes a while";
		break;
	case MODEMPANEL_UPDATE:
		if (wifimodem_owns_line) {
			panel.rows.message = "Wait for the modem's start-up first";
		} else {
			update_check();
		}
		break;
	case MODEMPANEL_FLASH:
		update_start(now);
		break;
	default:
		break;
	}
}

// ---- set-up's Line widget (bios_board.c's modem hooks, bd o62.9.4) ----
//
// The Modem panel's work, by the network the widget has as edited (saved or
// not: it keeps it in its own struct, and its save writes it).

#define NOT_STARTED "The modem is not started: it starts with the board, in the managed modem's mode once saved"
#define WRITING "Wait: its firmware is being written"

bool wifimodem_started(void) {
	return started;
}

bool wifimodem_joined(void) {
	return started && !flashing && modem_joined(&modem);
}

const char *wifimodem_problem(void) {
	return modem.problem;
}

const char *wifimodem_message(void) {
	version_service(); // after a write, the start-up's version against the file's
	return outcome ? outcome : "";
}

bool wifimodem_writing(uint32_t *done, uint32_t *total) {
	*done = flashing ? flash.written : 0;
	*total = flashing ? flash.total : 0;
	return flashing;
}

const char *wifimodem_join(const wifimodem_network_t *n) {
	if (!started) {
		return NOT_STARTED;
	}
	if (flashing) {
		return WRITING;
	}
	if (n->ssid[0] && !modem_network_sendable(n->ssid, n->password)) {
		return "Zimodem cannot take a comma or quote in the name, a quote in the password";
	}
	outcome = NULL;
	give_network(&modem.cfg, n);
	modem_join(&modem, to_ms_since_boot(get_absolute_time()));
	wifimodem_owns_line = modem_busy(&modem);
	return NULL;
}

const char *wifimodem_reset(const wifimodem_network_t *n) {
	if (!started) {
		return NOT_STARTED;
	}
	if (flashing) {
		return WRITING;
	}
	outcome = NULL;
	give_network(&modem.cfg, n);
	modem_start(&modem, to_ms_since_boot(get_absolute_time()));
	wifimodem_owns_line = true;
	return NULL;
}

const char *wifimodem_defaults(const wifimodem_network_t *n) {
	if (!started) {
		return NOT_STARTED;
	}
	if (flashing) {
		return WRITING;
	}
	outcome = NULL;
	give_network(&modem.cfg, n);
	modem_factory(&modem, to_ms_since_boot(get_absolute_time()));
	wifimodem_owns_line = modem_busy(&modem);
	return NULL;
}

bool wifimodem_update_check(char *text, size_t n) {
	if (!started) {
		snprintf(text, n, "%s", NOT_STARTED);
		return false;
	}
	if (wifimodem_owns_line) {
		snprintf(text, n, "Wait for the modem's start-up first");
		return false;
	}
	said = NULL;
	update_check();
	snprintf(text, n, "%s", panel.update_ready ? zmi_found : said ? said : "?");
	return panel.update_ready;
}

const char *wifimodem_update(void) {
	if (!started || !panel.update_ready) {
		return started ? "Look for the file first" : NOT_STARTED;
	}
	if (wifimodem_owns_line) {
		return "Wait for the modem's start-up first";
	}
	said = NULL;
	update_start(to_ms_since_boot(get_absolute_time()));
	return flashing ? NULL : said;
}

void wifimodem_put_back(const wifimodem_network_t *saved) {
	if (!started || flashing) {
		return;
	}
	const modem_config_t *c = &modem.cfg;
	if (strcmp(c->ssid, saved->ssid) == 0 && strcmp(c->password, saved->password) == 0 && c->fixed == saved->fixed &&
		(!c->fixed || memcmp(c->address, saved->address, sizeof c->address) == 0)) {
		return;
	}
	give_network(&modem.cfg, saved);
	modem.force_join = true; // the same name with another password too
	modem_start(&modem, to_ms_since_boot(get_absolute_time()));
	wifimodem_owns_line = true;
}

#else

bool wifimodem_owns_line;

void wifimodem_start(const settings_t *s, bool echo, const wifimodem_files_t *f) {
	(void)s;
	(void)echo;
	(void)f;
}

void wifimodem_poll(void) {
}

const char *wifimodem_notice(void) {
	return NULL;
}

modem_status_t wifimodem_status(void) {
	return MODEM_STATUS_NONE;
}

bool wifimodem_carrier(void) {
	return false;
}

bool wifimodem_ssh_capable(void) {
	return false;
}

void wifimodem_unsaved(const settings_t *saved) {
	(void)saved;
}

#endif
