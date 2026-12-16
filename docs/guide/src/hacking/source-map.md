# Source map

The code is in libraries, one directory each under `src/` (static
libraries `dvt_<name>`): a library's public headers sit next to its
sources. A library is either portable (no pico-sdk; the host tests build
it) or RP2350-only.

| Library | Kind | Contents | Described in |
|---|---|---|---|
| `src/common` | portable | `crc32`, `lz` (the built-in disks' decompressor), `scratch` (a shared 4 KB buffer), `xonxoff` | [Connecting a host](../terminal/host.md#flow-control) |
| `src/clock` | portable | `datetime` (dates, FAT timestamps), `wallclock` (the time between reads of the RTC) | [Clock](../terminal/clock.md) |
| `src/rtc` | both | the RTC chip drivers `ds3231`, `pcf8523` (portable); `rtc` (the board's chip on I2C, RP2350) | [Clock](../terminal/clock.md) |
| `src/screen` | portable | `screen` (cells, saved rows), `palette`, `font.h` (glyph codes) | [Colors](../terminal/colors.md), [Character set](../terminal/charset.md) |
| `src/term` | portable | `term` (the terminal), `vt100`, `vt52`, `adm3a` (its personalities), `vtparse` (the parser), `telnet` (telnet in front of it), `vtkeys` (key events to the codes sent) | [Terminal types](../terminal/terminal-types.md), [VT100](../terminal/vt100.md), [VT52 and ADM-3A](../terminal/vt52-adm3a.md), [Telnet](../terminal/telnet.md) |
| `src/render` | portable | `raster` (cells to pixels), `splash` (the logo); `font_gen.py`, `logo_gen.py` | [Displays](../platform/displays.md), [How it works](how-it-works.md) |
| `src/gfx` | portable | `gfx` (a guest's video as scanlines: packed pixels, character cells), `gfx_lines` (line drawings) | [Graphics for machines](../platform/displays.md#graphics-for-machines), [Building: gfxtest](building.md#gfxtest) |
| `src/input` | portable | `hidkeys` (keyboard reports to key events), `keyroute` (key events to a guest or its menu, the escape chord), `keyname`, `usbname` (USB keys' names), `blank` | [USB keyboards and hubs](../platform/keyboard.md), [Keyboard](../terminal/keyboard.md), [Keys sent](../terminal/keys.md) |
| `src/settings` | portable | `settings` (the terminal's fields), `record` (the record in flash, any firmware's), `settings_store` (the tagged DVTB record every firmware is to share, with `machine_tag.h`; bd o62.7), `firmware_id` (which firmware an image is), `uf2` (firmware file checks) | [SET-UP](../terminal/setup.md), [Firmware updates](../platform/firmware-update.md) |
| `src/runner` | portable | `runner` (runs an emulated CPU at a set speed or free, and its timed events) | [The speed](../cpm/overview.md#the-speed), [How it works](how-it-works.md#core-0) |
| `src/machine` | portable | `machine` (the Z80 machine on z80pack's core); `cpm/` (the BIOSes and the CP/M tools, in assembler), `cpm/cpm22/` (CP/M 2.2 from DRI's sources), `cpm/cpm3/` (CP/M 3: DRI's sources, `CPM3.SYS`, `cpmrun`), `cpm/plm80/` (the PL/M-80 toolchain), `cpm/mpm/`, `cpm/f83/`, `cpm/tunes/`, `cpm/ws4/` (WordStar's patches) | [The Z80 CP/M machine](../cpm/overview.md), [MP/M II](../cpm/mpm.md), [Z80 I/O ports](../cpm/reference/ports.md), [Building: the CP/M disks](building.md#the-cpm-disks) |
| `src/trs80` | portable | `trs80` (a TRS-80 Model 4 on z80pack's core, built a second time: ports, interrupts, speeds), `trs80_memory` (its memory maps and banks), `wd1793` (its disk controller, on `src/disks`' DMK images), `trs80_keyboard` (USB keys to its matrix: [The TRS-80's keyboard](../trs80/keyboard.md)), `trs80_picture` (its screen in the output), `trs80_uart` (its RS-232 port: [Serial port and printer](../trs80/serial.md)), `font_gen.py` (its character generator, from misc-fixed and `assets/fonts/trs80-glyphs.txt`) | [The TRS-80 Model 4](../trs80/overview.md), [Building: trs80](building.md#trs80), `docs/ideas/trs80.md` |
| `src/printer` | portable | `printjob` (print jobs through a Zimodem's AT+PRINT) | [Printing](../cpm/printing.md), [the TRS-80's printer](../trs80/serial.md#the-printer) |
| `src/modem` | portable | `modem` (the WiFi modem's start-up), `carrier` (DCD and DTR for calls), `zmi` (its firmware image container), `espflash` (writing it through the ESP8266's or the ESP32-C3's boot loader; `md5` checks the C3's read-back) | [WiFi modem](../terminal/wifi-modem.md), [its wiring](../platform/wifi-modem.md) |
| `src/sound` | portable | `ay8910`, `speaker` (a machine's one-bit speaker or small DAC, as samples), `mixer` (both and the bell), `tune` | [Bell and sound](../terminal/sound.md), [The sound chip](../cpm/sound.md) |
| `src/disks` | portable | `drives` (sector I/O; `drivemount`: mounting and creating images; `drivecfg`: the image list, DRIVES.CFG, sets) for the disks a firmware describes, flat images or DMKs, `cpmdisks` (the CP/M machine's), `romfile` (a guest's ROM files on the card), `romslots` (which goes where, `ROMS.CFG`), `diskcard` (the SD card they are on: mounted, let go, formatted), `diskimg` (built-in disks, and installing them), `cpminstall` (the CP/M machine's, with the starter sets), `xfer` (port 0Ah), `usbvol`, `sdformat` | [The drives panel](../platform/drives.md), [ROMs](../platform/roms.md), [Drives](../cpm/drives.md), [Moving files](../cpm/moving-files.md), [File transfer](../cpm/reference/xfer.md), [Building: a program's disks and ROMs](building.md#a-programs-disks-and-roms) |
| `src/bios-ui` | portable | `bios` (the set-up frame every firmware is to share, as a PC BIOS has it: tabs, panes, help, keys, working copies and saving; bd o62), `bios_keys` (the key decoder of every set-up screen), `w_*` (the platform's widgets: `w_main`, `w_display`, `w_clock`, `w_sound`, `w_diag`, `w_hardware`, `w_firmware` so far), `fwflow` (the firmware update's steps, whatever shows them), `displayask` (the question after a new display mode) | [Building: keyview](building.md#keyview), `docs/ideas/bios-setup.md` |
| `src/ui` | portable | `setup`, `setupflow` (SET-UP as it runs: its panels, opening, saving, the demo; the board behind hooks), `videopanel`, `clockpanel`, `printpanel`, `telnetpanel`, `modempanel`, `drivepanel`, `rompanel`, `rombrowser` (ROM files from a USB stick), `fwpanel` (the update's box and keys over `src/bios-ui`'s `fwflow`), `cpmboot` (the CP/M machine's start screen and stops), `demo`, `hwlist` (the hardware found, as rows), `panel` (their rows and foot; the key decoder is `src/bios-ui`'s), `panelrows` (a list of rows with its keys), `optionpanel` (a guest program's own settings), `shell` (the start screen, menu, firmware update and, for a machine, disks and ROMs around a guest program) | [SET-UP](../terminal/setup.md), [The drives panel](../platform/drives.md), [ROMs](../platform/roms.md), [Starting and stopping](../cpm/start.md), [Building: a machine in the shell](building.md#a-machine-in-the-shell) |
| `src/board` | RP2350 | `board.h` (the board header, checked) | [Adding a board](boards.md), [The RP2350's memory](memory.md) |
| `src/platform` | RP2350 | `serial`, `led`, `audio`, `modem_lines` (the WiFi modem's pins), `early_pins` (the pins set first), `nvflash` (the settings' flash), `fwupdate`, `extram` (PSRAM), `diag` | [The serial port](../platform/serial.md), [WiFi modem](../platform/wifi-modem.md), [Troubleshooting](../platform/troubleshooting.md), [Firmware updates](../platform/firmware-update.md) |
| `src/usb` | RP2350 | `usbkbd` (keyboards, the USB log, the watchdog), `tusb_config.h` | [USB keyboards and hubs](../platform/keyboard.md), [Troubleshooting](../platform/troubleshooting.md#the-usb-log) |
| `src/storage` | RP2350 | `diskio` (FatFs drives: the SD card, a USB stick), `sdcard` (`sdinfo`: what card there is), `usbmsc` | [SD card and USB sticks](../platform/storage.md) |
| `src/video` | RP2350 | `hstx_dvi` (the DVI output, the modes), `video` (scanlines on core 1: the screen's rows, a guest's picture) | [Displays](../platform/displays.md), [How it works](how-it-works.md) |
| `src/system` | RP2350 | `system` (the start-up every program calls: the board's pins, the saved settings, the clocks, the flash and PSRAM timed for them, the RTC, the audio, the UART; the palette; settings saves; the main loop's services: sticks, the LED, blanking), `usblog` (USBLOG.TXT), `shell_board` (the board for `src/ui`'s shell), `boardinfo` (the chip, its clocks and the video as text), `crash` (panics, hard faults and hangs on the program's status line, kept across the reboot), `wifimodem` (the WiFi modem for every program: its start-up, the Modem panel's work, ZIMODEM.ZMI: [WiFi modem](../terminal/wifi-modem.md)) | [Building: a program's start-up](building.md#a-programs-start-up), [Adding a machine](machines.md) |

## Programs

| Path | Contents |
|---|---|
| `apps/terminal/` | the firmware: `main.c` (start-up, the main loop, the Display prompt), `setup_glue.c` (the board for SET-UP, `setupflow`), `cpm_glue.c` (the Z80 machine's platform), `status.c` (the status line), `input_glue.c` (keys), `hwinfo_glue.c` (port 0Ch's records), `printer_glue.c` (the printer on TTY2), `telnet_glue.c` (telnet and the dial), `modem_glue.c` (the WiFi modem in SET-UP and its HWINFO record, over `src/system`'s `wifimodem`) |
| `apps/hstx_test/` | the HSTX test pattern, in any of the driver's modes |
| `apps/keyview/` | key events on the screen (`keyview.uf2`, not in the release ZIP): the video and USB host without the terminal (key names: `src/input/usbname.c`); its start screen's U installs `FIRMWARE.UF2` (`fwpanel.c`); Ctrl+Alt+Del held opens its set-up (`keyroute.c`; `keyview_bios.c`: the test bed of `src/bios-ui`; `keyview_board.c`: what its widgets reach of the board) |
| `apps/gfxtest/` | test pages of guest video (`gfxtest.uf2`, not in the release ZIP): CGA, Tandy and VGA packed pixels and PC text through `src/gfx`, and Mystify (`mystify.c`), the status line and menu as text rows over them; starts and updates as keyview does |
| `apps/demobox/` | a made-up machine in the shell (`demobox.uf2`, not in the release ZIP): `demobox.c` (the machine, portable), `main.c`, `rom_gen.py` (its ROMs): [Building: demobox](building.md#demobox) |
| `apps/trs80/` | the TRS-80 in the shell (`trs80.uf2`, in `dvi-trs80-<version>.zip`): `model4.c` (its ROM slot, directory and settings, portable), `model4_keys.c` (the keyboard page, portable), `model4_serial.c` (P's panel: the serial port and printer, portable), `serial_glue.c` (the serial line as its RS-232 port or printer), `main.c` (with N's panel, the WiFi modem): [The TRS-80 Model 4](../trs80/overview.md), [Building: trs80](building.md#trs80), [The TRS-80's keyboard](../trs80/keyboard.md) |

## Elsewhere

| Path | Contents |
|---|---|
| `boards/` | the board headers |
| `test/` | the host tests; `harness/` runs [a machine by a script](tests.md#a-machine-run-by-a-script) |
| `docs/guide/` | this guide: `src/` (pages), `gen/` (its generators) |
| `scripts/` | build, test, lint, package, docs, toolchain |
| `tools/hostbridge.py` | run a PC program with the terminal as its display |
| `tools/trs80disk.py` | TRS-80 disk images: JV1 and JV3 to DMK and back, blank ones, LDOS data disks with files: [The TRS-80's disks](../trs80/disks.md#other-disks) |
| `lib/` | pico-sdk and TinyUSB (submodules), Zimodem (submodule, the WiFi modem's firmware, built by `scripts/build-zimodem.sh`), c-ports (submodule, the PL/M-80 tools), z80pack, DRI's CP/M sources (`dri-cpm`), `intel80tools` (`plm80.lib`'s source), FatFs, F83, WordStar 4, LDOS and LS-DOS (`misosys`, the TRS-80's built-in disks), LS-DOS 6.3.1's source (`lsdos-src`), the TRS-80's ROMs (`trs80-roms`) (vendored) |
| `assets/` | the fonts and the logo |
| `ld/` | the linker script override: the code that stays in flash |
