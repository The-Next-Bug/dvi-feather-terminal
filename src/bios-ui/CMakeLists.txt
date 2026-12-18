# bios-ui (bd o62.1; docs/ideas/bios-setup.md sections 3 and 4): the set-up
# frame every firmware shares, as a PC BIOS has it: the tabs and panes
# (bios.c), the key decoder every set-up screen uses (bios_keys.c), the
# widgets bound to the settings store (bios_store.c), and the
# platform's widgets (w_*.c) with the flows behind them (fwflow.c: the
# firmware update; displayask.c: the question after a new display mode). Portable and cold: the firmware keeps it in
# flash.
add_library(dvt_bios_ui STATIC
  bios.c
  bios_keys.c
  bios_store.c
  displayask.c
  fwflow.c
  w_clock.c
  w_diag.c
  w_display.c
  w_firmware.c
  w_hardware.c
  w_line.c
  w_main.c
  w_sound.c
)
target_include_directories(dvt_bios_ui PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_bios_ui PUBLIC dvt_clock dvt_common dvt_modem dvt_screen dvt_settings dvt_sound fatfs)
dvt_compile_options(dvt_bios_ui)
