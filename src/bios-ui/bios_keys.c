#include "bios_keys.h"

void panel_keys_reset(panel_keys_t *k) {
	k->state = 0;
	k->param = 0;
	k->more = false;
}

// The key a sequence's final byte (and first parameter, for ~) names.
static panel_key_t final_key(uint8_t final, uint8_t param) {
	switch (final) {
	case 'A':
		return PANEL_KEY_UP;
	case 'B':
		return PANEL_KEY_DOWN;
	case 'C':
		return PANEL_KEY_RIGHT;
	case 'D':
		return PANEL_KEY_LEFT;
	case 'H':
		return PANEL_KEY_HOME;
	case 'F':
		return PANEL_KEY_END;
	case 'Z':
		return PANEL_KEY_BACKTAB;
	case 'P':
		return PANEL_KEY_F1;
	case '~':
		switch (param) {
		case 1:
		case 7:
			return PANEL_KEY_HOME;
		case 2:
			return PANEL_KEY_INSERT;
		case 3:
			return PANEL_KEY_DELETE;
		case 4:
		case 8:
			return PANEL_KEY_END;
		case 5:
			return PANEL_KEY_PAGE_UP;
		case 6:
			return PANEL_KEY_PAGE_DOWN;
		case 11:
			return PANEL_KEY_F1;
		case 20:
			return PANEL_KEY_F9;
		case 21:
			return PANEL_KEY_F10;
		default:
			return PANEL_KEY_OTHER;
		}
	default:
		return PANEL_KEY_OTHER;
	}
}

panel_key_t panel_keys_input(panel_keys_t *k, uint8_t c, uint32_t now_ms) {
	if (k->state == 1) {
		if (c == '[' || c == 'O') {
			k->state = 2;
			k->param = 0;
			k->more = false;
			return PANEL_KEY_NONE;
		}
		k->state = 0;
		return PANEL_KEY_ESCAPE; // ESC and something else: the Escape key, or Alt+key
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
		return PANEL_KEY_NONE;
	}
	if (c == 0x1b) {
		k->state = 1;
		k->esc_ms = now_ms;
		return PANEL_KEY_NONE;
	}
	return PANEL_KEY_BYTE;
}

bool panel_keys_tick(panel_keys_t *k, uint32_t now_ms) {
	if (k->state == 1 && now_ms - k->esc_ms >= PANEL_ESC_TIMEOUT_MS) {
		k->state = 0;
		return true;
	}
	return false;
}
