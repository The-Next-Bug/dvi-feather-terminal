# Terminal, keys, USB and lines

Moved from `CLAUDE.md`, which says when to read this.

## Subsystems

- **Terminal** (`src/term/`): term.c is the cell-level core and API;
  each personality's byte meanings live in its own file (vt100.c with its
  VT52 mode in vt52.c, adm3a.c). Changing personality resets the
  terminal. Set-up always gets VT100 ANSI keys. UTF-8
  maps code points onto existing glyphs (`unicode_table.c` is generated
  by `unicode_gen.py`, checked in, rerun by hand). The host opens set-up
  with `CSI ? 999 ~`.
- **Screen/raster**: the screen stores palette indices only. raster writes
  into the slot core 1 reads, replacing cell bits under a mask (a memset
  there blanked lines mid-render). Fonts are generated at build time
  (`font_gen.py`), live in flash, and are copied to one 24 KB SRAM pair
  on a layout change. `screen_stash_t` (main.c's `stash_buf`) holds the
  alternate screen's main screen and set-up's saved rows; at 132 columns
  set-up over the alternate screen has no room and its rows come back
  blank.
- **Keys**: `hidkeys` (boot report -> key events) -> `vtkeys` (bytes,
  repeat, F12/Pause set-up, F11 dial in terminal mode / reset in CP/M
  mode); `keyroute` splits events between a guest and its set-up (keyview's
  Ctrl+Alt+Del held 2 s). Their key decoder is bios-ui's `bios_keys.c`; Shift+Tab sends ESC [ Z only where `vtkeys_modes_t.backtab`
  asks (the shell's keys), Tab to a host. The rules for set-up screens
  (flash written only by the frame's save) are at the top of `bios.h`.
- **Mice** (bd c0e.11): `hidmouse` (report descriptor -> layout; reports
  -> one `mouse_event_t` each, every button's state in it, so no click is
  merged) -> `src/usb/usbmouse.c`, through `usbkbd_other_hid`'s hooks:
  linked only by a program calling `usbmouse_init` (keyview, letni-pc), so the
  terminal's USB host is unchanged. Mice are polled only after
  `usbmouse_enable`; a described boot mouse is switched to report protocol
  from the poll (a control transfer: quiet only, as the LEDs). A guest's
  PS/2 or Mac mouse adds up motion between button changes.
- **USB host** (`src/usb/usbkbd.c`, `src/storage/usbmsc.c`): see
  "Hardware constraints" below. Debug with set-up's USB log setting
  (0:/USBLOG.TXT gets usbkbd's events and TinyUSB's TU_LOG1 lines, so a
  temporary TU_LOG1 in lib/tinyusb is the quickest probe) and
  `src/system/crash.c` (panic, hard fault and hang reports on the
  status line via an NMI watchdog; they survive the reboot; decode PCs
  with addr2line against the same build's .elf).
- **WiFi modem** (`WIFI_MODEM`, frankless only; requires PSRAM_BANKS):
  `src/modem/` (start-up, carrier, firmware container and ESP flashing),
  `src/system/wifimodem.c` (the board's modem for every program: start-up,
  set-up's WiFi network page's work, ZIMODEM.ZMI;
  the terminal and the TRS-80 share it), `apps/terminal/modem_glue.c` (HWINFO); while it owns the line
  (`modem_owns_line`) nothing else may use the UART. Guide:
  `terminal/wifi-modem.md`, its wiring `platform/wifi-modem.md`; design notes in `docs/ideas/`. Zimodem
  itself: `lib/zimodem` (BUILDING.md there).
- **Telnet/SSH** dial-out (terminal mode) and the **printer** (CP/M
  ports 5/6 through Zimodem's AT+PRINT) are cold code with glue in
  `apps/terminal/telnet_glue.c` / `printer_glue.c`.

## Hardware constraints learned the hard way

- RP2350 USB host: never start an EPX transfer (bulk or control) while
  the controller may be polling interrupt endpoints by itself. The pinned
  TinyUSB master polls them on EPX, so our pause (`USB_WA_POLL_PAUSE`)
  and the other `USB_WA_*` workarounds default OFF; ON builds them back
  in for comparison (`BUILD_DIR=build/wa-<variant> CMAKE_ARGS=...`).
- TinyUSB leaves a device past `CFG_TUH_DEVICE_MAX`/`CFG_TUH_HUB` (7
  devices, 3 hubs) half set up, blocking every later attach; usbkbd.c's
  watchdog disables its hub port, and restarts the host when a device
  stays half set up or the hub stops answering. A device TinyUSB
  gave up on (its root port retries do not reset the bus) is on the port but
  known to nobody: after 3 s the watchdog restarts the host (bd isx.17). Send our own control
  transfers (keyboard LEDs, the probe) from `usbkbd_poll` only once every
  device is mounted, never from TinyUSB callbacks.
- Sending is by the UART's interrupt (`send_queued`), not by polls alone: a FIFO
  a poll was 32 KB/s at a poll a ms (bd 878).
- The managed modem's rate (`settings_t.modem_baud`) may differ from the line's:
  `modem.c` goes back to 921600 when a faster one fails; ask `wifimodem_baud()`.
- CTS/RTS pins use `GPIO_FUNC_UART` (UART_FUNCSEL_NUM is wrong for GPIO
  2/3 on the RP2350).
- The I2S word select must switch one BCK before each MSB (Philips I2S),
  or the TDA1387 reads bit 14 as the sign.
- After a monitor wakes from blanking, the DVI signal is taken off for
  0.5 s 3 s later: a panel showed no picture after waking otherwise.
- `psram_reinitialize` goes through `flash_start_xip`, so on PSRAM boards
  `extram_retime()` runs before `nvflash_retime()`.
