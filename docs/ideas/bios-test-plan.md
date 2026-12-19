# Hardware test plan: the settings store (o62.7) and Storage (o62.4)

What to try on the boards before o62.7.2 and o62.4 close. The host tests
cover the logic (`test_settings_store`, `test_bios_store`, `test_bios`,
`test_romfile`, the `harness_keyview*` scripts); what they cannot reach is
the real flash (`nvflash_write_len`, `system_settings_slots`), keyview's start
on a board, the real SD card and USB stick, and the timing of all of it.

Boards: the **Sock** (`pico2-dvi-sock`: no RTC, no DAC, no PSRAM) and the
**frankless** (everything). Do sections A and B on both, and C once on
either.

## Preparation

1. Build: `TARGET=<board> PROGRAMS="dvi_terminal keyview trs80"
   scripts/build.sh` for both boards. Copy `keyview.uf2`, `trs80.uf2` and
   `dvi_terminal.uf2` to a PC folder.
2. Before keyview, give the terminal settings you can recognize: in its
   SET-UP, pick Display 1024x600 and amber colors, and save. In section A
   these must **not** show up in keyview.
3. Card for section B: start `trs80.uf2` once, and use its Drives panel's
   **I** so `/TRS80` holds `LDOS.DMK`, `LSDOS.DMK`, `GAMES.DMK`,
   `LSGAMES.DMK` and
   `MODEL4.ROM`. Make sure there is no `/KEYVIEW` folder on the card yet.
4. A USB stick with a folder `ROMS/` holding one or two ROM files (a copy
   of `MODEL4.ROM` renamed `NEW.ROM` is enough).
5. To change firmware, copy the UF2 to the card's root as `FIRMWARE.UF2`
   and use the start screen's **U** (or Exit → Update the firmware). The
   file stays on the card afterwards: delete it, or the next board sees it
   again.

Open keyview's set-up by holding **Ctrl+Alt+Del** for 2 seconds while the
events run. Write down anything on the status line after a restart: a
crash report survives the reboot there.

## A. Settings saved to flash (o62.7.2)

keyview saves to the shared settings record (pair 3, 0x3f7000-0x3f8fff on a 4
MB flash; o62.7.3), never the terminal's old record.

| # | Steps | Expected |
|---|---|---|
| A1 | First start of keyview, never saved before. | Starts in **800x600** with the default colors, **not** the terminal's 1024x600 and amber. Set-up's Display shows `[800x600]`. |
| A2 | Display: Right to 1024x600, Right again, Space (nothing changes on the monitor); F10; Left back to 1024x600, Return, then Space within 20 s. Colors green. Palette and Blank after changed. Status line: debug. **F10**. | Left/Right/Space only pick ("Return: show it"); the first F10 refuses ("Return shows it (or set it back) before saving"); Return changes the output once, with no second blank 3 s later; Space keeps it and does not step; set-up closes; no error message. |
| A2b | Display: Right, Return, then no key for 20 s. | The mode before comes back, "No key came". |
| A3 | Power off, then on. | Starts **in 1024x600, green**; set-up shows every value from A2. |
| A4 | Clock & Sound: Status line clock, Seconds and Date format changed; on the frankless also Bell, Sound chip, DAC and Stereo. Diagnostics: USB log on. F10, then power cycle. | All come back. On the frankless the bell's level is heard as set. On the boards, Blank after, Status line, USB log and the clock format are only stored for now (o62.9): their effect is not checked here. |
| A5 | Change Colors, then Esc → **N** (do not save). Power cycle. | The colors from A2, not the discarded ones. |
| A6 | Save three times in a row, changing Colors each time (white, amber, green). Power cycle. | The last one (green). The two slots alternate; the newer one wins. |
| A7 | Exit → **Restart the board**. | Same values as before; no new save needed. |
| A8 | **F9** (defaults), then F10, then power cycle. | Back to 800x600 and default colors. |
| A9 | Change Colors, then **Clear all saved settings**. | Only a restart for now (until o62.7): the values **stay**. Not a failure. |
| A10 | Update to `dvi_terminal.uf2`. | The terminal starts with **its own** settings (1024x600, amber), unchanged by keyview. Open SET-UP, change something, save. |
| A11 | Update back to `keyview.uf2`. | keyview's own values from before A10 are still there: the terminal's save did not touch pair 3. |
| A12 | Same as A10 and A11, with `trs80.uf2`. | The TRS-80's settings are its own, and keyview's survive it. |
| A13 | (Optional) Pull the power about 0.1 s after F10. | Next start: either the new values or the previous ones, never garbage or a crash (the slot being written fails its CRC, and the other one is used). |

## B. The Storage tab (o62.4)

This is keyview's demo machine: drives 0-3 (drive 3 is fixed) and the
Model 4's ROM slot, on the card in `/KEYVIEW`. When set-up closes, its
"reset" and "cold boot" appear as lines among the key events.

| # | Steps | Expected |
|---|---|---|
| B1 | Open set-up, Tab to **Storage**. | Set `[no sets]`, Drives 0-3 `[none]`, `The Model 4's ROM  [MODEL4.ROM] missing`, `A second ROM  [off]`. |
| B2 | **The card** → **Install the built-in disks**. | A progress message, then `Installed: 4 disks written` (two DMKs and the ROM). |
| B3 | Install again. | It asks before replacing the disks; **Y**: `Installed: 2 disks written` (the ROM there is kept). |
| B4 | Esc back to the main pane. | Set `[none of them]`; the ROM row shows `Model 4` (the ROM recognized), not `missing` or `unknown`. |
| B5 | On Set, press Right until it shows `[LDOS] *`, then **Return**. | `Done.`; Drive 0 `[LDOS]`; the * marks go away. On a PC afterwards: `/KEYVIEW/DRIVES.CFG` has `0=LDOS`, `/KEYVIEW/ROMS.CFG` has the ROM line, and `/KEYVIEW/SETS/LDOS.SET` and `LSDOS.SET` exist with a `ROM.ROM=MODEL4.ROM,,ON` line. |
| B6 | Pick the set LSDOS (shows `*`), then Esc → **N**. Reopen set-up. | Drive 0 is still LDOS: the pick was put back. |
| B7 | Pick LSDOS, then **F10**. | Set-up closes. Drive 0 is LSDOS on the next opening. No reset line (drive 0 is not fixed). |
| B8 | Drive 3: pick a disk, Return, then Esc. | `Done: the machine resets when set-up closes.`, then a **reset** line among the events. |
| B9 | ROM row: pick `[off]`, Return, then Esc. | A **cold boot** line, with no separate reset line. Then put it back to MODEL4.ROM (another cold boot). |
| B10 | On **Save as new set**, type `MINE`, Return. On a PC: `/KEYVIEW/SETS/MINE.SET`. Then type `LSDOS` there, Return, N. | `Saved set MINE`; Set `[MINE]`; the file has the drive lines and a `ROM.ROM=...` line. A taken name asks `Set LSDOS is there already: save over it?` first. |
| B10a | With MINE in use, change Drive 1 (its `*`). | Set shows `[MINE] modified`. Return on Set asks `Save these drives and ROMs as set MINE? Y / N`; Y puts Drive 1 in and says `Saved set MINE (replaced)`; `modified` goes. |
| B11 | **Remove the set** → Y. | `Removed set MINE`; the file is gone. |
| B12 | **Disks on the card**: pick a disk, type a new name on **Rename to**, Return. Then type the name of another disk there, Return. | `Renamed ...`; the file is renamed on the card (a disk in a drive stays in it). The taken name is refused (`Not renamed: ...`). |
| B13 | Same pane: toggle **Write protection** on a disk. | The note changes; on a PC the file is read-only. Turn it back off. |
| B14 | Blank disk's format: 40 tracks, 2 sides. Type a name on **New blank disk**, Return. | `Made <NAME>`; a DMK of the right size (40x2: about 400 KB). |
| B15 | **Delete it** on the new disk → Y. Then try deleting a disk that is in a drive. | The first is deleted. For the mounted one, note what it says: it should refuse or unmount it first, never leave a drive on a missing file. |
| B16 | Plug in the stick. **ROMs from a USB stick**: Return on `ROMS/`, Right to `NEW.ROM`, Return. | `Copied NEW.ROM to /KEYVIEW on the card.` `..` goes back up. Copying the same file again asks before replacing. |
| B17 | ROM row: pick `[NEW.ROM]`, F10. | A cold boot line; on the next opening, `NEW.ROM` with the ROM's name. |
| B18 | Power cycle. | keyview starts with the drives and ROMs from B17 already in place (the shell mounts them from DRIVES.CFG at start); the Storage tab shows them. |
| B19 | Take the card out while on the Storage tab, put it back, then **The card** → **Look at the card again**. | No hang or crash; the rows come back. With no card: a sensible message, not stale disks. |
| B20 | (Spare card only, a large one if you have it) **Format the card** → Y. | `Formatting the card: N%` counts up (no STUCK on the status line, even on 64 GB), then `Formatted: ...`. Everything is erased, the picks too; set-up still answers keys; closing it shows a **reset** line. Afterwards Install finds nothing in `/TRS80`. |
| B21 | TRS-80 firmware: its drives panel's format on the 64 GB card. | The same percentage, and no STUCK. |

## C. Nothing else changed (regression)

The changes reach shared code: `drivecfg.c` (sets keep the lines whose key
has a dot, and its buffers are now static), `romslots.c` (set ROM lines and
a shared line writer), `nvflash.c` (`nvflash_write` now goes through
`nvflash_write_len`), and `drivepanel.c`.

| # | Steps | Expected |
|---|---|---|
| C1 | Terminal, CP/M mode: SET-UP's **D** → save a set, pick it, rename a disk, Install. | Same as before this branch. |
| C2 | Terminal: change a setting, save, power cycle. | Kept (pair 0 written with `nvflash_write` as before). |
| C3 | TRS-80: **M** (ROMs) → change a slot, save; then **D** → save a set. | ROMS.CFG as before; the set file has drive lines only (the TRS-80 does not write ROM lines yet). |
| C4 | TRS-80: copy `/KEYVIEW/SETS/LDOS.SET` into `/TRS80/SETS/`, then pick it in **D**, and save it again under another name. | The drives are picked and the `ROM.` line is ignored without complaint. The copy saved under the new name **keeps** its `ROM.` line. |
| C5 | TRS-80 boots LDOS and LS-DOS from the built-in sets. | As before. |

## What to send back

For each row: OK, or what happened instead, with the board name. For a
crash, send the status line's report, or a photo of it, and keep that
build's `.elf` (`build/<board>/keyview.elf`) so the PCs can be decoded.
For USB trouble, turn on the USB log and send `0:/USBLOG.TXT`.

## First start and Clear all (o62.7.4)

| # | Steps | Expected |
|---|---|---|
| F1 | Set-up's Exit: **Clear all saved settings**, Y, Y. | The board restarts. |
| F2 | Start keyview (any key on its start screen). | Set-up opens before the events: "No settings saved yet: set them up and save (F10)." Display shows 800x600 and white. |
| F3 | Esc. Power off, then on, start keyview. | The events show after Esc; at the next start set-up opens first again. |
| F4 | F10 in that first set-up. Power off, then on. | The events start without set-up. |
| F5 | Flash the terminal, then the TRS-80, after F1. | Both start with their own defaults (their old records were erased too). |

## The TRS-80 on set-up (o62.8.1, .2, .5)

Flash trs80.uf2 after keyview has saved its settings (A2).

| # | Steps | Expected |
|---|---|---|
| T1 | Start the TRS-80. | No set-up first (keyview saved a record); the picture in keyview's mode (720x480 if keyview had 720x400) and color. |
| T2 | F12: the menu. | A **B set-up** row; no V row. P, N, K, D, M as before. |
| T3 | B; Machine tab: Z80 speed 4 MHz, Picture as on its tube. | The picture changes at once; F10 saves. |
| T4 | Display tab: Colors amber, Status line hidden, Blank after 1 min. F10. | Picture and menu amber; status line gone; the screen blanks after a minute, a key wakes it. |
| T5 | Clock & Sound tab (boards with an RTC: frankless, Adalogger). | Date and time rows; the status line shows the clock at the right. No sound rows (the TRS-80 has no sound). |
| T6 | Diagnostics: USB log on; F10; plug a keyboard. | USBLOG.TXT grows on the card. |
| T7 | Power off and on; then flash keyview. | The TRS-80 comes back with T3-T6; keyview shows the same Display, Clock and USB log values (the board's), its own section empty. |
| T8 | Exit: Clear all, Y, Y; start the TRS-80. | Set-up opens before the machine, "No settings saved yet"; Esc starts the machine. |
