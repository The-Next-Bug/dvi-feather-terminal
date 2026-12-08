#include "hidkeys.h"

#include <string.h>

static bool held(const uint8_t *keys, uint8_t usage) {
	for (int i = 0; i < HIDKEYS_REPORT_KEYS; ++i) {
		if (keys[i] == usage) {
			return true;
		}
	}
	return false;
}

// A key slot's usage, or 0 if it names no key.
static uint8_t key_in(const uint8_t *keys, int i) {
	uint8_t usage = keys[i];
	if (usage < HIDKEYS_FIRST_KEY || (usage >= HIDKEYS_LEFT_CTRL && usage <= HIDKEYS_RIGHT_GUI)) {
		return 0;
	}
	// A key in two slots (a broken report) counts once.
	for (int j = 0; j < i; ++j) {
		if (keys[j] == usage) {
			return 0;
		}
	}
	return usage;
}

static void emit(key_event_fn fn, void *ctx, uint8_t usage, bool down, uint8_t modifiers, uint32_t now_ms) {
	key_event_t ev = {.usage = usage, .down = down, .modifiers = modifiers, .time_ms = now_ms};
	fn(ctx, &ev);
}

// Modifier bits from h's to want, one event a bit.
static void modifiers_to(hidkeys_t *h, uint8_t want, uint32_t now_ms, key_event_fn fn, void *ctx) {
	for (int bit = 0; bit < 8; ++bit) {
		uint8_t m = (uint8_t)(1u << bit);
		if ((h->modifiers ^ want) & m) {
			h->modifiers ^= m;
			emit(fn, ctx, (uint8_t)(HIDKEYS_LEFT_CTRL + bit), (want & m) != 0, h->modifiers, now_ms);
		}
	}
}

void hidkeys_init(hidkeys_t *h) {
	memset(h, 0, sizeof *h);
}

void hidkeys_report(hidkeys_t *h, const uint8_t report[8], uint32_t now_ms, key_event_fn fn, void *ctx) {
	const uint8_t *keys = report + 2;
	// Too many keys down: the keyboard reports ErrorRollOver in every slot
	// and the previous state stands.
	if (keys[0] == HIDKEYS_ERROR_ROLLOVER) {
		return;
	}
	modifiers_to(h, report[0], now_ms, fn, ctx);
	uint8_t now_held[HIDKEYS_REPORT_KEYS];
	for (int i = 0; i < HIDKEYS_REPORT_KEYS; ++i) {
		now_held[i] = key_in(keys, i);
	}
	for (int i = 0; i < HIDKEYS_REPORT_KEYS; ++i) {
		if (h->keys[i] && !held(now_held, h->keys[i])) {
			emit(fn, ctx, h->keys[i], false, h->modifiers, now_ms);
		}
	}
	uint8_t was[HIDKEYS_REPORT_KEYS];
	memcpy(was, h->keys, sizeof was);
	memcpy(h->keys, now_held, sizeof h->keys);
	for (int i = 0; i < HIDKEYS_REPORT_KEYS; ++i) {
		if (now_held[i] && !held(was, now_held[i])) {
			emit(fn, ctx, now_held[i], true, h->modifiers, now_ms);
		}
	}
}

void hidkeys_release(hidkeys_t *h, uint32_t now_ms, key_event_fn fn, void *ctx) {
	modifiers_to(h, 0, now_ms, fn, ctx);
	for (int i = 0; i < HIDKEYS_REPORT_KEYS; ++i) {
		if (h->keys[i]) {
			uint8_t usage = h->keys[i];
			h->keys[i] = 0;
			emit(fn, ctx, usage, false, 0, now_ms);
		}
	}
}
