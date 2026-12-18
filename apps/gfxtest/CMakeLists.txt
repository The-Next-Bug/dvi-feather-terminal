# gfxtest (bd c0e.4.5): the scanout engine's guest pictures on a board,
# test pages through the composers of src/gfx (packed pixels: CGA, Tandy,
# VGA mode 13h; character cells: PC text; lines: Mystify), with the status
# line and set-up (bios-ui's frame, bd o62.11) as text rows over them. Its
# set-up, also from the start screen, installs FIRMWARE.UF2 (fwflow), the way
# back to the terminal without a PC. Not in the default build (EXTRA):
# PROGRAMS=gfxtest scripts/build.sh; not in the release ZIP.
dvt_program(gfxtest SOURCES gfxtest.c mystify.c COLD_CODE EXTRA)
target_compile_definitions(gfxtest PRIVATE
  GFXTEST_BOARD="${PICO_BOARD}"
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
)
target_link_libraries(gfxtest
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
  target_link_libraries(gfxtest hardware_psram)
endif()
