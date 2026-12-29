// The Apple Desktop Bus's two devices, a keyboard and a mouse, as Egret
// polls them (mac.h). From Apple's description of the bus (Guide to the
// Macintosh Family Hardware, 2nd edition, chapter 8).

#include <string.h>

#include "mac_adb.h"

#define NO_KEY 0xffu

enum { KEYBOARD, MOUSE, DEVICES };
static struct {
	uint8_t address, handler;
	bool srq;
} devices[DEVICES];

// Keys gone down (or up: bit 7) and not told yet.
static uint8_t queue[32];
static unsigned first, count;
static int mouse_x, mouse_y;
static bool button, told_button;
static uint8_t held[16]; // by code

// The keyboard's codes for the USB's usages, from 04h (A).
static const uint8_t codes[] = {
	0x00, 0x0b, 0x08, 0x02, 0x0e, 0x03, 0x05, 0x04, 0x22, 0x26, 0x28, 0x25, 0x2e, // A-M
	0x2d, 0x1f, 0x23, 0x0c, 0x0f, 0x01, 0x11, 0x20, 0x09, 0x0d, 0x07, 0x10, 0x06, // N-Z
	0x12, 0x13, 0x14, 0x15, 0x17, 0x16, 0x1a, 0x1c, 0x19, 0x1d, // 1-0
	0x24, 0x35, 0x33, 0x30, 0x31, // Return, Escape, Delete, Tab, space
	0x1b, 0x18, 0x21, 0x1e, 0x2a, 0x2a, 0x29, 0x27, 0x32, 0x2b, 0x2f, 0x2c, // - = [ ] \ (two) ; ' ` , . /
	0x39, // Caps Lock
	0x7a, 0x78, 0x63, 0x76, 0x60, 0x61, 0x62, 0x64, 0x65, 0x6d, 0x67, 0x6f, // F1-F12
	0x69, 0x6b, 0x71, // F13-F15: Print Screen, Scroll Lock, Pause
	0x72, 0x73, 0x74, 0x75, 0x77, 0x79, // Help (Insert), Home, Page Up, Del, End, Page Down
	0x3c, 0x3b, 0x3d, 0x3e, // right, left, down, up
	0x47, 0x4b, 0x43, 0x4e, 0x45, 0x4c, // Clear (Num Lock) / * - + Enter
	0x53, 0x54, 0x55, 0x56, 0x57, 0x58, 0x59, 0x5b, 0x5c, 0x52, 0x41, // 1-9 0 .
	0x32, // the other backslash
	0x37, // the menu key: Command
	0x7f, // power
	0x51, // = on the keypad
};
// From E0h: Control, Shift, Option (Alt), Command (GUI), left; then right.
static const uint8_t modifiers[] = {0x36, 0x38, 0x3a, 0x37, 0x7d, 0x7b, 0x7c, 0x37};

static uint8_t code_of(unsigned usage) {
	if (usage >= 0xe0u && usage < 0xe0u + sizeof modifiers) {
		return modifiers[usage - 0xe0u];
	}
	return usage >= 4u && usage - 4u < sizeof codes ? codes[usage - 4u] : NO_KEY;
}

void mac_adb_reset(void) {
	devices[KEYBOARD].address = 2;
	devices[KEYBOARD].handler = 2; // the Extended Keyboard
	devices[MOUSE].address = 3;
	devices[MOUSE].handler = 1;
	devices[KEYBOARD].srq = devices[MOUSE].srq = true;
	first = count = 0;
	mouse_x = mouse_y = 0;
	button = told_button = false;
	memset(held, 0, sizeof held);
}

void mac_key(const key_event_t *ev) {
	const uint8_t code = code_of(ev->usage);
	if (code == NO_KEY || count == sizeof queue) {
		return;
	}
	const uint8_t bit = (uint8_t)(1u << (code & 7u));
	if (ev->down == ((held[code >> 3] & bit) != 0)) {
		return; // a repeat: the Mac makes its own
	}
	held[code >> 3] ^= bit;
	queue[(first + count++) % sizeof queue] = (uint8_t)(code | (ev->down ? 0 : 0x80u));
}

void mac_mouse(int dx, int dy, bool pressed) {
	mouse_x += dx;
	mouse_y += dy;
	button = pressed;
}

static unsigned step(int *left) {
	const int n = *left > 63 ? 63 : *left < -64 ? -64 : *left;
	*left -= n;
	return (unsigned)n & 0x7fu;
}

static bool is_held(unsigned code) {
	return held[code >> 3] >> (code & 7u) & 1u;
}

static unsigned talk(unsigned d, unsigned reg, uint8_t data[8]) {
	if (reg == 3) {
		data[0] = (uint8_t)(0x40u | (devices[d].srq ? 0x20u : 0) | devices[d].address);
		data[1] = devices[d].handler;
		return 2;
	}
	if (d == KEYBOARD && reg == 0) {
		if (!count) {
			return 0;
		}
		data[0] = queue[first];
		data[1] = 0xff;
		first = (first + 1u) % sizeof queue;
		--count;
		if (count && (data[0] & 0x7fu) != 0x7fu) {
			data[1] = queue[first];
			first = (first + 1u) % sizeof queue;
			--count;
		}
		return 2;
	}
	if (d == KEYBOARD && reg == 2) { // held modifiers and the lights, 0 for on
		data[0] = (uint8_t)(0xffu ^ (is_held(0x33) ? 0x40u : 0) ^ (is_held(0x39) ? 0x20u : 0) ^
			(is_held(0x36) || is_held(0x7d) ? 0x08u : 0) ^ (is_held(0x38) || is_held(0x7b) ? 0x04u : 0) ^
			(is_held(0x3a) || is_held(0x7c) ? 0x02u : 0) ^ (is_held(0x37) ? 0x01u : 0));
		data[1] = 0xff;
		return 2;
	}
	if (d == MOUSE && reg == 0) {
		if (!mouse_x && !mouse_y && button == told_button) {
			return 0;
		}
		told_button = button;
		data[0] = (uint8_t)((button ? 0 : 0x80u) | step(&mouse_y));
		data[1] = (uint8_t)(0x80u | step(&mouse_x));
		return 2;
	}
	return 0;
}

static void listen(unsigned d, unsigned reg, const uint8_t *data, unsigned n) {
	if (reg != 3 || n < 2) {
		return;
	}
	switch (data[1]) {
	case 0xfe: // move, unless another answered at the same address
	case 0x00:
		devices[d].address = data[0] & 15u;
		if (!data[1]) {
			devices[d].srq = data[0] & 0x20u;
		}
		break;
	case 0xfd:
	case 0xff:
		break;
	default:
		if (data[1] == 1 || data[1] == 2 || (d == KEYBOARD && data[1] == 3)) {
			devices[d].handler = data[1];
		}
		break;
	}
}

unsigned mac_adb_command(uint8_t command, const uint8_t *in, unsigned in_n, uint8_t data[8], bool *there) {
	const unsigned address = command >> 4, reg = command & 3u;
	*there = false;
	if ((command & 15u) == 0) { // the bus's reset
		mac_adb_reset();
		*there = true;
		return 0;
	}
	for (unsigned d = 0; d < DEVICES; ++d) {
		if (devices[d].address != address) {
			continue;
		}
		*there = true;
		switch (command >> 2 & 3u) {
		case 3:
			return talk(d, reg, data);
		case 2:
			listen(d, reg, in, in_n);
			return 0;
		default: // flush
			if (d == KEYBOARD) {
				count = 0;
			} else {
				mouse_x = mouse_y = 0;
			}
			return 0;
		}
	}
	return 0;
}

unsigned mac_adb_poll(uint8_t *command, uint8_t data[8]) {
	for (unsigned d = 0; d < DEVICES; ++d) {
		const unsigned n = talk(d, 0, data);
		if (n) {
			*command = (uint8_t)(devices[d].address << 4 | 0x0cu);
			return n;
		}
	}
	return 0;
}
