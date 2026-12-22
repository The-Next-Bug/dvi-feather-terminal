#include "extram.h"

#if PSRAM_BANKS

#include <string.h>

#include "hardware/psram.h"

// The statics in the PSRAM (DVT_PSRAM_BSS: the SDK's .psram_uninitialised
// sections, at its start; its linker script's symbols), and what
// extram_take hands out after them, from a 4 KB boundary.
extern uint8_t __psram_start__[], __psram_load_end__[], __psram_end__[];
#define STATICS_SIZE (((size_t)(__psram_end__ - __psram_start__) + 4095u) & ~(size_t)4095u)

static size_t taken; // bytes handed out by extram_take

size_t extram_retime(void) {
	if (!psram_is_available()) {
		return 0;
	}
	// The SDK's defaults for its APS6404 (133 MHz, 8 us max select, 18 ns
	// deselect), for the clock now: divisor 4 at 400 MHz.
	if (psram_configure_params(PICO_DEFAULT_PSRAM_MAX_FREQ, PICO_DEFAULT_PSRAM_MAX_SELECT,
			PICO_DEFAULT_PSRAM_MIN_DESELECT) != PICO_OK ||
		psram_reinitialize() != PICO_OK) {
		return 0;
	}
	return psram_get_size();
}

size_t extram_size(void) {
	return psram_get_size();
}

void extram_clear(void) {
	if (psram_get_size()) {
		memset(__psram_load_end__, 0, (size_t)(__psram_end__ - __psram_load_end__));
	}
}

// Cached, writable, after the statics; NULL: none.
static uint8_t *extram_base(void) {
	// The CS1 window starts where the largest flash could end.
	return psram_get_size()
		? (uint8_t *)(XIP_BASE + flash_devinfo_size_to_bytes(FLASH_DEVINFO_SIZE_MAX)) + STATICS_SIZE
		: NULL;
}

uint8_t *extram_take(size_t size) {
	if (size > extram_left()) {
		return NULL;
	}
	uint8_t *at = extram_base() + taken;
	taken += size;
	return at;
}

size_t extram_left(void) {
	size_t size = psram_get_size();
	return size > STATICS_SIZE + taken ? size - STATICS_SIZE - taken : 0;
}

#else

void extram_clear(void) {
}

size_t extram_retime(void) {
	return 0;
}

size_t extram_size(void) {
	return 0;
}

uint8_t *extram_take(size_t size) {
	(void)size;
	return NULL;
}

size_t extram_left(void) {
	return 0;
}

#endif
