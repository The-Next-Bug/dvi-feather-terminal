# What core 0 draws over the terminal and the keys it takes there: how the
# terminal's set-up frame, call window and demo run over it (setupflow.c, bd
# c0e.12.6, o62.5), the drives' logic under set-up's Storage widget
# (drivepanel.c) and the firmware update's box (fwpanel.c), the CP/M
# machine's start screen (cpmboot.c) and the startup demo (demo.c), the list
# of the hardware found (hwlist.c, bd c0e.12.7), the shell around a guest
# program (shell.c: start screen, menu, update, the card and ROMs), and what
# they share: the row drawing (panel.c, bd 3fc.3); the set-up frame's Storage
# widget over the drives and ROMs (w_storage.c, bd o62.4). All cold: the
# firmware keeps them in flash.
add_library(dvt_ui STATIC
  cpmboot.c
  demo.c
  drivepanel.c
  fwpanel.c
  hwlist.c
  panel.c
  setupflow.c
  shell.c
  w_storage.c
)
target_include_directories(dvt_ui PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_ui PUBLIC dvt_bios_ui dvt_clock dvt_common dvt_disks dvt_input dvt_machine dvt_modem dvt_screen dvt_settings dvt_sound dvt_term)
dvt_compile_options(dvt_ui)
