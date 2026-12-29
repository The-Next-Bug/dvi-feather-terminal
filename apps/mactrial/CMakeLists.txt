# mactrial (bd isx.1): how fast Musashi's 68000 and 68020 (src/mac) run on a
# board, with a Mac LC's memory in the PSRAM and its picture, 640x480 of 256
# colors, streamed from there by letni-pc's stage.c. Not in the default build
# (EXTRA): PROGRAMS=mactrial TARGET=frankless scripts/build.sh; not in the
# release ZIP. CMAKE_ARGS=-DM68K_OPCODES_IN_PSRAM=OFF for the other place of
# the opcodes' table.
dvt_program(mactrial SOURCES main.c ../letni-pc/stage.c COLD_CODE EXTRA REQUIRES PSRAM TEXT_CELLS)
if(NOT TARGET mactrial)
  return()
endif()
target_include_directories(mactrial PRIVATE ../letni-pc)
target_compile_definitions(mactrial PRIVATE
  LETNIPC_STAGE_STATS=1
  M68K_OPCODES_IN_PSRAM=$<BOOL:${M68K_OPCODES_IN_PSRAM}>
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
)
target_link_libraries(mactrial
  dvt_m68k_bench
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
  hardware_psram
  hardware_spi
  hardware_vreg
  hardware_watchdog
  hardware_xip_cache
  pico_multicore
  pico_stdlib
  tinyusb_host
)
