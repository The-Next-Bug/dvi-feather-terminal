# Idea: one BIOS-style set-up for every firmware

Status: plan (2026-12-15), the user's answers of 2026-12-15 are in, the settings format in 2c; built glass back in bios-ui (sections 4, 6). Every firmware is on the frame and the shared store; the old records are no longer read (o62.12.4, 2026-12-17). Bead: o62. Source: the user's
`setup-problems.md`.

The goal: every firmware on the platform (the terminal with its CP/M
machine, the TRS-80, a third one soon, keyview and gfxtest) has the same
set-up frame: a tab bar across the top, a pane of rows under each tab, the
same keys everywhere, as an AMI or Phoenix BIOS. Each piece of the board's
hardware has one settings pane (a *widget*) in the platform; a firmware
picks which of them it shows and adds panes of its own only for what is its
own (its emulated machine, its terminal). It never makes its own pane for
shared hardware.

This page is in three parts: what there is now (the breakdown), what is
common, and the plan. Keyview gets the new frame first, then the TRS-80,
then the terminal.

## 1. What there is now

There are two frames, built separately:

- **SET-UP** (`src/ui/setup.c`, `setupflow.c`): the terminal firmware's,
  in both terminal mode and CP/M mode. It is a box over the bottom rows of
  the terminal's screen, with the main page's rows, and lettered panels
  drawn over the same rows.
- **The shell's menu** (`src/ui/shell.c`): the TRS-80's, keyview's and
  gfxtest's. It is a start screen, then a lettered menu (not rows) over the
  running guest, with an option panel (`optionpanel.c`) and the program's
  own panels.

Both share `panel.c` (the key decoder, the foot lines, the save
question), `panelrows.c` (rows of choices, texts and actions),
`settings_fields[]` (names and choices), `fwpanel`, `drivepanel` and the
WiFi modem's panel (`modempanel` through `src/system/wifimodem.c`).

### 1a. The terminal firmware: SET-UP

Opened by F12 or Pause, or by the host with `CSI ? 999 ~`. F11 opens the
Telnet panel in terminal mode, and resets the machine in CP/M mode.

**Main page** (`settings.c` `main_rows`). Fields marked "-> P" open a panel
when you press Return.

| Row | Field | Backed by | Kind |
|---|---|---|---|
| Backspace sends | `backspace` | terminal emulator (vtkeys) | terminal |
| Local echo | `local_echo` | terminal emulator | terminal |
| Port (WIFI_MODEM) | `port` | UART0: plain serial or the ESP32 modem; **restarts** -> Modem panel | platform: serial |
| Baud rate | `baud` | UART0 (fixed under the modem) | platform: serial |
| Data/parity/stop | `framing` | UART0 (fixed under the modem) | platform: serial |
| Flow control | `flow` | UART0 + CTS/RTS pins (`BOARD_HAS_RTSCTS`) | platform: serial |
| New line (LNM) | `newline` | terminal emulator | terminal |
| Mode | `mode` | which machine the firmware is: terminal / CP/M; **restarts** | firmware |
| Z80 speed | `cpu_speed` | runner (CP/M only, else fixed) | machine |
| Status line | `status_line` | status line; values 2-4 are debug | platform: video + diagnostics |
| Terminal type | `term_type` | terminal emulator | terminal |
| Character set | `charset` | terminal emulator (VT100 terminal mode only) | terminal |
| USB log | `usb_log` | USB host -> SD card USBLOG.TXT | platform: diagnostics |

**Letter keys on the main page:**

| Key | Panel | Rows | Backed by |
|---|---|---|---|
| V | Video (`videopanel.c`) | Display, Columns, Colors, Palette, Blank after | HSTX/PLL_SYS; Columns is the terminal's |
| C | Clock and sound (`clockpanel.c`) | Date, Time (set the clock), Status line clock, Seconds, Date format, Bell, Sound chip, Sound DAC, Stereo | RTC chip or the soft clock; I2S DAC; the AY emulation; bell |
| P | Printer (`printpanel.c`) | Printer on TTY2, IPP sends, Job ends after, Target | Zimodem AT+PRINT over the UART line |
| N | Telnet (terminal mode) (`telnetpanel.c`) | Telnet, Protocol, Terminal type, Host, User, Password, Call | the modem's dial-out, telnet filter |
| Return on Port | Modem (`modempanel.c`, `modem_glue.c`) | Network, Password, Address, IP/mask/gateway/DNS, Reset modem, Defaults, Update firmware | the ESP32-C3 (frankless) |
| D (CP/M) | Drives (`drivepanel.c`) | slots, mount, make, rename, delete, install (I), format | SD card (FatFs), `/DISKS80` |
| H | Hardware (`hwlist`) | the board's and the machine's rows, read only | everything (HWINFO) |
| U | Firmware update (`fwpanel.c`) | file, check, stage, commit | flash, SD card or USB stick |
| T | Demo | whole screen | the terminal's renderer |
| R | Restart, without saving | | the board |
| W (CP/M) | Leave and reset the machine | | the Z80 |

**Saving and loading.**

- One `settings_t` record (the terminal's, flash `0x3fd000`) holds every
  row above. Page 0 is append-only one-byte fields plus text blocks, and
  page 1 (WIFI_MODEM builds) holds the network and SSH texts.
- SET-UP edits a working copy (`setup_t.values`). A panel's Return keeps
  its rows into the copy. Escape puts back what that panel changed.
- F10 or S on the main page saves and applies. Mode and Port restart the
  board. Escape with changes asks first.
- Some changes are previewed before they are saved: the palette, the bell
  and sound levels. The Display mode changes at once and is kept only if
  you press a key (`displayask`).
- Some changes are written at once and are not undone by Escape: the clock
  time (RTC), and the disks and drive sets (SD card).
- The start screen is not SET-UP. It shows the logo, then either the
  terminal, or CP/M's start screen (`cpmboot.c`), which boots from A or
  says what is missing. It has no update key: U is SET-UP's.

### 1b. The TRS-80: the shell's menu

(As it was before o62.8. The menu went with o62.12.5: F12 opens set-up, whose
Machine tab has W, C and K as rows.)

- **Start screen** (10 s): the logo, then the hardware found and a
  countdown. U is the update, any other key starts the machine. A missing
  ROM gives the ROM screen (C/Return to look again, M ROMs, U, R).
- **Opened by:** F12 or Pause (`hot_keys`), or Ctrl+Alt+Del held 2 s. F11
  is the reset button.

**Menu** (`shell.c` `menu_lines`):

| Key | What | Rows | Backed by | Stored in |
|---|---|---|---|---|
| D | Drives (`drivepanel.c`, the same panel) | as the terminal's | SD card `/TRS80` | card |
| V | TRS-80 settings (`optionpanel.c`) | Display (no 720x400), Picture, Colors, Status line (no debug usb/serial), Z80 speed, Blank after | video; the machine | the TRS-80 record (`system_record_t`) |
| M | ROMs (`rompanel.c`, `rombrowser.c`) | slots, files, copy from a stick | SD card ROMS.CFG | card |
| W / C | Reset / cold boot | | the machine | |
| K | Keyboard page (`model4_keys.c`) | whole screen, raw key events | USB keyboard -> the machine's matrix | |
| P | Serial port and printer (`model4_serial.c`) | Serial port use (RS-232 / printer), Port, Baud, Framing, Flow, IPP sends, Job ends, Target | UART0, Zimodem | use: the TRS-80 record; the rest: the **terminal's** record |
| N (WIFI_MODEM) | WiFi modem (the same modem panel, through `wifimodem.c`) | as the terminal's | ESP32 | the terminal's record (page 1) |
| F10 / S | save | | flash | both records |
| U / R | update / restart | | | |

**Saving and loading.**

- V's rows take effect at once. The menu's F10 or S writes the TRS-80's
  record, and the terminal's record too if a platform field changed. Port
  restarts the board.
- Leaving with changes asks first. No answer puts back both the options
  and the platform fields (`put_back`).
- Until the TRS-80 has saved its own record, its Display, Colors and Blank
  after are copied from the terminal's.

**Missing compared with the terminal:** setting the clock and its status
line format, Palette (mono), the sound (k3o.7 pending), the hardware list
after the start, the USB log, and the debug usb/serial status lines.

### 1c. keyview and gfxtest

These have the shell's start screen and menu (U, R, Esc). keyview has no
options, and both say "the settings are never written here". gfxtest adds
M (video mode) as its own key.

### 1d. The mismatch

| Topic | SET-UP | Shell menu |
|---|---|---|
| Layout | bottom box over the screen, rows | mid-screen box of lettered lines |
| Top level | rows of settings + letters | letters only, no rows |
| Opening key | F12/Pause, host CSI | F12/Pause (hot_keys) or Ctrl+Alt+Del 2 s |
| C | Clock and sound | cold boot (also "look at the card" in Drives and ROMs) |
| P | Printer only | serial line + printer |
| N | Telnet | WiFi modem |
| M | (panel.h: "the machine's own page") | ROMs |
| H | hardware | none (start screen only) |
| Live preview | palette/levels only | every V row live |
| Serial fields | main page | P panel |
| Display/colors | one value, terminal's record | own value per firmware, own record |
| Debug options | status debug, usb, serial; USB log | status debug only |

## 2. What is common: widgets by hardware

A **widget** is a pane of rows for one piece of hardware or one function.
It is driven by `panelrows`, edits a working copy, and follows one save
model. The ones in the left column belong to the platform. A firmware
includes or leaves them out (a board without the part leaves them out by
itself), and never writes its own version.

| Platform widget | Rows | Hardware | Today |
|---|---|---|---|
| Display | Display mode (with the firmware's `without` mask; a new one shown at once, then kept by a key (user, 2026-12-17)), Colors, Palette, Blank after, Status line (shown, hidden, the board's debug lines) | HSTX, PLL_SYS, status line | videopanel + model4 V rows |
| Clock | Date, Time, status clock format, seconds, date | RTC (PCF8523, DS3231) or soft clock | clockpanel (top half) |
| Sound | Bell level, Sound chip level, DAC fitted, Stereo | I2S DAC, mixer | clockpanel (bottom half) |
| Line (section 2b) | what is on the line (serial or the WiFi modem), how it runs, the modem's network, what the machine sees on it, the printer | UART0, CTS/RTS, ESP32-C3, Zimodem | SET-UP main rows, printpanel, modempanel, model4 P |
| Storage (section 2b) | drive sets, each with its ROMs; drives; ROM slots; disks on the card | SD card, USB stick | drivepanel + rompanel |
| Diagnostics | USB log | USB host, SD card | SET-UP main rows only |
| Hardware | read-only list | all | hwlist (SET-UP H; shell start screen) |
| Firmware | update, version, restart | flash | fwpanel (already shared) |

**The firmware's own widgets:**

- **Terminal** (terminal firmware): Backspace, Local echo, New line, Terminal
  type, Character set, Columns, and the Telnet/SSH call (its dial-out).
- **CP/M machine**: Mode (terminal/CP/M), Z80 speed, reset/cold boot.
- **TRS-80 machine**: Picture, Z80 speed, Serial port use (RS-232 or
  printer), reset/cold boot, the Keyboard page.
- **keyview / gfxtest**: nothing, or a test page.

Some fields are split across widgets:

- **Serial port use** (TRS-80) and **Printer on TTY2** (CP/M) both answer
  "what the machine sees on the line". The Line widget asks the machine
  for its list (section 2b); no firmware makes its own row.
- **Status line** stays one row, Display's, as SET-UP's: shown, hidden, and
  the debug lines (timing, USB, serial) where the board has them (user,
  2026-12-16). The stored byte stays as it is.
- **Columns** is the terminal's, but Display fixes it. It goes in the
  Terminal widget and shows "fixed by 720x400".

## 2b. Compound widgets: the Line and Storage (user, 2026-12-15)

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
    the ESP32 and flashes it. Baud, Framing and Flow are fixed at 921600
    8N1 RTS/CTS, and the Network sub-pane, Reset, Defaults and Update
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
  in one LINE section (section 2c).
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

## 2c. One settings store, tagged (user, 2026-12-15)

Every firmware keeps a value of the same kind in the same place. The
TRS-80's copy of Display, Colors, Status line and Blank after is wrong, and
goes. Settings are stored in tagged sections, each tied to the widget that
edits it. A section that belongs to one machine carries that machine's tag.

**Rules:**

- **Platform sections** (one per platform widget: Display, Clock, Sound,
  Line, Diagnostics) are read and written by every firmware.
- **Machine sections** carry a machine tag, a well-known value in the
  platform layer (`src/settings/machine_tag.h`). A firmware reads the
  platform sections and its own machine's.
- **What a firmware does not understand, it drops when saving** (user,
  2026-12-15): another machine's section, a section or field key it does
  not know, a field its build leaves out (the WiFi modem's network on a
  board without one). So a record holds at most one machine section: the last
  writer's. Switching firmware and saving there loses the other machine's
  own settings. The platform's are kept.
- Which machine uses the serial line, and for what, is a machine setting.
  How the line runs (rate, framing, flow) is a platform setting.
- Display, Colors, Palette, Status line and Blank after are the board's:
  one value for every firmware. A mode a machine cannot use (720x400 for
  the TRS-80) is shown in that firmware's Display row as fixed: the
  machine uses the nearest mode and the row says why.

**Where, and the old settings** (user, 2026-12-15: old firmware is never
put back after this update):

- ~~The store reuses the terminal's pair of sectors~~ (changed by o62.7.3,
  below: the store is in pair 3, and pairs 0-2 retire.) Every firmware reads
  and writes it.
- The other pairs are no longer used once every firmware has moved. They
  are erased once and stay reserved.
- Old settings are not imported. The new header tells the formats apart:
  a slot that starts with the old magic "DVTS", or anything else that is
  not a valid "DVTB" record, does not count.
- **When neither slot holds a valid DVTB record** (the first start after
  the update, a newer format version, or both slots damaged), the firmware:
  1. starts with every default, and the Display mode the monitor had
     (the board's default);
  2. erases pairs 1-3 (the terminal's pair only on the save);
  3. opens set-up at once, before the machine starts, saying "Settings
     were reset: set up and save (F10)".

  It does this again at each start until set-up saves a record.

The CLAUDE.md rule "Settings are append-only" becomes "section tags and
field keys are never reused or given another meaning". It is rewritten in
step 1.

**While the firmwares move, feature by feature (bd o62.7.3, user
2026-12-16).** The firmwares do not all switch at once: each gets the new
set-up behind a key of its old one, and its old rows go as their settings
move to the store. So the old records stay in use meanwhile, and the
plan above changes:

- **DVTB lives in pair 3** (`NVFLASH_PAIR_SETTINGS`, the old spare pair,
  0x3f7000-0x3f8fff on 4 MB boards) from the start, not in pair 0, and stays
  there. Every firmware reads and writes it there (`system_settings_slots`).
  Nothing is ever moved or copied between pairs, and the flash used is the
  same.
- **Pairs 0-2 keep the old records** (the terminal's DVTS, gfxtest's and the
  TRS-80's own) for the settings not moved yet. A setting is in one store
  only: when it moves, its old row goes from that firmware's old set-up,
  and the firmware reads it from DVTB (`system_start`, o62.7.5).
- **The first start's erase of the other pairs** waits for the clean-up
  (o62.12.2): pairs 0-2 are retired then, erased once and never reused.
  Until then a start without a DVTB record uses the defaults for the moved
  settings and leaves pairs 0-2 alone.
- **Clear all saved settings** erases pairs 0-3, the old records too: every
  firmware starts from its defaults.
- **Done (o62.12.2, o62.12.4; user 2026-12-17: a clean break from v0.20.3):**
  nothing writes pairs 0-2 (o62.12.2) and nothing reads them (o62.12.4): a
  board from v0.20.3 or earlier starts as a new one, set-up first. They are
  not erased at the first start; Clear all still erases them with pair 3 (one
  erase over every pair, no code of their own). Never reused.

### The format, byte by byte

All numbers are little-endian. A slot is one 4 KB flash sector. The record
starts at the sector's first byte; whatever follows it is erased (FFh).

**Record header (16 bytes):**

| Offset | Size | Field | Value |
|---|---|---|---|
| 0 | 4 | magic | `44 56 54 42`, "DVTB" (the old format is "DVTS") |
| 4 | 2 | version | `0001`. A reader takes only versions it knows; any other is "no valid record" |
| 6 | 2 | body length | bytes of items after the header, 0 to 1008 (`SETTINGS_BODY_MAX`) |
| 8 | 4 | sequence | one more than the newer slot's at the last save; 1 on the first |
| 12 | 4 | CRC-32 | IEEE (zlib's `crc32`, `src/common/crc32.h`) over bytes 0-11, then the body |
| 16 | n | body | items, back to back |

The record is at most 1024 bytes: four 256-byte flash pages, programmed
after the sector is erased. Today's settings need at most about 620 bytes
(the terminal firmware on a WIFI_MODEM board, every text at its longest;
the sizes are in the tables below).

**Item: one header for everything** (user, 2026-12-15). Sections, machine
sections and fields are all items with the same 4-byte header, so one
struct reads and writes every level, and a group can later be nested
inside a section without changing the format.

| Offset | Size | Field |
|---|---|---|
| 0 | 2 | tag |
| 2 | 2 | length: bytes of the value after this header |
| 4 | length | value: a field's bytes, or a list's items back to back |

```c
typedef struct {
	uint16_t tag;    // SETTINGS_LIST: the value is items
	uint16_t length; // of the value
} settings_item_t;   // then the value
```

**Tags.** Bit 15 (`8000`, `SETTINGS_LIST`) says the value is a list of
items. The other 15 bits are the item's number, which means something only
inside its parent (the body counts as the parent of the sections).
`0000` and `FFFF` (erased flash) are never used.

At the top level, the body holds only lists:

| Tag | Item | Widget |
|---|---|---|
| `8001` | DISPLAY | Display |
| `8002` | CLOCK | Clock |
| `8003` | SOUND | Sound |
| `8004` | LINE | Line: the serial line, the WiFi modem, the printer |
| `8005` | DIAG | Diagnostics |
| `8006`-`BFFF` | future platform sections | |
| `C000` + machine tag | the machine's section | the firmware's Machine widgets |

Machine tags (`machine_tag.h`, 1 to 3FFEh): `0001` Z80_CPM (the terminal
firmware: the terminal and the CP/M machine), `0002` TRS80_M4, `0003`
KEYVIEW, `0004` GFXTEST, `0005` X86 (reserved). So Z80_CPM's section is
tagged `C001`, the TRS-80's `C002`.

Inside a section, a field's tag is its key, `0001`-`7FFF`, never reused or
given another meaning. A tag with bit 15 set inside a section would be a
nested group of fields; none is used yet. A reader descends at most 4
levels deep (the body, a section, a group, its fields), and a deeper record
is not valid.

Each field key has a fixed kind, set by the platform's or the machine's
field table:

| Kind | Length | Value |
|---|---|---|
| choice | 1 | the setting's value as `settings_fields` lists it (not the position in the list) |
| text | 0 to its maximum | printable ASCII (20h-7Eh), no NUL, no padding |
| address | 4 | an IPv4 address, first byte first (192.168.1.10 is `C0 A8 01 0A`) |

A field costs 4 bytes plus its value: a choice is 5 bytes.

**Writing.**

- The writer puts every field it knows, defaults included, so a record is
  complete for its writer.
- The order is: platform sections by tag, then the writer's machine
  section; inside a list, items by tag. A tag appears once in its list.
- It writes nothing it does not understand.
- Save sequence: pick the slot that does not hold the newer valid record;
  erase it; program the pages; read them back and compare. On a mismatch,
  the save fails and set-up says so. The other slot still holds the record
  before.

**Reading.**

1. **Pick the slot.** A slot is valid if all of these hold:
   - the magic is "DVTB";
   - the version is known;
   - the body length is at most 1008;
   - the CRC matches;
   - the items parse: every item's length fits inside its parent's value,
     every list's items fill it exactly, and the lists are at most 4 deep.
     This is checked for every item, known or not, as it needs only the
     headers.

   If both are valid, the one with the larger sequence (serial-number
   arithmetic: `(int32_t)(a - b) > 0`) wins. If neither is valid, there is
   no record: see "When neither slot holds a valid DVTB record" above.
2. **Fill the structs from defaults**, then apply the items:
   - Skip an item whose tag is unknown in its list, or another machine's
     section.
   - Skip a field whose length does not suit its kind, or whose value is
     not one of the choices (a text with a byte outside 20h-7Eh, a choice
     not in the list), or whose list bit does not match the table. That
     setting keeps its default.
   - A repeated tag in a list is a writer's bug: the first one wins.
3. **Fixing up.** Settings that depend on each other are not corrected in
   the store. They are fixed when used, as `settings_in_use` and
   `settings_field_fixed` do now: Columns under ADM-3A, the serial line
   under the WiFi modem.

### The fields

The key numbers are the proposal, written short (01 is the field tag
`0001`); once a firmware with them is released, they are fixed for good.
The sizes count every header, each text at its longest. "Today" is the `settings_t` member or program
setting each one replaces.

**DISPLAY `8001`** (29 bytes):

| Key | Kind | Setting | Today |
|---|---|---|---|
| 01 | choice | Display mode | `display` |
| 02 | choice | Colors | `colors` |
| 03 | choice | Palette | `palette` |
| 04 | choice | Blank after | `blank_after` |
| 05 | choice | Status line: 1 shown, 0 hidden, 2 timing, 3 USB, 4 serial debug | `status_line` |

`display_was` is gone: it existed only for older firmware's records.

**CLOCK `8002`** (19 bytes): 01 status line clock (`clock`), 02 seconds
(`clock_seconds`), 03 date (`clock_date`). The time itself is the RTC's
and is not stored here.

**SOUND `8003`** (24 bytes): 01 bell level (`bell`), 02 sound chip level
(`sound_level`), 03 DAC fitted (`sound_dac`), 04 stereo (`sound_stereo`).

**LINE `8004`** (at most 242 bytes). Its keys come in groups, so each
part of the chain can grow:

| Key | Kind | Setting | Today |
|---|---|---|---|
| 01 | choice | Mode: 0 raw serial port, 1 WiFi modem + printer support; later modes take new values | `port` (and, on boards without the modem, whether the printer is on) |
| 02 | choice | Baud (the same index values) | `baud` |
| 03 | choice | Framing | `framing` |
| 04 | choice | Flow | `flow` |
| 05 | choice | Modem (mode 1): 0 bare Zimodem on the port, 1 managed (WIFI_MODEM builds) | new |
| 10 | choice | IPP sends: text or raw | `printer_text` |
| 11 | choice | Job ends after | `printer_idle` |
| 12 | text, max 63 | Printer target | `printer_target` |
| 20 | text, max 32 | network (SSID), WIFI_MODEM | `wifi_ssid` |
| 21 | text, max 63 | password, WIFI_MODEM | `wifi_password` |
| 22 | choice | addressing: DHCP or static | `wifi_addressing` |
| 23 | address | IP address | `wifi_address` |
| 24 | address | subnet mask | |
| 25 | address | gateway | |
| 26 | address | DNS server | |

Keys 20-26 are written only by WIFI_MODEM builds; a build without it reads
05 as 0 (bare) whatever is stored. A later mode's own
fields take a new key group (30-3F, ...); the static addresses are
kept under DHCP too, as now. Which use the machine makes of the line is in
its own section (09 for Z80_CPM, 03 for TRS80_M4).

**DIAG `8005`** (9 bytes):

- 01 not used: it was the status line's debug, now DISPLAY's 05.
- 02 USB log (`usb_log`).

**Z80_CPM `C001`** (the terminal firmware; at most 273 bytes):

| Key | Kind | Setting | Today |
|---|---|---|---|
| 01 | choice | Mode: terminal or CP/M machine | `mode` |
| 02 | choice | Z80 speed | `cpu_speed` |
| 03 | choice | Columns | `columns` |
| 04 | choice | Backspace sends | `backspace` |
| 05 | choice | Local echo | `local_echo` |
| 06 | choice | New line (LNM) | `newline` |
| 07 | choice | Terminal type | `term_type` |
| 08 | choice | Character set | `charset` |
| 09 | choice | Line use: TTY2 serial port or printer (the Line widget; CP/M mode's, kept as it was by a save in terminal mode, whose list is the host alone) | `printer` |
| 0A | choice | Telnet | `telnet` |
| 0B | choice | Call protocol | `call_proto` |
| 0C | text, max 40 | Telnet terminal type | `telnet_type` |
| 0D | text, max 63 | Host | `telnet_host` |
| 0E | text, max 32 | SSH user (WIFI_MODEM) | `ssh_user` |
| 0F | text, max 63 | SSH password (WIFI_MODEM) | `ssh_password` |

**TRS80_M4 `C002`** (19 bytes):

- 01 Picture: stretched or as on its tube (`MODEL4_STRETCH`).
- 02 Z80 speed (`MODEL4_SPEED`).
- 03 line use: RS-232 or printer, edited by the Line widget (`MODEL4_SERIAL`).

**KEYVIEW `C003`:** no fields yet; the section is written empty (4 bytes),
so the record says who wrote it.

**GFXTEST `C004`:** no fields; the section is written empty (4 bytes), so
the record says who wrote it. (Planned: 01 the video mode a key kept. Dropped
in o62.11: the Display widget's mode is every firmware's, and a second,
gfxtest's own, mode would fight it: set-up would show one mode while the
output had the other. A mode M or F1-F6 keeps lasts until a restart.)

### An example

A Sock board after the terminal firmware saved, at sequence 7. Only some of
the body is shown:

```
44 56 54 42  01 00  xx xx  07 00 00 00  cc cc cc cc    header: DVTB, version 1, body length, seq 7, CRC
01 80 19 00                                            DISPLAY (8001), 25 bytes of items
   01 00 01 00  01                                     Display mode = 1 (1024x600)
   02 00 01 00  01                                     Colors = 1 (green)
   03 00 01 00  00                                     Palette = color
   04 00 01 00  0a                                     Blank after = 10 min
   05 00 01 00  01                                     Status line shown
02 80 0f 00                                            CLOCK (8002), 15 bytes
   01 00 01 00  18                                     24 h
   02 00 01 00  00                                     no seconds
   03 00 01 00  01                                     ISO date
...
04 80 2d 00                                            LINE (8004), 45 bytes
   01 00 01 00  00                                     mode: raw serial port
   02 00 01 00  08                                     115200 (value 8)
   03 00 01 00  00                                     8N1
   04 00 01 00  00                                     no flow
   05 00 01 00  00                                     modem: bare (fixed on the Sock)
   10 00 01 00  01                                     IPP sends text
   11 00 01 00  1e                                     job ends after 30 s
   12 00 06 00  70 72 3a 36 33 31                      target "pr:631"
...
01 c0 ..                                               Z80_CPM's section (C001)
```

If the TRS-80 firmware then reads this record, it takes DISPLAY ... DIAG
and skips C001. Its own fields start at their defaults. When it saves, the
record has the platform sections and C002 only.

### In the code

- **The tables:** `settings_field_t` gains its section and key. The
  platform's table lives in `src/settings`, and each machine's table in its
  program. The widget that edits a section uses the same table, so field,
  widget and storage are described in one place.
- **In RAM:** one C struct per section: the widget's working struct
  from bios-ui (`bios_display_t`, `bios_line_t`, ..., the machine's own). Only load and save walk
  the tags, so code that uses the settings reads plain fields as it does
  now.
- **The code:** `settings_store.c` (portable, host-tested; bd o62.7.1)
  has the DVTB header itself: `record.c`'s payload length is a byte, and
  it goes with the old records. The flash is behind `settings_slots_t`
  (read a slot, erase and write one; `system_spare_slots` over
  `nvflash_write_len`, 1 KB records). `bios_store.c` (bios-ui, o62.7.2)
  makes its tables from a `bios_config_t`: a section for each widget's
  tag (several widgets may share one; a row may name another section,
  `bios_field_t.section`) and the machine's (`bios_config_t.machine`,
  written even empty), checked as they are made (keys once in a section,
  a key on every stored row, kinds and sizes, the record at its longest).
  Until o62.7, keyview alone saves, to the spare pair
  (`NVFLASH_PAIR_SPARE`, 3), and reads it at its start before
  `video_init`; with no record of its own yet it starts from the
  terminal's values.
- **Host tests:**
  - a record round-trips;
  - another machine's section, an unknown tag, an unknown key and a bad
    length are dropped;
  - a choice not in the list falls back to its default;
  - a DVTS slot or an erased slot means no record, and set-up opens;
  - a torn write leaves the other slot in use;
  - sequence numbers wrap correctly.

**Clear all saved settings** erases pairs 0-3 and restarts the board. The
next start then finds no record, and set-up opens with the defaults.

## 2d. Coverage map: every setting today, and where it goes (bd o62.2.7)

The check list for moving every firmware to the frame. Each row is one
thing a user can set or do today, on the terminal's SET-UP and its panels
(`settings_fields[]`, the V, C, P, N, D, H, U, T, R, W keys, the Modem
panel) or the shell's menu (the TRS-80's `model4_fields[]`, D, M, K, P, N,
W, C; gfxtest's M). It names the widget and tab that take it, its store
section and key (section 2c), the ticket that builds it, and its state:

- **done:** built in bios-ui and shown by keyview (o62.2.1-o62.2.6; the
  tour is `test/harness/keyview-tour.txt`). Saved for real by keyview
  (o62.7.2: its record in the spare pair), and on the boards some hooks
  only keep the value until o62.9 (named in the row).
- **keyview:** a platform row still to build; keyview will show it (a
  demo use, a dummy card or slots where it has none of its own).
- **machine:** the machine's own: built with its firmware's move (o62.5
  the terminal, o62.8 the TRS-80 and gfxtest), never in keyview.

A row with no ticket would be a setting lost in the move: there are none.
Updated as each ticket lands.

### Platform: Display (DISPLAY `8001`)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Display mode | V Display; TRS-80 V (no 720x400: `display_without`); gfxtest M (its own, below) | Display, Display; shown at once, kept by a key | 01 | o62.2.1 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Colors | V Colors; TRS-80 V | Display, Display | 02 | o62.2.1 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Palette | V Palette (the TRS-80 has none) | Display, Display | 03 | o62.2.1 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Blank after | V Blank after; TRS-80 V | Display, Display | 04 | o62.2.1 | done; on the boards since o62.9 (`src/system/bios_board.c`); the terminal: moved (o62.5.1, SET-UP's B) |
| Status line | main row (shown, hidden, debug, debug usb, debug serial); TRS-80 V (no usb/serial) | Display, Display: the debug lines the board offers (`bios_board_t.status_debug`) | 05 | o62.2.1, fixes | done; on the boards since o62.9 (debug lines: the program's); the terminal: moved (o62.5.1, SET-UP's B) |
| Display before | `display_was`, no row (older firmware's records) | none: dropped | - | o62.7 | dropped with the old record; the terminal's start-up question gone (o62.5.1) |

### Platform: Clock and Sound (CLOCK `8002`, SOUND `8003`)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Date, Time | C Date, Time (the TRS-80 has none) | Clock, Clock & Sound; Main's Date and Time read only | not stored: the RTC's | o62.2.2 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| RTC chip kept by | C (its note) | Clock: Kept by; Main's RTC | - | o62.2.2, .2.5 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Status line clock | C | Clock | CLOCK 01 | o62.2.2 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Seconds | C | Clock | CLOCK 02 | o62.2.2 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Date (before the time) | C | Clock | CLOCK 03 | o62.2.2 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Bell | C (the TRS-80 has none) | Sound, Clock & Sound (boards with a DAC) | SOUND 01 | o62.2.3 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Sound chip | C | Sound | SOUND 02 | o62.2.3 | done; the chime is still NULL on the boards; the terminal: moved (o62.5.1, SET-UP's B) |
| Sound DAC | C | Sound | SOUND 03 | o62.2.3 | done; the terminal: moved (o62.5.1, SET-UP's B) |
| Stereo | C | Sound | SOUND 04 | o62.2.3 | done; the terminal: moved (o62.5.1, SET-UP's B) |

### Platform: Diagnostics, Hardware, Firmware, Exit (DIAG `8005`)

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| USB log | main row (the TRS-80 has none) | Diagnostics, Diagnostics | DIAG 02 | o62.2.4 | done; on the boards since o62.9 (`src/system/bios_board.c`); the terminal: moved (o62.5.1, SET-UP's B) |
| Hardware list | H; the start screens | Hardware, Diagnostics (Hardware found); Main's summary | - | o62.2.5 | done (board rows; a machine's rows with its move); the terminal: moved (o62.5.1, SET-UP's B) |
| Firmware update | U (SET-UP, the shell's menu and start screen) | Firmware, Exit (Update the firmware) | - | o62.2.6 | done; the only place (o62.12.6: the start screens' B opens set-up) |
| Save, discard, defaults | F10/S, Esc, (none) | the frame: F10, Esc, F9; Exit's rows | - | o62.1 | done |
| Restart | R | Exit (Restart the board) | - | o62.1 | done; the terminal: moved (o62.5.1, SET-UP's B) |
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
| Drives: mount, make, rename, delete | D (both firmwares) | Storage | DRIVES.CFG | o62.4.1 | done (keyview's demo drives) |
| Install built-in disks, format the card | D's I and format | Storage's actions | - | o62.4.1; o62.5, o62.8 (each firmware's disks) | keyview |
| ROM slots, files, copy from a stick | TRS-80 M (the CP/M machine has none) | Storage: ROM slots (no address editing yet) | ROMS.CFG | o62.4.2 | done (keyview's demo slots) |
| Drive sets (save, remove, pick) with ROM lines | D's sets (drives only) | Storage: Set | SETS/*.SET | o62.4.3 | done (keyview) |

### The terminal's machine (Z80_CPM `C001`): o62.5

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Mode (terminal, CP/M) | main row | CP/M, Machine | 01 | o62.5 | machine |
| Z80 speed | main row | CP/M, Machine | 02 | o62.5 | machine |
| Columns | V Columns | Terminal, Machine (fixed by a mode with 80 only) | 03 | o62.5 | machine |
| Backspace sends | main row | Terminal | 04 | o62.5 | machine |
| Local echo | main row | Terminal | 05 | o62.5 | machine |
| New line (LNM) | main row | Terminal | 06 | o62.5 | machine |
| Terminal type | main row | Terminal | 07 | o62.5 | machine |
| Character set | main row | Terminal | 08 | o62.5 | machine |
| Telnet | N Telnet | Line: the terminal use's own rows | 0A | o62.5.3 | done |
| Protocol | N Protocol | Line: the use's own rows (the call window's default) | 0B | o62.5.3 | done |
| Telnet terminal type | N Terminal type | Line: the use's own rows (the call window's default) | 0C | o62.5.3 | done |
| Host, Call (F11 dials) | N Host, Call; F11 in terminal mode | Line: the use's own rows (Host to call, the default); F11's call window (a `bios_dialog_open` over the terminal: Host, Protocol, SSH login, Terminal type, Connect; the call and Hang up; never saved) | 0D | o62.5.3 | done |
| SSH user, password | N (WIFI_MODEM) | Line: the use's own rows; the call window | 0E, 0F | o62.5.3 | done |
| Demo | T | Exit (the terminal's) | - | o62.5.5 | done (F12 opens the frame: SET-UP's page is gone) |
| Reset the machine | W; F11 in CP/M mode | CP/M, Machine | - | o62.5 | machine |
| HWINFO's machine rows (Z80 memory, drives, sound chip, printer, modem) | H | Hardware: the machine's rows | - | o62.5 | machine |

### The TRS-80's machine (TRS80_M4 `C002`) and gfxtest (GFXTEST `C004`): o62.8

| Setting | Today | Widget, tab | Key | Ticket | State |
|---|---|---|---|---|---|
| Picture | V | TRS-80, Machine | 01 | o62.8 | machine |
| Z80 speed | V | TRS-80, Machine | 02 | o62.8 | machine |
| Its copies of Display, Colors, Status line, Blank after | V (its own record) | the platform's Display: one value for every firmware | DISPLAY | o62.7, o62.8 | machine (the copies go) |
| Serial port use (RS-232, printer) | P (its own record) | the Line: Use | 03 | o62.8.4 | done; P and N gone with it. Its old record was read once for it until o62.12.4, which dropped that: the use starts at RS-232 |
| Keyboard page | K | TRS-80, Machine (a page) | - | o62.8 | done (o62.12.5): `bios_page`, the shell's `shell_page_t` over set-up |
| Reset, cold boot | W, C; F11 | TRS-80, Machine | - | o62.8 | machine |
| Clock, Palette, sound, USB log, debug lines, hardware list | none (missing today, section 1b) | the platform's widgets | - | o62.8 | gained by taking them |
| gfxtest's video mode | M (kept by a key, its GFXT record) | the platform's Display: M and F1-F6 only try a mode, until a restart | DISPLAY 01 | o62.11 | done: GFXTEST is written empty; the GFXT record is not read |

## 3. The frame (all firmwares)

```
 Main   Display   Clock & Sound   Line   Storage   Machine   Diagnostics   Exit
+--------------------------------------------------------+---------------------+
| Display mode            [1024x600]                     | help for the        |
| Colors                  [green]                        | selected row        |
| Palette                 [color] mono                   |                     |
| Blank after             < 10 min >                     |                     |
| ...                                                    |                     |
+--------------------------------------------------------+---------------------+
 Tab tab  Up/Down row  Left/Right/Space change  Return sub-pane  F10 save  Esc exit
```

**Tabs** (each holds one or more widgets, in an order the platform sets;
an empty tab is not shown):

- **Main:** firmware, version, board, the time (the Clock widget's
  Date/Time), the hardware summary. This is AMI's "Main".
- **Display:** Display, plus the firmware's view rows (Columns, Picture).
- **Clock & Sound:** Clock, Sound.
- **Line:** the Line widget, with the machine's uses (the terminal's call
  among them) and the modem's network as a sub-pane.
- **Storage:** the Storage widget: sets with their ROMs, drives, ROM slots
  (written to the card at once, as now).
- **Machine:** the firmware's own widgets (Terminal, CP/M, TRS-80, its
  Keyboard page, reset, cold boot).
- **Diagnostics:** Diagnostics, Hardware.
- **Exit:** Save and exit, Exit without saving, Load defaults, Firmware
  update, Restart, Demo (terminal), and **Clear all saved settings** (user,
  2026-12-15: a safety net). This erases every settings pair
  (`NVFLASH_PAIR_*` 0-3), asks twice, then restarts the board with the
  defaults. Files on the card (disks, sets, DRIVES.CFG, ROMS.CFG) stay.

**Keys** follow the BIOS convention:

| Key | Action |
|---|---|
| Tab / Shift+Tab | next / previous tab, round (user, 2026-12-15) |
| Up/Down | change row |
| Left/Right, Space | change a choice (as today) |
| Return | open a sub-pane or run an action |
| Esc | back one level; on the tabs, exit (asks if there are changes) |
| F10 | save and exit |
| F9 | load defaults |
| F12/Pause | open and close |

Tab is a byte (09h) the panels already get, and Shift+Tab is ESC [ Z,
which `panel_keys_input` will need to decode. Left/Right keep their
meaning in the rows, so panelrows does not change. The letters V, C, P, N,
M and D go away; they conflict today, as the 1d table shows.

The keys that open set-up (F12/Pause, Ctrl+Alt+Del held, the host's
`CSI ? 999 ~`) and F11 stay as they are. They belong to the firmware, not
to the frame, and a machine may limit them (user, 2026-12-15).

**Save model** (one model for all firmwares, panel.h's rules kept):

- The working copy covers the platform sections and the firmware's
  machine section. Changes are shown at once where they can be (colors, levels,
  status line), and nothing is written until F10.
- The Display mode keeps `displayask`.
- What lives on the card (disks, ROMs) and the clock's time are written at
  once, as now.
- A field that restarts the board says so on its row.

**Size:** full screen, 24 rows plus the status line (user, 2026-12-15).
While set-up is open the machine stands still, as it does under the shell's
menu and in SET-UP in CP/M mode today. In terminal mode the host's bytes are
held back by flow control, or taken into the terminal unseen; this is
decided in step 5. Over the terminal the stash holds all 24 rows (today:
about 19), which costs memory (section 5).

## 4. The code shape: bios-ui (user, 2026-12-15)

The work goes **glass back** (user, 2026-12-15): first what is on the
screen and the API a firmware builds it with, then the structures behind
it, and only then today's data mapped into them. Going data first would
tie the frame to how the settings are kept today.

The frame, its API and its structures are one library, **bios-ui**:
`src/bios-ui/`, the CMake target `dvt_bios_ui` (portable, host-tested,
cold code in the firmware: `*libdvt_bios_ui.a:*` in the ld patterns).

- **The frame** (`bios.c`, `bios.h`): the tab bar, the pane box, the help
  column, the foot, the message line, the dialogs (save?, a restart
  notice, the two questions of Clear all), the keys (section 3) and the
  sub-pane stack (Return opens one, Esc goes back). Full screen, drawn on a
  `screen_t`, at 80 and 132 columns.
- **The core structures** (`bios.h`):
  - `bios_choice_t`: a choice's name, values and labels (what
    `settings_field_t` is today, without the page).
  - `bios_field_t`: one row: its kind (choice, text, secret, address,
    action, sub-pane, read-only text), its name, its help, its flags
    (restarts the board, shown at once), and where its value is: an
    offset into the widget's working struct. Room is left for the store's
    key (step 5), so mapping it later adds a number and changes no row.
  - `bios_widget_t`: a title, the tab it goes on, `present()`, its fields
    (a table, or a `rows` function for lists such as the drives), its
    working struct (size, defaults, the copy at opening, to tell changes
    and put them back), and hooks: `apply` (show at once), `enter` (an
    action or sub-pane), `later` (slow work from the main loop) and
    `changed`/`put_back` (what it keeps outside its struct: the card,
    the clock's time).
  - `bios_config_t`: the firmware's title, its widgets in tab order, and
    hooks: `save` (all working structs; false: it failed), `restart`,
    `close`, `clear_all`.
- **The platform widgets** (`w_display.c`, `w_clock.c`, `w_sound.c`,
  `w_diag.c`, `w_hardware.c`, `w_firmware.c`, `w_exit.c`, then
  `w_line.c`, `w_storage.c`): portable. Each one's working struct is the
  struct its settings section gets in step 5 (`bios_display_t`, ...).
  The hardware is reached through a board table (`bios_board_t`: set the
  palette, the video mode, the clock's time, the levels, the hardware's
  rows ...), filled in by `src/system/bios_board.c` on the RP2350 and by
  the host harness in tests. The existing panels' logic is used where it
  fits (fwpanel, hwlist, displayask, drivepanel, rompanel, wifimodem).
- **The keys:** panel.c's decoder, extended with Shift+Tab (ESC [ Z),
  F9 (ESC [ 20 ~) and F1 (ESC O P, ESC [ 11 ~), used by bios-ui while the
  old screens still are; it moves into bios-ui when they go.
- **F1** (user, 2026-12-16): the help column holds about ten lines; help
  longer than that ends in "... more: F1", and F1 shows the row's whole help
  in a box over the panes, as high as its text. Any key closes it and does
  nothing else.
- **A firmware's own widgets** are written in the program
  (`apps/<name>/*_widgets.c`) against the same `bios_widget_t`.
- `shell.c` keeps the start screen, the boot window, the card and the
  guest's keys; its menu, option panel and program panels give way to the
  frame. `setupflow.c` becomes the terminal's driver of the frame (the
  host's open, the demo, the stash, the display question).

## 5. Constraints

- **SRAM:** the frame and widgets are cold code (ld patterns). Their state
  goes in one union, as setupflow's, so only the open pane's is kept.
  Full-screen stash at 80 columns: about +1 KB over today. At 132
  columns over the alternate screen it already falls short and blanks;
  keep that rule. Check `__end__` on the adalogger Feather (12.6 KB
  headroom).
- **Settings:** the new store (section 2c) replaces the append-only
  payload; its tags and keys are never reused.
- **Keys arrive inside the USB stack.** Slow work stays in `later` and
  `setupflow_poll` / `shell_poll`, as now.
- **The host's `CSI ? 999 ~`** and VT100-only key bytes (SET-UP always
  takes ANSI keys) still work. F9 needs adding to `panel_keys_input`
  (ESC [ 20 ~).
- **Tests:** test_setup, test_shell, test_panelrows and the harness
  scripts change with it. docgen's SET-UP screenshots are regenerated.
- **Guide:** `terminal/setup.md`, `trs80/settings.md`,
  `platform/troubleshooting.md`, `hacking/machines.md` (o62 lists them)
  become one platform page for the frame. Each machine's page lists its
  Machine tab.

## 6. Steps (beads under o62), glass back (user, 2026-12-15)

Every common piece of hardware is set up in the test bed, keyview, before
any other firmware moves (user, 2026-12-15). keyview's F10 writes its
record to the spare pair (o62.7.2) until step 5 moves every firmware to
pair 0.

1. **bios-ui: the frame, the API and the core structures** (o62.1;
   section 4). The tabs, panes, help, foot, messages, dialogs, keys and
   sub-panes; `bios_field_t`, `bios_widget_t`, `bios_config_t`; the save
   model over working structs (changes, put back, F9 defaults, F10, Esc
   asks). Host tests (`test_bios`) and a harness machine for keyview, so
   that each step's screens can be looked at as pictures. keyview opens the
   frame with Main (its firmware, version and board) and Exit.
2. **The platform widgets without a machine, in keyview** (o62.2):
   Display, Clock, Sound (where the DAC is), Diagnostics, Hardware,
   Firmware, and Exit with Clear all (its flash part comes in step 5),
   each acting on the hardware through `bios_board_t`.
3. **The Line widget, in keyview** (o62.3; section 2b): the line modes,
   the line, the managed modem's network, the printer, and the
   `line_use_t` list (keyview has none).
4. **The Storage widget, in keyview** (o62.4; section 2b): sets with
   their ROM lines, drives and ROM slots in one pane, over the card
   (written at once, as now); keyview gets a demo slot list. Done
   2026-12-16 (as built: section 2b), hardware-checked by the user the same
   day (`bios-test-plan.md`, with o62.7.2's).
5. **The DVTB store, and today's data mapped in** (o62.7; section 2c):
   the widgets' structs become the sections, each field gets its key; the
   record in the terminal's pair, machine tags, dropping what a firmware
   does not know, first start (defaults, pairs 1-3 erased, set-up opened),
   Clear all. Every firmware switches at once, as they share the pair:
   `settings_t`'s platform members are replaced by the section structs,
   the terminal's own members stay until step 7, the TRS-80's copies go.
   keyview saves for real from here.
6. **The TRS-80 and gfxtest on the frame** (o62.8): the TRS-80's Machine
   tab (Picture, speed, reset, cold boot, Keyboard page), its line uses
   (RS-232, printer), its install writing sets with ROMs. The shell's
   menu, optionpanel and `model4_serial.c` go. It gains the debug options
   and the clock. Then gfxtest.
7. **The terminal on the frame** (o62.5): Terminal and CP/M widgets, its
   line uses (the terminal's host with the call; TTY2 serial or printer),
   Storage without ROMs, the demo in Exit; its own section's struct.
   `setup.c`'s main page and the old panels are retired. SRAM on every
   board.
8. **Guide pages, screenshots, CLAUDE.md** (o62.6); o62 closed.

The third firmware is then only its Machine widgets and the list of
platform widgets it takes.

**Tickets, re-planned 2026-12-16 (user):** an epic per firmware, each
moving its settings to DVTB, its set-up to the frame, updating its own guide
pages and removing what only it used; shared old code goes in a clean-up
epic once all have moved.

| Epic | Tickets |
|---|---|
| o62.7 Platform: the shared store | .3 DVTB in pair 0, keyview off the spare pair; .4 first start, Clear all; .5 system_start through bios_store |
| o62.9 Platform: board hooks on the RP2350 | .1 Display; .2 Clock and Sound; .3 Diagnostics and Exit; .4 Line (after o62.3.4). Storage needs none |
| o62.8 TRS-80 | .1 settings; .2 Machine tab; .3 Storage with ROMs, Install's sets; .4 Line uses; .5 debug, USB log, clock; .6 retire its menu; .7 tests, guide |
| o62.11 gfxtest | one ticket: GFXT -> C004, its mode, the tour |
| o62.5 Terminal | .1 settings; .2 Terminal and CP/M widgets; .3 Line uses; .4 Storage, CP/M Install; .5 opening, host bytes, demo; .6 SRAM; .7 retire its SET-UP; .8 tests, guide |
| o62.12 Clean-up | .1 old panels, the shell's menu; .2 old settings written no more; .4 nor read (record.c, system_record_t, the import paths); .5 the TRS-80's menu; .6 the update's box; .7 code nothing uses; .3 the key decoder into bios-ui; o62.6 the final docs sweep |

Dependencies are between tickets, never on epics (a blocked parent hides its
children from bd ready).

## 7. Decisions and open questions

Decided (user, 2026-12-15):

- **Tabs:** Tab and Shift+Tab cycle them; Left/Right still step a choice.
- **Size:** full screen, and the machine stands still while set-up is open.
- **keyview** may write the platform's settings. Exit gets Clear all saved
  settings.
- **Opening keys:** F12/Pause, Ctrl+Alt+Del held, the host's sequence and
  F11 stay as they are; a machine may limit them.
- **One settings store** for every firmware (section 2c). Display, Colors,
  Palette, Status line and Blank after are the board's; machine settings
  are in sections tagged by machine.
- **Old settings** are not imported. The store reuses the terminal's pair;
  pairs 1-3 are erased. With no valid DVTB record, set-up opens with the
  defaults. What a firmware does not understand it drops on save.
- **Format:** a 16-bit version; one 4-byte item header (tag, length) for
  sections, machine sections and fields alike, so one struct covers every
  level and groups can nest later.
- **Compound widgets** (section 2b): the serial line, the WiFi modem and the
  printer are one Line widget, and what the machine sees depends on the
  use chosen. Drives and ROMs are one Storage widget, and a drive set
  carries the ROMs it needs.
- **Line modes:** raw serial port, and WiFi modem + printer support. More
  may come; the modes are a table, and uses ask for capabilities.
- **Mode 1's Modem setting:** managed (the frankless's module: started,
  flashed, line fixed, network pane) or a bare Zimodem on the port (every
  board; the line's settings the user's, no flashing). Printing and
  dialing work with both.

Still open, decided in their steps:

- Terminal mode while set-up is open: the host's bytes held back by flow
  control, or taken in unseen (step 5).
- The bit-15 list flag is a proposal of the plan's, beyond the user's
  "one header for everything"; it can go if unwanted.
