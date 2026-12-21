# keyview (bd c0e.1.6): the platform without the terminal: video, the USB
# host and its key events, each event drawn as a line. A hardware check for
# the key events and the second program dvt_program, the cold-code split
# and the SRAM check are proven on. Its set-up installs FIRMWARE.UF2 (bd
# c0e.1.8: fwflow, fatfs, the stick), from the start screen too. Its keys go
# to the event list or its set-up (bd c0e.6.4: keyroute.c, set-up's through
# vtkeys.c and bios-ui's decoder), opened by Ctrl+Alt+Del held. In the default build while
# it is the set-up frame's test bed (user, 2026-12-17: a stale keyview.uf2
# missed a change the TRS-80 had; it was an EXTRA, bd c0e.1.9); not in the
# release ZIP (user, 2026-12-08: package.sh names its programs).
dvt_program(keyview SOURCES keyview.c keyview_bios.c keyview_storage.c COLD_CODE)
target_compile_definitions(keyview PRIVATE
  KEYVIEW_BOARD="${PICO_BOARD}"
  # Nothing prints floating point.
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
  # Its mice (usbmouse.h, bd c0e.11): their report descriptors and
  # composite devices past the keyboards' 256 bytes, their interfaces beside
  # the keyboards' (TinyUSB's sources are compiled in the program).
  CFG_TUH_ENUMERATION_BUFSIZE=1024
  CFG_TUH_HID=12
)
target_link_libraries(keyview
  dvt_bios_ui
  dvt_board
  dvt_disks
  dvt_input
  dvt_platform
  dvt_render
  dvt_rtc
  dvt_screen
  dvt_settings
  dvt_storage
  dvt_system
  dvt_term
  dvt_ui
  dvt_usb
  dvt_video
  fatfs
  hardware_dma
  hardware_flash
  hardware_i2c
  hardware_pio
  hardware_spi
  hardware_vreg
  hardware_watchdog
  pico_multicore
  pico_stdlib
  tinyusb_host
)
# The SDK's PSRAM support, which system_start's extram_retime times for the
# new clock on PSRAM boards (nothing else here uses the PSRAM).
if(PSRAM_BANKS)
  target_link_libraries(keyview hardware_psram)
endif()
