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
# hits on the status line in place of the stack, and the guest's RAM reached
# around the cache.
option(LETNIPC_XIP_STATS "letni-pc: the XIP cache's hit rate on the status line" OFF)
option(LETNIPC_RAM_UNCACHED "letni-pc: the guest's RAM around the XIP cache (a trial)" OFF)
target_compile_definitions(letni-pc PRIVATE
  LETNIPC_STAGE=${LETNIPC_STAGE} # src/pc/CMakeLists.txt
  LETNIPC_XIP_STATS=$<BOOL:${LETNIPC_XIP_STATS}>
  LETNIPC_RAM_UNCACHED=$<BOOL:${LETNIPC_RAM_UNCACHED}>
  $<$<BOOL:${LETNIPC_CORE_SRAM}>:LETNIPC_VRAM_SIZE=0x30000u> # src/pc/CMakeLists.txt
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
  # Its mouse (usbmouse.h): larger descriptors, more interfaces, as keyview.
  CFG_TUH_ENUMERATION_BUFSIZE=1024
  CFG_TUH_HID=12
)
if(LETNIPC_STAGE GREATER 1) # stage.c's look at the mirror
  target_include_directories(letni-pc PRIVATE ${PROJECT_SOURCE_DIR}/lib/tiny386)
  target_compile_definitions(letni-pc PRIVATE VGA_MIRROR)
endif()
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
