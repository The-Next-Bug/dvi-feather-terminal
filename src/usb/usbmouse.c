#include "usbmouse.h"

#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "tusb.h"

#include "usbkbd.h"

// Attached mice: each its own decoder (two mice's buttons say nothing
// about each other's) and where it is in switching to report protocol.
typedef enum {
	PROTO_KEEP,    // stays as it is (boot, or no boot protocol at all)
	PROTO_WANTED,  // to report protocol, once enabled and quiet
	PROTO_SENT,    // asked for; tuh_hid_set_protocol_complete_cb says
} proto_t;

static struct {
	bool used;
	bool armed; // a report asked for and not yet come
	uint8_t dev_addr, instance;
	proto_t proto;
	hidmouse_layout_t parsed; // its descriptor's layout (report protocol)
	hidmouse_t mouse;
} mice[CFG_TUH_HID];

static mouse_event_fn mouse_fn;
static void *mouse_ctx;
static bool enabled;

static uint32_t now_ms(void) {
	return to_ms_since_boot(get_absolute_time());
}

static int find(uint8_t dev_addr, uint8_t instance) {
	for (size_t i = 0; i < count_of(mice); ++i) {
		if (mice[i].used && mice[i].dev_addr == dev_addr && mice[i].instance == instance) {
			return (int)i;
		}
	}
	return -1;
}

// TinyUSB enumerates a boot mouse in boot protocol (tusb_config.h leaves
// it so, for the keyboards); one that describes its reports is switched
// to report protocol once enabled. An interface without boot protocol is
// in report protocol already, and taken if its descriptor is a mouse's.
static void mouse_mount(uint8_t dev_addr, uint8_t instance, const uint8_t *desc, uint16_t len) {
	hidmouse_layout_t parsed;
	bool described = desc && hidmouse_parse(&parsed, desc, len);
	uint8_t itf_protocol = tuh_hid_interface_protocol(dev_addr, instance);
	bool boot = itf_protocol == HID_ITF_PROTOCOL_MOUSE;
	// Every HID interface, for the USB log (a mouse not seen: what it was).
	static char line[96]; // static: the 2 KB stack
	if (described) {
		snprintf(line, sizeof line, "hid %u.%u itf %u proto %u desc %u: mouse id %u buttons %u xy %u wheel %u pan %u",
			dev_addr, instance, itf_protocol, tuh_hid_get_protocol(dev_addr, instance), len, parsed.report_id,
			parsed.buttons, parsed.x.size, parsed.wheel.size, parsed.pan.size);
	} else {
		snprintf(line, sizeof line, "hid %u.%u itf %u proto %u desc %u: %s", dev_addr, instance, itf_protocol,
			tuh_hid_get_protocol(dev_addr, instance), len, desc ? "no mouse in it" : "no descriptor");
	}
	usbkbd_log_line(line);
	if (!boot && !described) {
		return; // media keys, a gamepad, ...
	}
	for (size_t i = 0; i < count_of(mice); ++i) {
		if (mice[i].used) {
			continue;
		}
		memset(&mice[i], 0, sizeof mice[i]);
		mice[i].used = true;
		mice[i].dev_addr = dev_addr;
		mice[i].instance = instance;
		if (described) {
			mice[i].parsed = parsed;
		}
		if (described && tuh_hid_get_protocol(dev_addr, instance) == HID_PROTOCOL_REPORT) {
			hidmouse_init(&mice[i].mouse, &parsed); // no boot protocol, or left in report protocol
		} else {
			hidmouse_layout_t boot_layout;
			hidmouse_boot(&boot_layout);
			hidmouse_init(&mice[i].mouse, &boot_layout);
			mice[i].proto = described ? PROTO_WANTED : PROTO_KEEP;
		}
		usbkbd_log(described ? "mouse" : "bmouse", dev_addr);
		return;
	}
	usbkbd_log("mouse!", dev_addr); // no room: more than CFG_TUH_HID
}

static void mouse_umount(uint8_t dev_addr, uint8_t instance) {
	int i = find(dev_addr, instance);
	if (i < 0) {
		return;
	}
	usbkbd_log("mouse-", dev_addr);
	mice[i].used = false;
	if (enabled) {
		hidmouse_release(&mice[i].mouse, now_ms(), mouse_fn, mouse_ctx);
	}
}

static void mouse_report(uint8_t dev_addr, uint8_t instance, const uint8_t *report, uint16_t len) {
	int i = find(dev_addr, instance);
	if (i < 0) {
		return; // not a mouse: never asked for again
	}
	mice[i].armed = false;
	if (!enabled || mice[i].proto == PROTO_SENT) {
		return; // asked for before it stopped, or in the old protocol
	}
	hidmouse_report(&mice[i].mouse, report, len, now_ms(), mouse_fn, mouse_ctx);
	mice[i].armed = tuh_hid_receive_report(dev_addr, instance);
}

void tuh_hid_set_protocol_complete_cb(uint8_t dev_addr, uint8_t idx, uint8_t protocol) {
	int i = find(dev_addr, idx);
	if (i < 0 || mice[i].proto != PROTO_SENT) {
		return;
	}
	mice[i].proto = PROTO_KEEP;
	if (protocol == HID_PROTOCOL_REPORT) {
		hidmouse_init(&mice[i].mouse, &mice[i].parsed);
		usbkbd_log("mproto", dev_addr);
	} else {
		usbkbd_log("mproto?", dev_addr); // refused: read in boot protocol
	}
}

// While enabled: each mouse to report protocol (a control transfer, so
// only when quiet), then a report asked for.
static void mouse_poll(bool quiet) {
	if (!enabled) {
		return;
	}
	for (size_t i = 0; i < count_of(mice); ++i) {
		if (!mice[i].used || !usbkbd_device_ready(mice[i].dev_addr)) {
			continue;
		}
		if (mice[i].proto == PROTO_WANTED) {
			if (!quiet || mice[i].armed) {
				continue; // a boot report under way would be read with the new layout
			}
			uint32_t polls = usbkbd_polls_pause();
			if (tuh_hid_set_protocol(mice[i].dev_addr, mice[i].instance, HID_PROTOCOL_REPORT)) {
				mice[i].proto = PROTO_SENT;
			}
			usbkbd_polls_resume(polls);
			continue;
		}
		if (mice[i].proto == PROTO_KEEP && !mice[i].armed) {
			mice[i].armed = tuh_hid_receive_report(mice[i].dev_addr, mice[i].instance);
		}
	}
}

// The host restarts: every mouse goes, its buttons up.
static void mouse_reset(void) {
	for (size_t i = 0; i < count_of(mice); ++i) {
		if (mice[i].used && enabled) {
			hidmouse_release(&mice[i].mouse, now_ms(), mouse_fn, mouse_ctx);
		}
	}
	memset(mice, 0, sizeof mice);
}

static const usbkbd_hid_t hooks = {
	.mount = mouse_mount,
	.umount = mouse_umount,
	.report = mouse_report,
	.poll = mouse_poll,
	.reset = mouse_reset,
};

void usbmouse_init(mouse_event_fn on_mouse, void *ctx) {
	mouse_fn = on_mouse;
	mouse_ctx = ctx;
	usbkbd_other_hid(&hooks);
}

void usbmouse_enable(bool on) {
	if (enabled && !on) {
		for (size_t i = 0; i < count_of(mice); ++i) {
			if (mice[i].used) {
				hidmouse_release(&mice[i].mouse, now_ms(), mouse_fn, mouse_ctx);
			}
		}
	}
	enabled = on;
}

unsigned usbmouse_count(void) {
	unsigned n = 0;
	for (size_t i = 0; i < count_of(mice); ++i) {
		n += mice[i].used;
	}
	return n;
}
