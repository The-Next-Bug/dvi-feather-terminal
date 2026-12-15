#ifndef TRS80_TYPING_H
#define TRS80_TYPING_H

// A USB keyboard at the TRS-80, for its tests.

#include <ctype.h>

#include "trs80.h"

static uint8_t modifiers;

static inline void event(uint8_t usage, bool down) {
	if (usage >= HIDKEYS_LEFT_CTRL) {
		const uint8_t bit = (uint8_t)(1u << (usage - HIDKEYS_LEFT_CTRL));
		modifiers = down ? modifiers | bit : modifiers & (uint8_t)~bit;
	}
	trs80_key(NULL, &(key_event_t){.usage = usage, .down = down, .modifiers = modifiers});
}

#define SHIFT 0xe1

// The US keyboard's characters.
static inline uint8_t usage_of(char c, bool *shift) {
	static const char plain[] = "1234567890\n\x1b\b\t -=[]\\\0;'`,./";
	static const char shifted[] = "!@#$%^&*()\0\0\0\0\0_+{}|\0:\"~<>?";
	*shift = false;
	if (isalpha((unsigned char)c)) {
		*shift = isupper((unsigned char)c);
		return (uint8_t)(0x04 + toupper((unsigned char)c) - 'A');
	}
	for (unsigned i = 0; i < sizeof plain - 1; ++i) {
		if (plain[i] == c) {
			return (uint8_t)(0x1e + i);
		}
		if (shifted[i] == c) {
			*shift = true;
			return (uint8_t)(0x1e + i);
		}
	}
	return 0;
}

#endif
