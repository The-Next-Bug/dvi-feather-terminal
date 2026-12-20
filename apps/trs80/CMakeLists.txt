# trs80 (bd k3o.6): a TRS-80 Model 4 in the platform's shell; model4.c,
# model4_bios.c (its set-up, bd o62.8) and model4_keys.c (its keyboard page)
# are the portable part, the harness has them too. Built by default and released in a ZIP of its own (k3o.11.2,
# scripts/package.sh); no CARD_NAME, as FIRMWARE.UF2 in the build folder is
# the terminal's. Its ROMs are loaded from the card (/TRS80/MODEL4.ROM),
# where they are installed with the built-in disks. serial_glue.c is the
# board's serial line as its RS-232 port or printer (src/printer's jobs).
dvt_program(trs80 SOURCES main.c model4.c model4_bios.c model4_keys.c serial_glue.c COLD_CODE)
target_compile_definitions(trs80 PRIVATE
  PICO_PRINTF_SUPPORT_FLOAT=0
  PICO_PRINTF_SUPPORT_EXPONENTIAL=0
)
# dvt_trs80 first: dvt_ui and dvt_disks bring dvt_machine, whose Z80 core has
# the same names; nothing here may take an object of it.
target_link_libraries(trs80
  dvt_trs80
  dvt_trs80_disks
  dvt_bios_ui
  dvt_board
  dvt_disks
  dvt_gfx
  dvt_input
  dvt_platform
  dvt_printer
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
  hardware_spi
  hardware_uart
  hardware_vreg
  hardware_watchdog
  pico_multicore
  pico_stdlib
  tinyusb_host
)
# As gfxtest: system_start times the PSRAM for the new clock.
if(PSRAM_BANKS)
  target_link_libraries(trs80 hardware_psram)
endif()
