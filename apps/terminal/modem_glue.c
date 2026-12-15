// The WiFi modem's start-up on the board (bd xir.17.2): src/modem/modem.c
// on the terminal UART and the modem's RST line, from power-on in WiFi
// modem mode (the Port setting, WIFI_MODEM builds). While it runs the line
// is its own: the terminal, CP/M's SIO2, the printer and keys leave it
// alone (modem_glue_busy). Cold: in flash (ld/).

#include "terminal.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "pico/time.h"

#include "board.h"
#include "modem_lines.h"
#include "modempanel.h"
#include "palette.h"
#include "serial.h"

#if WIFI_MODEM

#include "espflash.h"
#include "ff.h"
#include "modem.h"
#include "zmi.h"

static modem_t modem;
static bool started;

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

bool modem_glue_ssh_capable(void) {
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

static void use_network(modem_config_t *cfg, const settings_t *s) {
	snprintf(network, sizeof network, "%s", s->wifi_ssid);
	snprintf(network_password, sizeof network_password, "%s", s->wifi_password);
	cfg->ssid = network;
	cfg->password = network_password;
	cfg->fixed = settings_static_ip(s); // bd xir.17.8
	memcpy(cfg->address, s->wifi_address, sizeof cfg->address);
}

void modem_glue_start(void) {
	if (!settings_wifi(&settings)) {
		return;
	}
	modem_config_t cfg = {
		.baud = SETTINGS_MODEM_BAUD,
		.echo = settings.mode == SETTINGS_MODE_CPM, // Hayes for CP/M programs; quiet for the terminal
	};
	use_network(&cfg, &settings);
	modem_init(&modem, &io, &cfg);
	modem_start(&modem, to_ms_since_boot(get_absolute_time()));
	started = true;
	modem_owns_line = true;
}

void modem_glue_poll(void) {
	if (!modem_glue_busy()) {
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
	modem_owns_line = modem_busy(&modem);
	if (modem.state == MODEM_READY && modem.module[0]) {
		const module_t *m = module_for_name(modem.module);
		found_module = m ? m : found_module;
	}
}

const char *modem_glue_notice(void) {
	static char text[40];
	if (!modem_glue_busy()) {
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

modem_status_t modem_glue_status(void) {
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

bool modem_glue_carrier(void) {
	return started && modem_dcd();
}

// HWINFO's record (port 12): the module, what the start-up found, its
// lines. HWINFO wraps the detail; a long network name cuts the lines off.
#define PIN(n) "GP" BOARD_STR(n)
#define MODEM_LINES BOARD_UART_NAME " " BOARD_STR(BOARD_MODEM_BAUD) " RTS/CTS, DCD/DTR/RST/BOOT " \
	PIN(BOARD_MODEM_DCD_PIN) "/" BOARD_STR(BOARD_MODEM_DTR_PIN) "/" BOARD_STR(BOARD_MODEM_RST_PIN) "/" \
	BOARD_STR(BOARD_MODEM_BOOT_PIN)
size_t modem_record(uint8_t *buf) {
	char text[224]; // the longest names fit; hwinfo_record cuts to HWINFO_MAX
	uint8_t st = HWINFO_ST_PRESENT;
	const char *version = modem.version[0] ? modem.version : "?";
	const char *chip = module_text();
	switch (modem_glue_status()) {
	case MODEM_STATUS_NONE:
		snprintf(text, sizeof text, "%s: off, Port is the serial line (SET-UP); " MODEM_LINES, chip);
		return hwinfo_record(buf, HWINFO_ST_ABSENT, "WiFi modem", text);
	case MODEM_STATUS_STARTING:
		snprintf(text, sizeof text, "%s: %s; " MODEM_LINES, chip, modem_step_name(&modem));
		break;
	case MODEM_STATUS_WIFI:
		snprintf(text, sizeof text, "%s, Zimodem %s, on %s as %s%s%s; " MODEM_LINES, chip, version, modem.ssid,
			modem.ip, modem.fixed ? " (static)" : "", modem_glue_carrier() ? ", connected" : "");
		break;
	case MODEM_STATUS_NO_WIFI:
		snprintf(text, sizeof text, "%s, Zimodem %s, no network (SET-UP's Modem panel); " MODEM_LINES, chip,
			version);
		break;
	default:
		st = HWINFO_ST_NOT_FOUND;
		snprintf(text, sizeof text, "%s did not answer (SET-UP's Modem panel: Reset modem); " MODEM_LINES, chip);
		break;
	}
	return hwinfo_record(buf, st, "WiFi modem", text);
}

// ---- the module's firmware from ZIMODEM.ZMI (bd xir.17.10) ----
//
// Update firmware on the Modem panel: the file is looked for on the card,
// then the stick, read whole and checked (zmi.h: the container, the ESP
// image, the module: one the board takes, its flash) before anything is
// erased; a second Return resets the module into its ROM loader
// (espflash.h), whose chip must be the file's (bd xir.17.12: either module
// may be fitted), then writes it, a piece of the file at a time from
// modem_glue_poll; then the start-up runs and the version the module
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
static modempanel_t panel;       // SET-UP's; messages go to it also while it is closed
static bool check_version; // the start-up after a flash: compare its ATI4

static void zmi_close(void) {
	if (zmi_open) {
		f_close(&zmi_file);
		zmi_open = false;
	}
	fw_unmount(false);
}

// The file on the card ("0:"), else the stick ("1:"): open, true.
static bool zmi_find(const char **where) {
	char info[64];
	bool card = fw_mount(info, sizeof info);
	static const char *const paths[] = {"0:/" ZMI_NAME, "1:/" ZMI_NAME};
	static const char *const names[] = {"SD card", "USB stick"};
	for (unsigned v = card ? 0 : 1; v < 2; ++v) {
		if (v == 1 && !fw_stick()) {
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
	if (!zmi_find(&where)) {
		zmi_close();
		panel.rows.message = "No " ZMI_NAME " on the SD card or a USB stick";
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
		panel.rows.message = update_message;
		return;
	}
	if (res != ZMI_OK) {
		snprintf(update_message, sizeof update_message, ZMI_NAME " on the %s: %s; not used", where,
			zmi_result_text(res));
		panel.rows.message = update_message;
		return;
	}
	snprintf(zmi_version, sizeof zmi_version, "%s", r.info.version);
	zmi_image_bytes = r.info.image_bytes;
	zmi_flash_size = r.info.flash_size;
	zmi_module = m;
	snprintf(update_message, sizeof update_message, "%s: Zimodem %s for %s. Return again: write it", where,
		r.info.version, m->name); // the module's own is on the Firmware row
	panel.rows.message = update_message;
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
		panel.rows.message = ZMI_NAME " is gone";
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
	modem_owns_line = true;
	panel.flashing = true;
	panel.rows.message = update_message;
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
	panel.rows.message = update_message;
	modem_start(&modem, now); // a reset with BOOT high: whatever the flash holds runs
	modem_owns_line = true;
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
	panel.rows.message = update_message;
}

// ---- the Modem panel in SET-UP (Return on the Port row, bd xir.17.4) ----

static_assert(MODEMPANEL_ROWS <= SETUP_ROWS, "the Modem panel fits SET-UP's rows");

static void panel_status(modempanel_status_t *st) {
	*st = (modempanel_status_t){
		.state = started ? modem_step_name(&modem) : "not started",
		.busy = modem_glue_busy(),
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
	snprintf(out, size, "%s|%d|%s|%s|%s|%s|%d|%s", modem_step_name(&modem), modem_glue_busy(), modem.ip, modem.ssid,
		modem.version, modem.problem ? modem.problem : "", flashing, panel.rows.message ? panel.rows.message : "");
}

static void panel_draw(screen_t *s, unsigned top, uint8_t fg, uint8_t bg, uint8_t border) {
	panel_status(&panel.status);
	panel_fingerprint(panel_shown, sizeof panel_shown);
	modempanel_draw(&panel, s, top, fg, bg, border);
}

void modem_panel_open(const settings_t *edited) {
	modempanel_open(&panel, edited);
	if (!started) { // the Port changed to the modem, not saved yet
		panel.rows.message = "The modem starts once the Port is saved; its network can be set now";
	}
}

static int panel_input(uint8_t c, uint32_t now) {
	return modempanel_input(&panel, c, now);
}

// Return on Network to DNS server: the network and its addressing into
// SET-UP's edited settings, whose save keeps them, and pushed to the module
// now.
static void panel_join(uint32_t now) {
	const settings_t *v = &panel.values;
	settings_t *to = &setupflow.ui.values;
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
	modem_owns_line = modem_busy(&modem);
	const bool saved = !setup_changed(&setupflow.ui);
	panel.rows.message = v->wifi_ssid[0] ? saved ? "Joining the network"
		: "Joining the network; F10 or S saves it, leaving unsaved goes back"
		: saved ? "The module keeps its own network"
		: "The module keeps its own network; not saved yet: SET-UP's F10 or S saves";
}

// Each pass: what the modem or its update has come to, drawn when that
// changed.
static int panel_tick(uint32_t now) {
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
static bool network_unsaved(void) {
	const modem_config_t *c = &modem.cfg;
	return strcmp(c->ssid, settings.wifi_ssid) != 0 || strcmp(c->password, settings.wifi_password) != 0 ||
		c->fixed != settings_static_ip(&settings) ||
		(c->fixed && memcmp(c->address, settings.wifi_address, sizeof c->address) != 0);
}

// SET-UP left without saving (setupflow_config_t.modem_unsaved): the module
// keeps what it joins (Zimodem's AT&W), so one given another network by the
// panel is reset and joins the saved one again. With no network saved
// ("the module keeps its own") the module's own stays as it is.
void modem_panel_unsaved(void) {
	if (!started || flashing || !network_unsaved()) {
		return;
	}
	use_network(&modem.cfg, &settings);
	modem.force_join = true; // the same name with another password too
	modem_start(&modem, to_ms_since_boot(get_absolute_time()));
	modem_owns_line = true;
}

static void panel_run(int action) {
	uint32_t now = to_ms_since_boot(get_absolute_time());
	if (!started && action != MODEMPANEL_CANCEL && action != MODEMPANEL_JOIN) {
		panel.rows.message = "The modem starts once the Port is saved: F10 or S restarts the board";
		setupflow_draw();
		return;
	}
	switch (action) {
	case MODEMPANEL_CANCEL:
		setupflow_main(NULL);
		return;
	case MODEMPANEL_JOIN:
		panel_join(now);
		break;
	case MODEMPANEL_RESET:
		use_network(&modem.cfg, &setupflow.ui.values); // not one dropped since
		modem_start(&modem, now);
		modem_owns_line = true;
		panel.rows.message = "Resetting it; the line is the modem's until it is set up";
		break;
	case MODEMPANEL_DEFAULTS:
		use_network(&modem.cfg, &setupflow.ui.values);
		modem_factory(&modem, now);
		modem_owns_line = modem_busy(&modem);
		panel.rows.message = "Its factory settings, then ours: this takes a while";
		break;
	case MODEMPANEL_UPDATE:
		if (modem_glue_busy()) {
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
	setupflow_draw();
}

static_assert(MODEMPANEL_NONE == 0 && MODEMPANEL_REDRAW == SETUPFLOW_REDRAW, "setupflow_panel_t's actions");

const setupflow_panel_t modem_panel = {
	.rows = MODEMPANEL_ROWS, .later = UINT32_MAX, .draw = panel_draw, .input = panel_input, .tick = panel_tick,
	.run = panel_run,
};

#else

void modem_glue_start(void) {
}

const char *modem_glue_notice(void) {
	return NULL;
}

void modem_glue_poll(void) {
}

modem_status_t modem_glue_status(void) {
	return MODEM_STATUS_NONE;
}

bool modem_glue_carrier(void) {
	return false;
}

bool modem_glue_ssh_capable(void) {
	return false;
}

size_t modem_record(uint8_t *buf) {
	(void)buf;
	return 0;
}

#endif
