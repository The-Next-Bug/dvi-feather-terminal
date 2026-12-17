// The Modem panel (src/ui/modempanel.c, bd xir.17.4): the TRS-80's N, over
// the board's managed modem (src/system/wifimodem.c). Moved out of
// test_setup.c when the terminal's SET-UP page went (bd o62.5.3).
#include <stddef.h>
#include <string.h>

#include "modempanel.h"
#include "font.h"
#include "palette.h"
#include "test.h"
#include "test_helpers.h"

#define FG RGB222(3, 3, 3)
#define BG RGB222(0, 0, 2)
#define BORDER RGB222(0, 3, 0)

static bool row_contains(const screen_t *s, unsigned row, const char *text) {
	char line[SCREEN_MAX_COLS + 1];
	for (unsigned c = 0; c < s->cols; ++c) {
		line[c] = (char)screen_glyph(s, c, row);
	}
	line[s->cols] = 0;
	return strstr(line, text) != NULL;
}

// The Modem panel (bd xir.17.4): the network typed (spaces too), the
// password as stars; Return on them joins, on Reset modem resets, on
// Defaults asks first; Update firmware checks, then flashes; the modem's
// state as the owner gives it.
static void test_modem_panel(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	static modempanel_t p;
	settings_t v;
	settings_defaults(&v);
	modempanel_open(&p, &v);
	CHECK_EQ(p.rows.line, MODEMPANEL_NETWORK);
	for (const char *k = "My Netx"; *k; ++k) {
		CHECK_EQ(modempanel_input(&p, (uint8_t)*k, 0), MODEMPANEL_REDRAW);
	}
	CHECK_EQ(modempanel_input(&p, 0x7f, 0), MODEMPANEL_REDRAW); // Backspace
	CHECK(strcmp(p.values.wifi_ssid, "My Net") == 0);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	CHECK_EQ(modempanel_input(&p, 'B', 0), MODEMPANEL_REDRAW);
	CHECK_EQ(p.rows.line, MODEMPANEL_PASSWORD);
	for (const char *k = "pa ss"; *k; ++k) {
		modempanel_input(&p, (uint8_t)*k, 0);
	}
	p.status = (modempanel_status_t){.state = "ready", .joined = true, .ssid = "My Net", .ip = "192.168.1.50",
		.version = "4.0.3-frankless", .rom = "rst cause:2, boot mode:(3,6)", .module = "ESP8266 (esp12f)"};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 0, "WiFi modem"));
	CHECK(row_contains(&s, 1, "  Network"));
	CHECK(row_contains(&s, 1, "My Net"));
	CHECK(row_contains(&s, 2, "> Password"));
	CHECK(row_contains(&s, 2, "*****"));
	CHECK(!row_contains(&s, 2, "pa ss"));
	CHECK(row_contains(&s, 3, "DHCP"));
	CHECK(row_contains(&s, 4, "IP address"));
	CHECK(row_contains(&s, 7, "DNS server"));
	CHECK(row_contains(&s, 10, "Update firmware"));
	CHECK(row_contains(&s, 12, "ready, on My Net, 192.168.1.50"));
	CHECK(!row_contains(&s, 12, "static"));
	CHECK(row_contains(&s, 13, "4.0.3-frankless"));
	CHECK(row_contains(&s, 13, "on ESP8266 (esp12f), boot: rst cause:2"));
	CHECK_EQ(screen_glyph(&s, 79, 13), screen_glyph(&s, 79, 12)); // the box's side kept
	CHECK(row_contains(&s, 14, "none"));
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_JOIN);
	CHECK(strcmp(p.values.wifi_password, "pa ss") == 0);
	// Starting: the step; not joined: what it is set to.
	p.status = (modempanel_status_t){.state = "finding its rate", .busy = true};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 12, "finding its rate..."));
	p.status = (modempanel_status_t){.state = "ready", .ssid = "Other", .problem = "it did not join the network"};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 12, "no network: set to Other"));
	CHECK(row_contains(&s, 14, "it did not join the network"));
	// Reset modem (Address, then the static addresses skipped under DHCP);
	// Defaults twice; moving away forgets the first.
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_ADDRESSING);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_RESET_LINE);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_RESET);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.confirm);
	CHECK(p.rows.message && strstr(p.rows.message, "Return again"));
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'A', 0); // away and back: asks again
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK(!p.confirm);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_DEFAULTS);
	// Update firmware (bd xir.17.10): Return checks the file; once the
	// owner found it good, Return again flashes it; moving off forgets it;
	// while flashing keys do nothing, Escape too.
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_UPDATE_LINE);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_UPDATE);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_UPDATE); // not checked yet: again
	p.update_ready = true;
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_FLASH);
	CHECK(!p.update_ready);
	p.update_ready = true;
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'A', 0);
	CHECK(!p.update_ready);
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	p.flashing = true;
	CHECK_EQ(modempanel_input(&p, 0x1b, 2000), MODEMPANEL_NONE);
	CHECK_EQ(modempanel_tick(&p, 3000), MODEMPANEL_NONE);
	CHECK_EQ(modempanel_input(&p, '\r', 3000), MODEMPANEL_NONE);
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, MODEMPANEL_ROWS - 2, "Writing the module"));
	p.flashing = false;
	// Down from Update firmware wraps to Network; a lone ESC cancels.
	modempanel_input(&p, 0x1b, 0);
	modempanel_input(&p, '[', 0);
	modempanel_input(&p, 'B', 0);
	CHECK_EQ(p.rows.line, MODEMPANEL_NETWORK);
	CHECK_EQ(modempanel_input(&p, 0x1b, 1000), MODEMPANEL_NONE);
	CHECK_EQ(modempanel_tick(&p, 1000 + MODEMPANEL_ESC_TIMEOUT_MS), MODEMPANEL_CANCEL);
}

static void panel_key(modempanel_t *p, uint8_t final) {
	modempanel_input(p, 0x1b, 0);
	modempanel_input(p, '[', 0);
	modempanel_input(p, final, 0);
}

static void panel_type(modempanel_t *p, const char *text) {
	for (; *text; ++text) {
		modempanel_input(p, (uint8_t)*text, 0);
	}
}

// Static addressing on the Modem panel (bd xir.17.8): Space or Left/Right
// on Address; the four rows then, digits and dots only; Return checks them
// and puts them into the values; back to DHCP keeps them.
static void test_modem_panel_static(void) {
	static screen_t s;
	screen_init(&s, 80, FG, BG);
	static modempanel_t p;
	settings_t v;
	settings_defaults(&v);
	settings_set_wifi_ssid(&v, "My Net");
	modempanel_open(&p, &v);
	panel_key(&p, 'B');
	panel_key(&p, 'B');
	CHECK_EQ(p.rows.line, MODEMPANEL_ADDRESSING);
	CHECK_EQ(modempanel_input(&p, ' ', 0), MODEMPANEL_REDRAW);
	CHECK(settings_static_ip(&p.values));
	panel_key(&p, 'C');
	CHECK(!settings_static_ip(&p.values));
	panel_key(&p, 'D');
	CHECK(settings_static_ip(&p.values));
	// Return with the addresses empty: says which, goes there.
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.rows.message && strstr(p.rows.message, "IP address"));
	CHECK_EQ(p.rows.line, MODEMPANEL_IP);
	panel_type(&p, "192.168.1.7x7"); // the x dropped
	CHECK(strcmp(p.address[SETTINGS_ADDR_IP], "192.168.1.77") == 0);
	panel_key(&p, 'B');
	panel_type(&p, "255.255.255.0");
	panel_key(&p, 'B');
	panel_type(&p, "192.168.2.1"); // not on the subnet
	panel_key(&p, 'B');
	CHECK_EQ(p.rows.line, MODEMPANEL_DNS);
	panel_type(&p, "1.1.1.1");
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.rows.message && strstr(p.rows.message, "gateway"));
	CHECK(!settings_static_ip(&v) && ipv4_is_zero(p.values.wifi_address[SETTINGS_ADDR_IP]));
	panel_key(&p, 'A');
	modempanel_input(&p, 0x7f, 0);
	modempanel_input(&p, 0x7f, 0);
	modempanel_input(&p, 0x7f, 0);
	panel_type(&p, "1.1");
	CHECK(strcmp(p.address[SETTINGS_ADDR_GATEWAY], "192.168.1.1") == 0);
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	// Both choices, as SET-UP's rows; the current one reversed.
	CHECK(row_contains(&s, 3, " DHCP   static "));
	{
		unsigned dhcp = 0, stat = 0;
		for (unsigned c = 0; c + 6 < 80; ++c) {
			if (screen_glyph(&s, c, 3) == 'D' && screen_glyph(&s, c + 1, 3) == 'H') {
				dhcp = c;
			}
			if (screen_glyph(&s, c, 3) == 's' && screen_glyph(&s, c + 1, 3) == 't') {
				stat = c;
			}
		}
		CHECK(dhcp && stat);
		uint8_t fg, bg;
		screen_colors(&s, stat, 3, &fg, &bg);
		CHECK(fg == BG && bg == FG);
		screen_colors(&s, dhcp, 3, &fg, &bg);
		CHECK(fg == FG && bg == BG);
	}
	CHECK(row_contains(&s, 4, "192.168.1.77"));
	CHECK(row_contains(&s, 5, "> Subnet mask") == false);
	CHECK(row_contains(&s, 6, "> Gateway"));
	CHECK(row_contains(&s, 6, "192.168.1.1"));
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_JOIN);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_IP][3], 77);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_MASK][2], 255);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_DNS][0], 1);
	p.status = (modempanel_status_t){.state = "ready", .joined = true, .ssid = "My Net", .ip = "192.168.1.77",
		.fixed = true};
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 12, "192.168.1.77 (static)"));
	// Opened again: the saved addresses shown; DHCP hides them and skips the rows.
	settings_t saved = p.values;
	modempanel_open(&p, &saved);
	CHECK(strcmp(p.address[SETTINGS_ADDR_MASK], "255.255.255.0") == 0);
	panel_key(&p, 'B');
	panel_key(&p, 'B');
	modempanel_input(&p, ' ', 0);
	CHECK(!settings_static_ip(&p.values));
	modempanel_draw(&p, &s, 0, FG, BG, BORDER);
	CHECK(row_contains(&s, 3, " DHCP   static "));
	CHECK(!row_contains(&s, 4, "192.168.1.77"));
	panel_key(&p, 'B');
	CHECK_EQ(p.rows.line, MODEMPANEL_RESET_LINE);
	panel_key(&p, 'A');
	CHECK_EQ(p.rows.line, MODEMPANEL_ADDRESSING);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_JOIN);
	CHECK_EQ(p.values.wifi_address[SETTINGS_ADDR_IP][3], 77); // kept for next time
	// Static without a network's name: refused, Network selected.
	settings_defaults(&v);
	v.wifi_addressing = SETTINGS_ADDRESSING_STATIC;
	memcpy(v.wifi_address, saved.wifi_address, sizeof v.wifi_address);
	modempanel_open(&p, &v);
	CHECK_EQ(modempanel_input(&p, '\r', 0), MODEMPANEL_REDRAW);
	CHECK(p.rows.message && strstr(p.rows.message, "network's name"));
	CHECK_EQ(p.rows.line, MODEMPANEL_NETWORK);
}

int main(void) {
	RUN(test_modem_panel);
	RUN(test_modem_panel_static);
	return tests_done();
}
