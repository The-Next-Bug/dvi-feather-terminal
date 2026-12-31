#ifndef MODEM_H
#define MODEM_H

// The WiFi modem's start-up (bd xir.17.2; guide: terminal/wifi-modem.md): reset
// the module, find it on the line (its ROM's boot text at 74880, then the
// link rate, else a scan of the rates), move it to the link rate, give it
// the settings the firmware needs (the profile) and the network (its
// address from DHCP or static, bd xir.17.8), save them
// in the module only when something changed, then ask its version (ATI4)
// and the module our build is for (ATI13). Portable C, host-tested
// against a fake Zimodem (test_modem); apps/terminal/modem_glue.c runs it.
//
// The modem is our Zimodem build (lib/zimodem). While it starts the line is
// the driver's: what arrives goes to modem_feed, nothing else sends.
//
// Zimodem in the Frankless build joins its saved network at boot before it
// says anything, for up to 30 s (WIFI_CONNECT_TRIES), so silence is not a
// wrong rate: noise is (a module talking at another rate: bytes that are
// not text). The driver waits at the link rate, probing, until an OK, noise
// (then it scans the other rates at once) or MODEM_JOIN_WAIT_MS of silence
// (then it scans too); a scan that finds nothing resets the module again.
//
// A link rate over safe_baud is tried, not trusted (bd 878): an older Zimodem
// refuses it (ATB: ERROR), and a line may not carry it. It counts once
// MODEM_TESTS long answers came whole; else the module is reset and set up at
// safe_baud. Nothing is saved in the module before that.
//
// Static addressing is Zimodem's own: ATW"ssid,password,ip,dns,gateway,mask"
// sets it, AT&W saves it, ATI9 reports it (the SSID, then the four
// addresses when static). ATW without them clears it, but the ESP's
// station keeps the static address until it restarts (the ESP8266 core
// starts DHCP again only through WiFi.config), so going back to DHCP
// resets the module after the save, once.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MODEM_ROM_BAUD 74880
#define MODEM_RESET_MS 20        // RST held low
#define MODEM_ROM_MS 300         // the ROM's boot text, at 74880
#define MODEM_BOOT_WAIT_MS 2000  // at the link rate: AT every 500 ms this long, then every MODEM_PROBE_MS
#define MODEM_NOISE 4            // bytes that are not text: the module is at another rate
#define MODEM_SCAN_MS 300        // each rate of the scan
#define MODEM_JOIN_WAIT_MS 35000 // silence at the link rate: Zimodem may be joining its network
#define MODEM_PROBE_MS 2000
#define MODEM_REPLY_MS 2000      // a command's OK
#define MODEM_WIFI_MS 40000      // ATW: Zimodem tries the network for up to 30 s
#define MODEM_TESTS 10           // ATI5s at a fast rate, each answered whole
#define MODEM_ATTEMPTS 2         // resets before giving up
#define MODEM_FACTORY_MS 1500    // after AT&F (Zimodem drops its network, reloads at 115200) before the reset

#define MODEM_LINE_MAX 255   // ATI5's line is the longest
#define MODEM_ROM_MAX 79     // the ROM's lines kept: "rst cause:2, boot mode:(3,6)"
#define MODEM_VERSION_MAX 23
#define MODEM_SSID_MAX 32
#define MODEM_IP_MAX 15
#define MODEM_MODULE_MAX 15

// A static set-up's addresses, in this order (settings.h's SETTINGS_ADDR_*).
#define MODEM_ADDRESSES 4
#define MODEM_ADDR_IP 0
#define MODEM_ADDR_MASK 1
#define MODEM_ADDR_GATEWAY 2
#define MODEM_ADDR_DNS 3

typedef struct {
	void *ctx;
	void (*hold_reset)(void *ctx, bool hold); // RST: true = held low
	void (*set_baud)(void *ctx, unsigned baud);
	void (*send)(void *ctx, const char *text); // queued to the line
	bool (*tx_drained)(void *ctx);             // everything queued is out
} modem_io_t;

typedef struct {
	unsigned baud;         // the link rate wanted
	unsigned safe_baud;    // the one to go back to when a faster one fails (BOARD_MODEM_BAUD); 0: none
	bool echo;             // command echo: off for terminal mode, on (Hayes) for CP/M
	const char *ssid;      // the network to join; "" leaves the module's own
	const char *password;
	bool fixed;            // a static address (with an ssid only): address[] ...
	uint8_t address[MODEM_ADDRESSES][4]; // ... MODEM_ADDR_*; else DHCP
} modem_config_t;

typedef enum {
	MODEM_OFF,      // not started
	MODEM_STARTING, // the line is the driver's
	MODEM_READY,    // answering at the link rate, set up
	MODEM_FAILED,   // no answer at any rate after MODEM_ATTEMPTS resets
} modem_state_t;

typedef struct {
	modem_io_t io;
	modem_config_t cfg;
	modem_state_t state;
	uint8_t step;     // within MODEM_STARTING (modem.c)
	uint8_t attempt;  // resets so far
	uint8_t scan;     // index into the scan's rates
	uint8_t noise;    // bytes that were not text, at this rate
	bool replied;     // the awaited OK (or READY.) came
	bool failed;      // ... or ERROR
	bool changed;     // the module's settings changed: AT&W at the end
	bool join_tried;  // ATW sent in this attempt
	bool force_join;  // ATW even if the module is on the network (its password changed)
	bool dhcp_reset;  // back to DHCP: reset after the save (once per modem_start)
	bool dhcp_reset_done;
	uint8_t lines;    // ATI9's lines so far
	uint8_t got[5][4]; // ... each as an address, if it is one
	uint8_t got_ok;   // ... bit n: line n is one
	uint32_t since;   // when the step began
	uint32_t probed;  // when AT was last sent while waiting
	unsigned baud;    // the rate we are at
	unsigned link;    // the one to be at: cfg.baud, or safe_baud once that failed
	uint8_t tests;    // of a fast rate: answers still to come
	uint32_t booted;  // when RST was let go
	const char *command; // what was sent (its echo is not a reply)
	char cmd[MODEM_LINE_MAX + 1]; // the last command issued
	char line[MODEM_LINE_MAX + 1];
	size_t len;
	char info[MODEM_LINE_MAX + 1]; // the last line that was not OK/ERROR/the echo
	// What the start-up learned, for set-up, HWINFO and the status line.
	char rom[MODEM_ROM_MAX + 1];         // the ROM's reset cause and boot mode
	char version[MODEM_VERSION_MAX + 1]; // ATI4
	char ssid[MODEM_SSID_MAX + 1];       // ATI9: the network it is set to
	bool fixed;                          // ATI9: it has a static address ...
	uint8_t address[MODEM_ADDRESSES][4]; // ... these (MODEM_ADDR_*)
	char ip[MODEM_IP_MAX + 1];           // ATI2: "0.0.0.0" when not joined
	char module[MODEM_MODULE_MAX + 1];   // ATI13: "esp12f", "xhc3f" (bd xir.17.12.3); empty: an older build
	const char *problem;                 // the last thing that went wrong, or NULL
} modem_t;

void modem_init(modem_t *m, const modem_io_t *io, const modem_config_t *cfg);

// Reset the module and set it up again (from any state).
void modem_start(modem_t *m, uint32_t now_ms);

// A byte from the line, while MODEM_STARTING.
void modem_feed(modem_t *m, uint8_t c, uint32_t now_ms);

// Bytes the UART refused (framing errors and the like), while MODEM_STARTING:
// a module at another rate, as bytes that are not text are.
void modem_errors(modem_t *m, uint32_t n);

// Call regularly (the main loop): the timeouts and the next step.
void modem_poll(modem_t *m, uint32_t now_ms);

// The network changed (cfg's ssid and password, which point at the
// owner's text, and its addressing, set by the owner, are as wanted now):
// ATW, even if the module is on that network, then AT&W (and a reset when
// it leaves a static address for DHCP). A module that is not ready is
// started over.
void modem_join(modem_t *m, uint32_t now_ms);

// The module's factory settings (AT&F: no network, 115200, Zimodem's
// defaults), then the start-up from the reset, which gives it ours. A
// module that is not ready is only started over.
void modem_factory(modem_t *m, uint32_t now_ms);

// The line belongs to the start-up.
static inline bool modem_busy(const modem_t *m) {
	return m->state == MODEM_STARTING;
}

// Whether the module has an address (joined a network).
bool modem_joined(const modem_t *m);

// A short description of where the start-up is, for the status line and
// the panel ("resetting", "starting", "finding its rate", "joining the
// network", "setting it up", "ready", "no answer", ...).
const char *modem_step_name(const modem_t *m);

// Whether the network's name and password can be put in an ATW command:
// Zimodem splits them at the first comma and ends the text at a quote.
bool modem_network_sendable(const char *ssid, const char *password);

#endif
