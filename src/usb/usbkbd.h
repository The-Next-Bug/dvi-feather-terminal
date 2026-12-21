#ifndef USBKBD_H
#define USBKBD_H

// USB keyboards on the native USB port (TinyUSB host, boot protocol). Its
// one output is key events (hidkeys.h: a usage going down or up), which the
// program turns into what it needs (the terminal: src/term/vtkeys.c). Runs
// on core 0 from the main loop.
//
// The port must be powered: in host mode the board does not switch 5 V onto
// the USB connector's VBUS itself (see README, "USB keyboard").

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "hidkeys.h"

// Start the USB host. Every key down and up on every keyboard is passed to
// on_key (with ctx), from inside the USB stack (usbkbd_poll, or a USB
// stick's transfer running it); when a keyboard goes, an up for each key
// it still held.
void usbkbd_init(key_event_fn on_key, void *ctx);

// The lock LEDs (HIDKEYS_LED_*) for every keyboard: sent from usbkbd_poll
// once nothing is being set up, and to each keyboard that attaches.
void usbkbd_set_leds(uint8_t leds);

// Run the USB host stack. Call often from the main loop.
void usbkbd_poll(void);

// Keyboards (HID boot keyboard interfaces) currently attached.
unsigned usbkbd_count(void);

// Whether TinyUSB has finished setting up the device at dev_addr (for
// usbmsc_devices).
bool usbkbd_device_ready(uint8_t dev_addr);

// A short log of USB host events for the debug status line (the keyboard
// may be what stopped working): what (a short static name) for device
// dev. A repeat of the last event only bumps its count and time.
void usbkbd_log(const char *what, uint8_t dev);

// The last few events, oldest first, as " 123s name2 ..." (seconds since
// boot, the name, the device address, xN for repeats).
void usbkbd_log_text(char *out, size_t size);

// The same events and TinyUSB's own error messages as text for a file (the
// SD card's USBLOG.TXT): "12.345 name 2" CR LF lines, the time since boot
// in seconds. n bytes are waiting at the returned pointer; lost: some did
// not fit since the last usbkbd_log_done. Main loop only, outside FatFs:
// the text keeps growing past n meanwhile (TinyUSB's interrupt handler).
const char *usbkbd_log_pending(size_t *n, bool *lost);
// Drop the first n bytes, once written.
void usbkbd_log_done(size_t n);
// At start-up, before anything is logged: keep the text a crash's reboot
// left unwritten (keep, and it is intact), else start empty.
void usbkbd_log_restore(bool keep);
// One line of text for the file (not the status line's events).
void usbkbd_log_line(const char *line);

// Pause the controller's own interrupt endpoint polls (hub, keyboards)
// around a transfer on EPX (a USB stick's commands): one started during a
// poll was lost (bd xv0). Takes ~2 ms; returns what to resume.
uint32_t usbkbd_polls_pause(void);
void usbkbd_polls_resume(uint32_t saved);

// USB host restarts since power-on: every device goes and the one on the
// port is set up again. usbkbd_poll restarts by itself when the host looks
// stuck (a device being set up for over 20 s, or the hub not answering).
unsigned usbkbd_resets(void);
// Devices refused since power-on (past tusb_config.h's limits: their hub
// port turned off, bd rsu); *hub and *port say where the last one was.
unsigned usbkbd_refused(uint8_t *hub, uint8_t *port);
// Have usbkbd_poll restart the host (from inside FatFs or a callback,
// where it cannot be done at once); one soon after the last waits a while.
void usbkbd_request_reset(const char *why);
bool usbkbd_reset_pending(void);
// HID interfaces other than boot keyboards (usbmouse.c): what usbkbd.c's
// TinyUSB callbacks pass on, set by a program that wants them (a library
// whose own module is never linked otherwise, so the terminal's USB host
// stays as it is). mount, umount and report come from inside TinyUSB and
// must not start a control transfer; poll comes from usbkbd_poll, quiet if
// no device is being set up (when a control transfer may be sent); reset
// when the host restarts (every interface is gone, umount or not).
typedef struct {
	void (*mount)(uint8_t dev_addr, uint8_t instance, const uint8_t *desc, uint16_t len);
	void (*umount)(uint8_t dev_addr, uint8_t instance);
	// A report from an interface the keyboards do not have: the hook asks
	// for the next itself, if it wants one.
	void (*report)(uint8_t dev_addr, uint8_t instance, const uint8_t *report, uint16_t len);
	void (*poll)(bool quiet);
	void (*reset)(void);
} usbkbd_hid_t;
void usbkbd_other_hid(const usbkbd_hid_t *hid);

// A data sequence error since the last call (a packet the controller
// should not have taken: the transfer under way is not to be trusted, if
// it ever finishes)? Then the host restart is requested.
bool usbkbd_data_seq_error(void);

#endif
