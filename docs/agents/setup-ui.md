# Set-up, the shell and the harness

Moved from `CLAUDE.md`, which says when to read this.

## Subsystems

- **bios-ui** (`src/bios-ui`, bd o62; plan `docs/ideas/bios-setup.md`,
  built glass back: the frame first, the settings store, o62.7, last): the
  BIOS-style set-up every firmware shares. `bios.c` is the frame
  (tabs, panes, help, keys, working structs compared with their copy at
  opening, F9/F10, the Exit tab), `w_*.c` the platform's widgets; a
  firmware gives a `bios_config_t` (its widgets) and the shell opens it
  (`shell_config_t.bios`). A widget's working struct is
  its store section's (`bios_display_t`, ...: a global in its `w_*.c`) and
  each stored row carries its key; the hardware only through
  `bios_board_t` (`shell_platform_t.bios`; the harness fakes it, the
  RP2350's is `src/system/bios_board.c`, every firmware's, keeping the
  program's `settings_t` in step). `system_config_t.bios` makes
  `system_start` load the store; `bios_moved` says which platform sections a
  firmware takes from it (the platform's; the line where it has one). With nothing saved
  the shell opens set-up before the guest (`bios_unsaved`); Clear all erases
  every pair. keyview is its test bed
  (`apps/keyview/keyview_bios.c`, also the harness's `keyview` machine);
  it saves to the shared DVTB record (`system_settings_slots`). The
  store (`src/settings/settings_store.c`, `machine_tag.h`, bd o62.7.1) is
  portable; `bios_store.c` (o62.7.2) makes its tables from a config's
  widgets and checks them (`test_bios_store`). keyview starts from the
  defaults (Display 800x600) until its first save.
  The Storage widget is `src/ui/w_storage.c` (o62.4), not bios-ui, since
  dvt_disks brings dvt_machine along; widgets ask for a reset or cold boot
  after closing with `bios_after`, and sets carry `ROM.<SLOT>=` lines
  (drivecfg keeps lines whose key has a dot).
- **Shell** (`src/ui/shell.c`, bd c0e.3.4, c0e.10.2, .3, .6; portable, the board in
  `src/system/shell_board.c`): start screen and set-up around a
  guest program. **B** on the start screen and on the ROMs' opens set-up
  whatever is missing (card, ROM, saved settings), so an update is always
  possible; closed there, the guest starts. With a `shell_machine_t` it owns the card: mounted before
  the guest starts, let go only before an update's commit or a restart;
  its ROMs are loaded then, and it does not start without those it needs
  (`SHELL_ROMS`).
  Run the machine only when `shell_poll` returned `SHELL_GUEST`. The
  escape (and F12 or Pause with `hot_keys`) opens set-up; there is no menu
  (bd o62.12.5). A machine's drives and ROMs are set-up's
  Storage tab's, its reset and cold boot rows of its own (`bios_after`).
  A program's own page (`shell_page_t`, the TRS-80's keyboard) is asked for
  by a widget's action (`bios_page`, `BIOS_EVENT_PAGE`), covers
  every row above the status line and has the raw key events, Esc too;
  F12 or Pause goes back to set-up as it was left, unsaved edits too. The TRS-80's line, printer and network are
  set-up's Line tab's (`BIOS_MOVED_LINE`, its use in TRS80_M4 03, bd
  o62.8.4), taken into use when the frame closes (`shell_config_t.bios_closed`).
- **Saving settings** (rules at the top of `bios.h`, bd c0e.12.3): only the
  set-up frame writes flash, by F10 or its Exit tab; left with changes it
  asks. So a network joined from a sub-pane goes by the settings as edited,
  saved or not, never by `settings`. The terminal's call
  window (F11) is a dialog (`bios_dialog_open`): what is typed there is for
  that call only, never saved.
- **Set-up's flow** (`src/ui/setupflow.c`, bd c0e.12.6; portable, cold):
  F12 (and `CSI ? 999 ~`) opens the set-up frame (`SETUPFLOW_BIOS`, bd o62.5,
  o62.5.5) over every row but the status line, its keys queued for the main
  loop; F11 in terminal mode the call window (`SETUPFLOW_CALL`, a dialog of
  `terminal_call`); the demo (`SETUPFLOW_DEMO`) is the Exit tab's. The
  terminal's widgets are `apps/terminal/terminal_bios.c` (the platform's,
  the Line with the host's rows in terminal mode and TTY2's uses in CP/M
  mode, Storage, its own on the Machine tab, the demo on Exit). A new Display is the Display widget's,
  shown at once (`video_set_mode`; bios-ui's `displayask.c` asks):
  `term_show_columns` shows 80 of 132 columns meanwhile without clearing,
  and setupflow sets the width when the frame closes.
  `setup_glue.c` is only the board behind `setupflow_config_t`. Keys
  arrive inside the USB stack: the frame's are queued for the main loop.
- **CP/M's start and stops** (`src/ui/cpmboot.c`, bd c0e.12.7, .8; portable, cold):
  the start screen boots from A, or says what is missing; there is no monitor
  or menu: the disks are set-up's Storage tab's (`cpm_drivepanel` given to
  `bios_storage_init`), the reset F11's and the Machine tab's, a stop only a
  notice on the console. The hardware's rows (`hwlist.h`) are the program's:
  `hardware_row` (HWINFO's records; set-up's hardware list too),
  `shell_board.c`'s and the shell's machine rows.
- **Host harness** (`test/harness`, bd c0e.10.4): runs a machine in the
  real shell from a script (keys, card, stick, simulated time), checks
  text and sound (tones, silence, WAVs) and writes the picture the output
  would show; a new machine is an entry in `machines.c`;
  the terminal (terminal mode) is `terminal.c` there, to be kept like main.c. `test/picture.c`
  composes as `video.c` does (change both); docgen uses it too.
