#ifndef USBMOUSE_H
#define USBMOUSE_H

// USB mice on the native USB port (bd c0e.11), beside usbkbd.c's
// keyboards: their one output is mouse events (hidmouse.h: the motion, the
// wheel and every button after each report), which the program turns into
// what it needs (keyview: a pointer; a guest machine: its own mouse, PS/2
// or a Mac's). Runs on core 0 from the main loop, inside usbkbd_poll.
//
// Only programs that call usbmouse_init link it: the terminal's USB host
// is as it was without it. A mouse is not polled until usbmouse_enable,
// which also puts each one that describes its reports in report protocol
// (sent from usbkbd_poll once no device is being set up), for the wheel
// and buttons past the third; one whose descriptor TinyUSB could not
// fetch, or hidmouse_parse not read, stays in boot protocol.
//
// tusb_config.h's limits suit keyboards: a program reading mice raises
// CFG_TUH_ENUMERATION_BUFSIZE (report descriptors, and a composite
// device's configuration descriptor, past 256 bytes) and CFG_TUH_HID (a
// trackball's several interfaces beside a keyboard's) for itself, as
// keyview's CMakeLists.txt does. Every HID interface it sees is logged
// (the USB log's text: "hid" lines).

#include <stdbool.h>

#include "hidmouse.h"

// Before usbkbd_init, so the mice attached at power-on are seen: their
// events go to on_mouse (with ctx), from inside the USB stack, once
// enabled.
void usbmouse_init(mouse_event_fn on_mouse, void *ctx);

// Poll the mice (on) or stop (an event releasing what each held; any
// report still under way is dropped).
void usbmouse_enable(bool on);

// Mice (HID interfaces with a mouse's reports) currently attached.
unsigned usbmouse_count(void);

#endif
