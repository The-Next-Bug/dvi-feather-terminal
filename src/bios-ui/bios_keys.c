#include "bios_keys.h"

void bios_keys_reset(bios_keys_t *k) {
	k->state = 0;
	k->param = 0;
	k->more = false;
}

// The key a sequence's final byte (and first parameter, for ~) names.
static bios_key_t final_key(uint8_t final, uint8_t param) {
	switch (final) {
	case 'A':
		return BIOS_KEY_UP;
	case 'B':
		return BIOS_KEY_DOWN;
	case 'C':
		return BIOS_KEY_RIGHT;
	case 'D':
		return BIOS_KEY_LEFT;
	case 'H':
		return BIOS_KEY_HOME;
	case 'F':
		return BIOS_KEY_END;
	case 'Z':
		return BIOS_KEY_BACKTAB;
	case 'P':
		return BIOS_KEY_F1;
	case '~':
		switch (param) {
		case 1:
		case 7:
			return BIOS_KEY_HOME;
		case 2:
			return BIOS_KEY_INSERT;
		case 3:
			return BIOS_KEY_DELETE;
		case 4:
		case 8:
			return BIOS_KEY_END;
		case 5:
			return BIOS_KEY_PAGE_UP;
		case 6:
			return BIOS_KEY_PAGE_DOWN;
		case 11:
			return BIOS_KEY_F1;
		case 20:
			return BIOS_KEY_F9;
		case 21:
			return BIOS_KEY_F10;
		default:
			return BIOS_KEY_OTHER;
		}
	default:
		return BIOS_KEY_OTHER;
	}
}

bios_key_t bios_keys_input(bios_keys_t *k, uint8_t c, uint32_t now_ms) {
	if (k->state == 1) {
		if (c == '[' || c == 'O') {
			k->state = 2;
			k->param = 0;
			k->more = false;
			return BIOS_KEY_NONE;
		}
		k->state = 0;
		return BIOS_KEY_ESCAPE; // ESC and something else: the Escape key, or Alt+key
	}
	if (k->state == 2) {
		// Parameters (ESC [ 2 ~, ESC [ 1 ; 5 A) up to the final byte.
		if (c >= 0x40 && c <= 0x7e) {
			k->state = 0;
			return final_key(c, k->param);
		}
		if (c >= '0' && c <= '9' && !k->more) {
			unsigned v = k->param * 10u + (unsigned)(c - '0');
			k->param = (uint8_t)(v > 255 ? 255 : v);
		} else if (c == ';') {
			k->more = true; // only the first parameter counts
		}
		return BIOS_KEY_NONE;
	}
	if (c == 0x1b) {
		k->state = 1;
		k->esc_ms = now_ms;
		return BIOS_KEY_NONE;
	}
	return BIOS_KEY_BYTE;
}

bool bios_keys_tick(bios_keys_t *k, uint32_t now_ms) {
	if (k->state == 1 && now_ms - k->esc_ms >= BIOS_ESC_TIMEOUT_MS) {
		k->state = 0;
		return true;
	}
	return false;
}
