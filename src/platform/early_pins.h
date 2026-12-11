#ifndef EARLY_PINS_H
#define EARLY_PINS_H

// The board's pins that must be set before anything else (bd c0e.3):
// the PSRAM's chip select held high on boards whose PSRAM this build does
// not use (it shares the QSPI bus with the flash), and the USB port's 5 V
// switched on (BOARD_USB_VBUS_EN_PIN; on the PicoTop also the HDMI +5V,
// which some monitors want before they look at the signal). First thing
// in main(), before video_init or hstx_dvi_init: system_start calls it,
// and hstx_test, which brings up only the video.
void early_pins_init(void);

#endif
