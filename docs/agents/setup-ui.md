# Set-up, the shell and the harness

Moved from `CLAUDE.md`, which says when to read this.

## Subsystems

- **bios-ui** (`src/bios-ui`, bd o62; design below,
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
  The guest's picture is `shell_config_t.picture(w, h)`: called after
  `guest_start` and after each uncover, with none shown (the shell takes it
  off when it covers the guest), so no program compares video modes (bd wxr).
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
- **Status line** (`src/ui/statusline.c`, bd c0e.13; portable, cold): a
  program gives its fields (`statusline_config_t`), which put their texts, lit
  or not; the drives (`drives_slot_t`'s labels) and the USB stick are the
  widget's, the clock and the debug figures the board's
  (`src/system/statusfields.c`). Fields are asked again whenever a light
  changes, so what a reading clears is read in `measure`. The harness's own
  line has the drives too (`lit "A" MS`).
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

## Design reference

The parts of the BIOS set-up plan (bd o62, built 2026-12-15 to 12-18) that are still the reference: the Line and Storage widgets and the map of every setting to its widget, tab and key. The store's byte format is in `settings-flash.md`.

## The Line and Storage widgets (compound widgets; user, 2026-12-15)

Some hardware is a chain of parts that only makes sense together. Each such
chain is **one** platform widget, which a firmware takes or leaves as a
whole. It never takes the printer without the line, or the ROMs without
the drives.

### The Line widget: serial line, WiFi modem, printer

The chain: UART0 -> the line's **mode** -> what the machine sees on it.

**Line modes** (user, 2026-12-15). Two now, and room for more:

| Value | Mode | Gives | Rows it brings |
|---|---|---|---|
| 0 | raw serial port | `LINE_BYTES`: bytes in and out | Baud, Framing, Flow |
| 1 | WiFi modem + printer support: a Zimodem on the line | `LINE_BYTES`, `LINE_DIAL` (AT dial-out, telnet, SSH), `LINE_PRINT` (Zimodem's AT+PRINT) | Printer rows; the rest by board, below |
| 2- | later modes, never reusing a value | their own `LINE_*` capabilities | their own rows |

- The modes are a table in the platform (`line_modes[]` in
  `w_line.c`), each with what it gives and its rows.
- Mode 1 has a **Modem** setting of its own (user, 2026-12-15), which says
  what kind of Zimodem is on the line:
  - **Managed** (WIFI_MODEM boards only: the frankless, its module on J8
    with the reset, boot, DCD and DTR lines on J1). The firmware starts
    the ESP32 and flashes it. Baud, Framing and Flow are fixed at Modem
    rate (921600 by default, or faster) 8N1 RTS/CTS, and the Network sub-pane, Reset, Defaults and Update
    firmware are there.
  - **Bare Zimodem on the port** (every board). A Zimodem wired to the
    serial port's pins only, as the printer and the dial-out already
    assume today on the Sock and the Feathers. Baud, Framing and Flow stay
    the user's, and the modem's network is set on the modem itself. A
    Network sub-pane over AT commands could come later. Update firmware
    cannot, because it needs the boot pins.
  - On a board without WIFI_MODEM, the row is fixed at "bare" and says why.
    A frankless whose module is not fitted can use "bare" with any Zimodem
    on J8.
- A new kind of line, such as another modem or a second UART, is a new row
  in that table. The machines' uses ask for capabilities, not for modes, so
  they need no change.

The machine gives the widget a list of **uses**, its ways of putting
devices on the line. Each use names the capabilities it needs. The widget
offers only the uses the chosen mode gives, and shows only the rows the
chosen use needs.

```c
typedef struct {
	const char *name;   // "RS-232 (ports E8h-EBh)"
	const char *sees;   // what the machine sees, shown under the rows
	uint8_t needs;      // LINE_BYTES, LINE_DIAL, LINE_PRINT: what the mode must give
	const bios_widget_t *own; // rows of the machine's own for this use, or NULL
} line_use_t;
```

As built (o62.3.4, 2026-12-17): the firmware gives its list in
`bios_config_t.line` (`bios_line_uses_t`: the uses and the use's key in its
machine section). The Use row is the Line widget's, flagged `BIOS_MACHINE`:
the store binds it to the machine's section under that key, and leaves it
out where there is no list. A use's own rows are a widget of the machine's
on the Line tab, listed after the Line widget, shown while its use is chosen
(`bios_line_own_shown` as its present), so they sit under the Line's rows
and keep their own working struct.

| Machine | Uses | The machine sees |
|---|---|---|
| Z80_CPM, terminal mode | the terminal's host (one use, fixed); own rows: Telnet, Protocol, Terminal type, Host, SSH user and password, Call | the screen and keyboard as a terminal on the line |
| Z80_CPM, CP/M mode | TTY2 serial port; TTY2 printer | AUX: and MP/M console 1; or LST: (ports 5/6) through Zimodem's AT+PRINT |
| TRS80_M4 | RS-232; printer; later both (k3o.29) | ports E8h-EBh; or port F8h through AT+PRINT |
| keyview, gfxtest | none: the widget shows the line and the modem only | nothing |

**Rows, top to bottom:**

1. **Mode:** raw serial port or WiFi modem + printer support. It restarts
   the board.
   - **Modem** (mode 1): managed or bare Zimodem on the port. It restarts
     the board.
2. **Line:** Baud, Framing, Flow. Under the managed modem they are fixed,
   and the rows say so.
3. **Network** (mode 1, managed): a sub-pane with Network, Password,
   addressing, the four addresses, Reset modem, Defaults, Update firmware.
4. **Use:** the machine's list, limited to what the mode gives.
5. **Printer** (mode 1, a use that prints): IPP sends, Job ends
   after, Target, last job.
6. **The use's own rows** (the terminal's call).
7. **What the machine sees**, as one or two lines of text.

**Storage:**

- How the line runs (Mode, Line, Network, Printer) is the platform's,
  in one LINE section (`docs/agents/settings-flash.md`, "The settings store's format").
- The use is a choice in the machine's own section, since each machine's
  list means something different. The use's own rows (Telnet, SSH) are in
  the machine's section too.
- The widget edits all of it, and the one save writes it.

### The Storage widget: drive sets with their ROMs

The Drives panel and the ROM panel become one widget. What the user picks
is a **set**: the disks in each drive *and* the ROMs the machine needs to
run them.

- **Rows:**
  - **Set:** the sets on the card. Picking one fills in the drives and the
    ROM slots.
  - **The drives,** as now.
  - **The ROM slots** (machines with `romslots`; none for the CP/M machine).
  - **Actions:** save as set, remove set, mount, make, rename, delete,
    install built-in disks, format the card, copy ROM files from a stick.
- **On the card:** a set file `SETS/<SET>.SET` keeps its drive lines
  (`A=LDOS`) and gains ROM lines in ROMS.CFG's form with a prefix, e.g.
  `ROM.MAIN=MODEL3.ROM,,ON`. A set without ROM lines leaves the ROMs as
  they are, so today's sets keep working. DRIVES.CFG and ROMS.CFG stay the
  ones in use now.
- **Picking a set** mounts its disks and makes its ROM choices current
  (ROMS.CFG written). When set-up closes, the machine boots cold if the
  ROMs changed and resets if a fixed drive changed, as the shell does now.
  A set whose ROM file is missing says so on its ROM row, and the machine
  does not start until it is there, as now.
- **Saving a set** saves the drives and the ROM choices in use.
- **Built-in disks** (Install): the TRS-80's install writes its sets
  (LDOS, LS-DOS, GAMES) with the ROMs each system needs, beside the ROM
  files it installs. CP/M's sets have no ROM lines.
- Everything here is written to the card at once, as today. Esc does not
  undo it, and nothing is in flash.

**As built (o62.4, 2026-12-16):**

- **Where:** `src/ui/w_storage.c`, not `src/bios-ui`, because it stands on
  drivepanel and romslots (dvt_disks), and those bring in the CP/M machine,
  which bios-ui must not depend on. The shell calls `bios_storage_init`
  with its machine's `drivepanel_program_t`. With no machine (no drives),
  the widget is not shown.
- **The set in use** (the last put in or saved, in RAM; at start the set
  the drives match): when the drives or ROMs picked differ from its file,
  Set shows `[NAME] modified`, and Return there asks, then saves them over
  it (user, 2026-12-16). **Save as new set** is one text row: a name, then
  Return saves (asking when the name is taken): `BIOS_ENTER` on a text row.
  The disks pane's **Rename to** and **New blank disk** work the same way
  (a name taken is refused there: a disk is not saved over).
- **Picks are pending:** Left and Right on Set, a drive or a ROM slot
  change only the picks, which are marked with a *. Return (or F10) puts
  them in: drives mounted, ROMS.CFG written. Esc asks, and leaving without
  saving puts the picks back. The rest (save a set, remove a set, the disks
  on the card, Install, Format, a ROM copied from a stick) is written at
  once.
- **After closing:** a fixed drive changed → `BIOS_EVENT_RESET`; the ROMs
  changed → `BIOS_EVENT_COLD_BOOT` (which covers a reset). Widgets ask for
  these with `bios_after`, and the shell resets the machine or starts the
  guest again.
- **The frame's additions:** `BIOS_FIELD_LIST` (a list the widget keeps:
  `info` shows it, `step` moves it, Return is `action`), and the `label`
  hook (a row's name from the widget: "Drive 0", a ROM slot's name).
- **Set files:** `ROM.<SLOT>=FILE,ADDR,ON|OFF`. drivecfg keeps every line
  whose key has a dot when it rewrites a set, so a set renamed or saved
  again keeps its ROM lines; `romslots_set_read`/`_write` handle them.
- **keyview's demo** (`apps/keyview/keyview_storage.c`): DMK drives 0-3
  (3 fixed), in `/KEYVIEW`; a slot for the Model 4's ROM (MODEL4.ROM at
  0000H, not needed) and an optional second one. Install copies
  `/TRS80/LDOS.DMK`, `LSDOS.DMK` and `MODEL4.ROM` (what the TRS-80
  firmware installed) and writes the sets LDOS and LSDOS, each with its
  disk in drive 0 and `ROM.ROM=MODEL4.ROM,,ON`. The reset and the cold boot
  are shown as lines among the key events.
- **Left out for now:** a ROM slot's address is not edited here (ROMS.CFG
  by hand, or rompanel); Install does not offer to replace what is there;
  formatting asks once.

## Where every setting lives (the coverage map, bd o62.2.7)

The check list for moving every firmware to the frame. Each row is one
thing a user can set or do today, on the terminal's SET-UP and its panels
(`settings_fields[]`, the V, C, P, N, D, H, U, T, R, W keys, the Modem
panel) or the shell's menu (the TRS-80's `model4_fields[]`, D, M, K, P, N,
W, C; gfxtest's M). It names the widget and tab that take it, its store
section and key (`docs/agents/settings-flash.md`, "The settings store's format"), the ticket that builds it, and its state:

- **done:** built in bios-ui, in the firmwares named (or, without a name,
  in every firmware), and saved in the shared record.

Every row is done (2026-12-18). The tours show every tab and sub-pane:
`test/harness/keyview-tour.txt`, `terminal-tour.txt` and `trs80-tour.txt`.
"Today" is the old SET-UP and menus, both gone.

A row with no ticket would be a setting lost in the move: there are none.

### Platform: Display (DISPLAY `8001`)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Display mode | V Display; TRS-80 V (no 720x400: `display_without`); gfxtest M (its own, below) | Display, Display; shown at once, kept by a key | 01 | o62.2.1 | done; the terminal (o62.5.1) |
| Colors | V Colors; TRS-80 V | Display, Display | 02 | o62.2.1 | done; the terminal (o62.5.1) |
| Palette | V Palette (the TRS-80 has none) | Display, Display | 03 | o62.2.1 | done; the terminal (o62.5.1) |
| Blank after | V Blank after; TRS-80 V | Display, Display | 04 | o62.2.1 | done; on the boards since o62.9 (`src/system/bios_board.c`); the terminal (o62.5.1) |
| Status line | main row (shown, hidden, debug, debug usb, debug serial); TRS-80 V (no usb/serial) | Display, Display: the debug lines the board offers (`bios_board_t.status_debug`) | 05 | o62.2.1, fixes | done; on the boards since o62.9 (debug lines: the program's); the terminal (o62.5.1) |
| Display before | `display_was`, no row (older firmware's records) | none: dropped | - | o62.7 | dropped with the old record; the terminal's start-up question gone (o62.5.1) |

### Platform: Clock and Sound (CLOCK `8002`, SOUND `8003`)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Date, Time | C Date, Time (the TRS-80 has none) | Clock, Clock & Sound; Main's Date and Time read only | not stored: the RTC's | o62.2.2 | done; the terminal (o62.5.1) |
| RTC chip kept by | C (its note) | Clock: Kept by; Main's RTC | - | o62.2.2, .2.5 | done; the terminal (o62.5.1) |
| Status line clock | C | Clock | CLOCK 01 | o62.2.2 | done; the terminal (o62.5.1) |
| Seconds | C | Clock | CLOCK 02 | o62.2.2 | done; the terminal (o62.5.1) |
| Date (before the time) | C | Clock | CLOCK 03 | o62.2.2 | done; the terminal (o62.5.1) |
| Bell | C (the TRS-80 has none) | Sound, Clock & Sound (boards with a DAC) | SOUND 01 | o62.2.3 | done; the terminal (o62.5.1) |
| Sound chip | C | Sound | SOUND 02 | o62.2.3 | done, with its chime (`src/sound/chiptune.c`); the terminal (o62.5.1) |
| Sound DAC | C | Sound | SOUND 03 | o62.2.3 | done; the terminal (o62.5.1) |
| Stereo | C | Sound | SOUND 04 | o62.2.3 | done; the terminal (o62.5.1) |

### Platform: Diagnostics, Hardware, Firmware, Exit (DIAG `8005`)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| USB log | main row (the TRS-80 has none) | Diagnostics, Diagnostics | DIAG 02 | o62.2.4 | done; on the boards since o62.9 (`src/system/bios_board.c`); the terminal (o62.5.1) |
| Hardware list | H; the start screens | Hardware, Diagnostics (Hardware found); Main's summary | - | o62.2.5 | done (the board's rows and the machine's); the terminal (o62.5.1) |
| Firmware update | U (SET-UP, the shell's menu and start screen) | Firmware, Exit (Update the firmware) | - | o62.2.6 | done; the only place (o62.12.6: the start screens' B opens set-up) |
| Save, discard, defaults | F10/S, Esc, (none) | the frame: F10, Esc, F9; Exit's rows | - | o62.1 | done |
| Restart | R | Exit (Restart the board) | - | o62.1 | done; the terminal (o62.5.1) |
| Clear all saved settings | none | Exit | erases pairs 0-3 | o62.1; o62.7 (the erase) | done (o62.7.4: every pair erased) |

### Platform: the Line (LINE `8004`)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Port / line mode | main row Port (WIFI_MODEM); TRS-80 P | Line: Mode | 01 | o62.3.1; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Modem kind (managed, bare) | none (managed is WIFI_MODEM) | Line: Modem | 05 | o62.3.1; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Baud rate | main row; TRS-80 P | Line | 02 | o62.3.1; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Data/parity/stop | main row; TRS-80 P | Line | 03 | o62.3.1; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Flow control | main row; TRS-80 P | Line | 04 | o62.3.1; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Network (SSID), Password | Modem panel; TRS-80 N | Line: WiFi network sub-pane | 20, 21 | o62.3.2; o62.9.4 (hooks); o62.5.3 | done (keyview, the terminal, the TRS-80; the harness's faked modem; WIFI_MODEM builds only) |
| Addressing, IP, mask, gateway, DNS | Modem panel | Line: WiFi network | 22-26 | o62.3.2; o62.9.4; o62.5.3 | done (keyview, the terminal, the TRS-80; WIFI_MODEM builds only) |
| Join, Reset modem, Defaults, Update modem firmware; the modem's state | Modem panel | Line: WiFi network's actions and info rows (no signal: Zimodem's start-up does not report one) | - | o62.3.2; o62.9.4 (wifimodem.c) | done (keyview, the terminal, the TRS-80) |
| IPP sends | P; TRS-80 P | Line: Printer | 10 | o62.3.3; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Job ends after | P; TRS-80 P | Line: Printer | 11 | o62.3.3; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Printer target | P; TRS-80 P | Line: Printer | 12 | o62.3.3; o62.5.3 | done (keyview, the terminal, the TRS-80: o62.8.4) |
| Line use | Printer on TTY2 (P); TRS-80 Serial port use (P) | Line: Use, from the machine's `line_use_t` list | Z80_CPM 09, TRS80_M4 03, KEYVIEW 01 | o62.3.4 (keyview's demo uses); o62.5, o62.8 (the machines' lists) | done (keyview's demo uses; the terminal's, o62.5.3; the TRS-80's, o62.8.4: RS-232, printer) |

### Platform: Storage (on the card, not in the record)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Drives: mount, make, rename, delete | D (both firmwares) | Storage | DRIVES.CFG | o62.4.1 | done (keyview, the terminal, the TRS-80) |
| Install built-in disks, format the card | D's I and format | Storage's actions | - | o62.4.1; o62.5, o62.8 (each firmware's disks) | done (keyview, the terminal, the TRS-80) |
| ROM slots, files, copy from a stick | TRS-80 M (the CP/M machine has none) | Storage: ROM slots (no address editing yet) | ROMS.CFG | o62.4.2 | done (keyview, the TRS-80) |
| Drive sets (save, remove, pick) with ROM lines | D's sets (drives only) | Storage: Set | SETS/*.SET | o62.4.3 | done (keyview, the terminal, the TRS-80) |

### The terminal's machine (Z80_CPM `C001`): o62.5

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Mode (terminal, CP/M) | main row | CP/M, Machine | 01 | o62.5 | done |
| Z80 speed | main row | CP/M, Machine | 02 | o62.5 | done |
| Columns | V Columns | Terminal, Machine (fixed by a mode with 80 only) | 03 | o62.5 | done |
| Backspace sends | main row | Terminal | 04 | o62.5 | done |
| Local echo | main row | Terminal | 05 | o62.5 | done |
| New line (LNM) | main row | Terminal | 06 | o62.5 | done |
| Terminal type | main row | Terminal | 07 | o62.5 | done |
| Character set | main row | Terminal | 08 | o62.5 | done |
| Telnet | N Telnet | Line: the terminal use's own rows | 0A | o62.5.3 | done |
| Protocol | N Protocol | Line: the use's own rows (the call window's default) | 0B | o62.5.3 | done |
| Telnet terminal type | N Terminal type | Line: the use's own rows (the call window's default) | 0C | o62.5.3 | done |
| Host, Call (F11 dials) | N Host, Call; F11 in terminal mode | Line: the use's own rows (Host to call, the default); F11's call window (a `bios_dialog_open` over the terminal: Host, Protocol, SSH login, Terminal type, Connect; the call and Hang up; never saved) | 0D | o62.5.3 | done |
| SSH user, password | N (WIFI_MODEM) | Line: the use's own rows; the call window | 0E, 0F | o62.5.3 | done |
| Demo | T | Exit (the terminal's) | - | o62.5.5 | done (F12 opens the frame: SET-UP's page is gone) |
| Reset the machine | W; F11 in CP/M mode | CP/M, Machine | - | o62.5 | done |
| HWINFO's machine rows (Z80 memory, drives, sound chip, printer, modem) | H | Hardware: the machine's rows | - | o62.5 | done |

### The TRS-80's machine (TRS80_M4 `C002`) and gfxtest (GFXTEST `C004`): o62.8

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Picture | V | TRS-80, Machine | 01 | o62.8 | done |
| Z80 speed | V | TRS-80, Machine | 02 | o62.8 | done |
| Tape sound (CSAVE heard) | none | TRS-80, Machine | 04 | k3o.35 | done |
| Its copies of Display, Colors, Status line, Blank after | V (its own record) | the platform's Display: one value for every firmware | DISPLAY | o62.7, o62.8 | done (o62.8.1): the copies are gone |
| Serial port use (RS-232, printer) | P (its own record) | the Line: Use | 03 | o62.8.4 | done; P and N gone with it. Its old record was read once for it until o62.12.4, which dropped that: the use starts at RS-232 |
| Keyboard page | K | TRS-80, Machine (a page) | - | o62.8 | done (o62.12.5): `bios_page`, the shell's `shell_page_t` over set-up |
| Reset, cold boot | W, C; F11 | TRS-80, Machine | - | o62.8 | done |
| Clock, Palette, sound, USB log, debug lines, hardware list | none (missing from the old menu) | the platform's widgets | - | o62.8 | done (o62.8.5): gained by taking them |
| gfxtest's video mode | M (kept by a key, its GFXT record) | the platform's Display: M and F1-F6 only try a mode, until a restart | DISPLAY 01 | o62.11 | done: GFXTEST is written empty; the GFXT record is not read |
