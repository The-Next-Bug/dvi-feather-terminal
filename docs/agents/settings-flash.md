# Settings and flash

Moved from `CLAUDE.md`, which says when to read this.

## Persistent state (flash)

- **The store** (bd o62.7.3): `src/settings/settings_store.c`'s DVTB record
  of tagged sections, every firmware's, in `NVFLASH_PAIR_SETTINGS` (3),
  written only by set-up's save (and erased by its Clear all). **Section
  tags and field keys are never reused or given another meaning**
  (`machine_tag.h`, the `BIOS_*` keys in `bios_widgets.h`). `settings_t`
  (settings.h) is the runtime view every firmware reads, filled by
  `bios_store_to_settings`; a choice list set-up's widgets share with
  `settings_fields[]` is a `SETTINGS_CHOICES_*` macro there.
- **The old records are gone** (bd o62.12.4, user 2026-12-17: a clean break
  from v0.20.3): releases up to v0.20.3 saved the terminal's DVTS, gfxtest's
  GFXT and the TRS-80's TRS8 in pairs 0-2. Nothing reads or writes them;
  such a board starts as a new one (store empty: `bios_unsaved`, set-up
  first). Pairs 0-2 stay reserved, never reused; Clear all still erases
  them, as part of its one erase over every pair (no code of their own).
  `settings_t`'s order is free now; `settings_fields[]` is indexed by it (by
  `offsetof`), filled only for set-up's fixed rows and Display's
  names). Display value 2 is never a mode (the old `display_was` none).
- Flash map (4 MB boards): image from 0 (Sock ~1.56 MB; capped at 2 MB -
  36 KB by fwupdate), staging for firmware updates 0x200000-0x3f6fff,
  settings 0x3f7000-0x3fefff (`NVFLASH_PAIR_*` in nvflash.h: a pair of
  sectors each, never moved or reused): from the top the terminal's old
  DVTS (0), gfxtest's old GFXT (1), the TRS-80's old TRS8 (2), the shared
  DVTB record (3, 0x3f7000-0x3f8fff); pairs 0-2 reserved, unused (o62.12.4).
  The last sector blank (UF2's E10 workaround
  block erases it). Larger flashes: staging at half the flash, settings
  at the top. New persistent storage comes out of the image's growth room.
- `src/platform/nvflash.c`: raw erase/program with interrupts off per
  operation (no flash_safe_execute; core 1 is in RAM); afterwards
  `rom_flash_select_xip_read_mode` back to 03h at <= 50 MHz, then quad
  EBh if a read-back matches, at the board's `BOARD_FLASH_QUAD_MAX_HZ`
  (50 MHz; the frankless 96, with the QMI's RX delay). Callers silence the audio first
  (`audio_silence`).
- Firmware identity (`src/settings/firmware_id.h`, bd c0e.2): every image
  carries name, version, board; uf2.c finds it, set-up shows it and says
  when the file is another firmware or for another board. Never change its
  layout or rename a program. A guest's own settings: a section of the
  store (its tag in `machine_tag.h`).
- Firmware update (only set-up's Exit tab, bd o62.12.6: bios-ui's
  `w_firmware.c` over `fwflow.c`, `src/platform/fwupdate.c`):
  FIRMWARE.UF2 from the card or a stick is checked (`src/settings/uf2.c`),
  staged, CRC-verified, left on the card for the next board (user,
  2026-12-15: no FIRMWARE.OLD rename), then copied over the image
  with interrupts off for good, reading nothing from the old image.

## The settings store's format (user, 2026-12-15)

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

This replaced CLAUDE.md's old rule "Settings are append-only" with
"section tags and field keys are never reused or given another meaning".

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
KEYVIEW, `0004` GFXTEST, `0005` X86 (letni-pc), `0006` MAC
(apps/mac). So Z80_CPM's section is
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

**TRS80_M4 `C002`** (24 bytes):

- 01 Picture: stretched or as on its tube (`MODEL4_STRETCH`).
- 02 Z80 speed (`MODEL4_SPEED`).
- 03 line use: RS-232 or printer, edited by the Line widget (`MODEL4_SERIAL`).
- 04 Tape sound: heard or silent (bd k3o.35).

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
