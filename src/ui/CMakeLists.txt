# What core 0 draws over the terminal and the keys it takes there: the
# SET-UP panel (setup.c), how it runs with its panels over the terminal (setupflow.c, bd c0e.12.6),
# and its Video (videopanel.c), Drives (drivepanel.c), Clock
# (clockpanel.c), Printer (printpanel.c), Telnet (telnetpanel.c) and firmware update (fwpanel.c) panels, the CP/M machine's
# start screen (cpmboot.c) and the startup demo (demo.c), the list of the
# hardware found (hwlist.c, bd c0e.12.7), the shell around a guest program (shell.c: start screen, menu, update, disks, ROMs, with rompanel.c
# and optionpanel.c, the program's own settings), and what they share:
# the key decoder and the row drawing (panel.c, bd 3fc.3) and lists of rows
# with their keys (panelrows.c, bd c0e.12.2); the set-up frame's Storage
# widget over the drives and ROMs (w_storage.c, bd o62.4). All cold: the
# firmware keeps them in flash.
add_library(dvt_ui STATIC
  clockpanel.c
  cpmboot.c
  demo.c
  drivepanel.c
  fwpanel.c
  hwlist.c
  optionpanel.c
  panel.c
  panelrows.c
  printpanel.c
  rombrowser.c
  rompanel.c
  setup.c
  setupflow.c
  shell.c
  modempanel.c
  telnetpanel.c
  videopanel.c
  w_storage.c
)
target_include_directories(dvt_ui PUBLIC ${CMAKE_CURRENT_LIST_DIR})
target_link_libraries(dvt_ui PUBLIC dvt_bios_ui dvt_clock dvt_common dvt_disks dvt_input dvt_machine dvt_modem dvt_screen dvt_settings dvt_sound dvt_term)
dvt_compile_options(dvt_ui)
