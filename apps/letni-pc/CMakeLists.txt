# letni-pc (bd adn.4): an AT-class PC (src/pc: Tiny386's CPU, SeaBIOS) in
# the platform's shell; letnipc.c is the portable part, the harness has it
# too. On boards with PSRAM only: the guest's memory is there. Its ROMs
# (BIOS.BIN and VGABIOS.BIN, built from lib/seabios by
# src/pc/seabios/build.sh) are in the firmware (dvt_pc_disks), which
# installs them in /LETNIPC on the card, where its disk image goes too. In the release as dvi-letni-pc-<version>.zip.
#
# The name has nothing to do with Lenti, the town in Zala County, Hungary:
# it was started in winter by someone who doesn't speak a word of Polish.
dvt_program(letni-pc SOURCES main.c letnipc.c letnipc_install.c stage.c COLD_CODE REQUIRES PSRAM TEXT_CELLS)
if(NOT TARGET letni-pc)
  return()
endif()
# For measuring (bd adn.30), through scripts/build.sh's CMAKE_ARGS: the XIP cache's
# hits on the status line in place of the stack, or the picture's ring; or where
# core 0's cycles go (cycles.h, bd adn.30.14).
option(LETNIPC_XIP_STATS "letni-pc: the XIP cache's hit rate on the status line" OFF)
option(LETNIPC_STAGE_STATS "letni-pc: the picture's ring on the status line (stage.h)" OFF)
option(LETNIPC_CYCLE_STATS "letni-pc: core 0's cycles on the status line, a table after BENCH (cycles.h)" OFF)
option(LETNIPC_DISK_STATS "letni-pc: core 0's waits for the card on the status line (diskstats.h)" OFF)
if(LETNIPC_DISK_STATS)
  target_sources(letni-pc PRIVATE diskstats.c)
  target_link_options(letni-pc PRIVATE -Wl,--wrap=disk_read -Wl,--wrap=disk_write -Wl,--wrap=disk_ioctl)
endif()
if(LETNIPC_CYCLE_STATS)
  target_sources(letni-pc PRIVATE cycles.c)
  target_link_libraries(letni-pc dvt_tiny386)
  target_link_options(letni-pc PRIVATE -Wl,--wrap=cpui386_step)
endif()
target_compile_definitions(letni-pc PRIVATE
  LETNIPC_CYCLE_STATS=$<BOOL:${LETNIPC_CYCLE_STATS}>
  LETNIPC_DISK_STATS=$<BOOL:${LETNIPC_DISK_STATS}>
  LETNIPC_STAGE_STATS=$<BOOL:${LETNIPC_STAGE_STATS}>
  LETNIPC_XIP_STATS=$<BOOL:${LETNIPC_XIP_STATS}>
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
  # Its mouse (usbmouse.h): larger descriptors, more interfaces, as keyview.
  CFG_TUH_ENUMERATION_BUFSIZE=1024
  CFG_TUH_HID=12
)
# dvt_pc first: dvt_ui and dvt_disks bring dvt_machine, whose Z80 core
# nothing here may take.
target_link_libraries(letni-pc
  dvt_pc
  dvt_pc_disks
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
  hardware_pio
  hardware_psram
  hardware_spi
  hardware_vreg
  hardware_watchdog
  hardware_xip_cache
  pico_multicore
  pico_stdlib
  tinyusb_host
)
