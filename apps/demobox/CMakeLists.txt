# demobox (bd c0e.10.3): a made-up machine (demobox.c, portable: the tests
# build it too) in the platform's shell, for development: its disks, reset,
# cold boot and the screen for a missing ROM on a board, with set-up (its
# Storage and Machine tabs, bd o62.12.1). Not in the default
# build (EXTRA): PROGRAMS=demobox scripts/build.sh; not in the release ZIP.
# Its ROMs, to be copied to /DEMOBOX on a card, go in
# build/<target>/demobox-roms (rom_gen.py).
find_package(Python3 REQUIRED COMPONENTS Interpreter)
dvt_program(demobox SOURCES main.c demobox.c COLD_CODE EXTRA)
add_custom_command(TARGET demobox POST_BUILD
  COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/rom_gen.py ${CMAKE_BINARY_DIR}/demobox-roms
  VERBATIM)
target_compile_definitions(demobox PRIVATE
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
)
target_link_libraries(demobox
  dvt_bios_ui
  dvt_board
  dvt_disks
  dvt_gfx
  dvt_input
  dvt_platform
  dvt_render
  dvt_rtc
  dvt_runner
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
  hardware_spi
  hardware_vreg
  hardware_watchdog
  pico_multicore
  pico_stdlib
  tinyusb_host
)
# As gfxtest: system_start times the PSRAM for the new clock.
if(PSRAM_BANKS)
  target_link_libraries(demobox hardware_psram)
endif()
