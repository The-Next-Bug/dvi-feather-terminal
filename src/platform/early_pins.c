#include "early_pins.h"

#include "board.h"
#include "hardware/gpio.h"

static inline void output_pin(unsigned pin, bool level) {
	gpio_init(pin);
	gpio_put(pin, level);
	gpio_set_dir(pin, GPIO_OUT);
}

void early_pins_init(void) {
#if defined(BOARD_PSRAM_CS_PIN) && !PSRAM_BANKS
	// The PSRAM's CE pull-up against the pad's reset pull-down leaves CE
	// barely above its input-high level, so drive it high: nothing uses
	// the PSRAM in this build (PSRAM_BANKS builds leave the pin to the
	// SDK's PSRAM setup, XIP_CS1).
	output_pin(BOARD_PSRAM_CS_PIN, 1);
#endif
#ifdef BOARD_USB_VBUS_EN_PIN
	// The RP2350 cannot supply the port's 5 V: the board switches it (bd gy1).
	output_pin(BOARD_USB_VBUS_EN_PIN, BOARD_USB_VBUS_EN_LEVEL);
#endif
}
