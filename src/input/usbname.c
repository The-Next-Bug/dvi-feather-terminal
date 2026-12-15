// Names of USB HID keyboard usages (page 07h, HID Usage Tables 1.5,
// section 10), for keyview's event lines and the TRS-80's keyboard page.
// Cold code: in flash.
#include "usbname.h"

#include <string.h>

// From 04h (a) to 65h (Application); the letters and digits are made from
// their usage instead.
static const char *const names_28[] = {
	"Enter", "Esc", "Backspace", "Tab", "Space", "-", "=", "[", "]", "\\", "Non-US #", ";", "'", "`", ",",
	".", "/", "CapsLock", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12",
	"PrintScreen", "ScrollLock", "Pause", "Insert", "Home", "PageUp", "Delete", "End", "PageDown", "Right",
	"Left", "Down", "Up", "NumLock", "KP /", "KP *", "KP -", "KP +", "KP Enter", "KP 1", "KP 2", "KP 3",
	"KP 4", "KP 5", "KP 6", "KP 7", "KP 8", "KP 9", "KP 0", "KP .", "Non-US \\", "Application",
};

static const char *const modifier_names[] = {
	"LCtrl", "LShift", "LAlt", "LGui", "RCtrl", "RShift", "RAlt", "RGui",
};

const char *usbname_key(uint8_t usage) {
	static char one[2];
	if (usage >= 0x04 && usage <= 0x1d) {
		one[0] = (char)('A' + usage - 0x04);
		one[1] = '\0';
		return one;
	}
	if (usage >= 0x1e && usage <= 0x27) { // 1-9, then 0
		one[0] = usage == 0x27 ? '0' : (char)('1' + usage - 0x1e);
		one[1] = '\0';
		return one;
	}
	if (usage >= 0x28 && usage < 0x28 + sizeof names_28 / sizeof names_28[0]) {
		return names_28[usage - 0x28];
	}
	if (usage >= 0xe0 && usage <= 0xe7) {
		return modifier_names[usage - 0xe0];
	}
	return "";
}

void usbname_modifiers(uint8_t modifiers, char *out, size_t size) {
	size_t n = 0;
	if (size == 0) {
		return;
	}
	out[0] = '\0';
	for (unsigned bit = 0; bit < 8; ++bit) {
		if (!(modifiers & (1u << bit))) {
			continue;
		}
		size_t len = strlen(modifier_names[bit]);
		if (n + (n ? 1 : 0) + len + 1 > size) {
			break;
		}
		if (n) {
			out[n++] = ' ';
		}
		memcpy(out + n, modifier_names[bit], len + 1);
		n += len;
	}
}
