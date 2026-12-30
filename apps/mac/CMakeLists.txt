# mac (bd isx.4): a Macintosh LC (src/mac) in the platform's shell; maclc.c is
# the portable part, the harness has it too. On boards with PSRAM only: its
# memory is there. Its ROM is Apple's and not in here: the user puts it on the
# card. In development, so not in the default build (EXTRA):
# PROGRAMS=mac scripts/build.sh; not in the release.
dvt_program(mac SOURCES main.c maclc.c line_glue.c ../letni-pc/stage.c COLD_CODE EXTRA REQUIRES PSRAM TEXT_CELLS)
if(NOT TARGET mac)
  return()
endif()
target_include_directories(mac PRIVATE ../letni-pc)
target_compile_definitions(mac PRIVATE
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
  # Its mouse (usbmouse.h), as letni-pc's.
  CFG_TUH_ENUMERATION_BUFSIZE=1024
  CFG_TUH_HID=12
)
target_link_libraries(mac
  dvt_mac
  dvt_bios_ui
  dvt_board
  dvt_disks
  dvt_gfx
  dvt_input
  dvt_platform
  dvt_render
  dvt_rtc
  dvt_screen
  dvt_settings
  dvt_sound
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
  hardware_psram
  hardware_spi
  hardware_uart
  hardware_vreg
  hardware_watchdog
  hardware_xip_cache
  pico_multicore
  pico_stdlib
  tinyusb_host
)
