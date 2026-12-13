# Idea: other firmwares on the same hardware (TRS-80, x86/DOS)

Status: analysis only (2026-12-07), branch multi-firmware. The gaps
below are filed in bd as epic c0e (c0e.1-c0e.10 = P1-P10), which holds
only what any emulated machine needs; a machine's own work goes in its
own epic. What has been built since is said at each gap. Figures are from the Sock build at fbebfdb unless noted;
measure again before relying on them.

The user wants firmwares besides the DVI terminal / Z80 machine, built
and released separately from it but keeping its platform: DVI output,
the USB host (keyboards, sticks, hubs, the watchdog and workarounds),
firmware updates from SD or USB, settings in flash, crash reports, the
RTC, audio. Candidates:

- a TRS-80 Model III/4 style machine;
- an x86 machine running DOS, with CGA/EGA/VGA-style video.

## Repository shape

Two steps:

1. Each new firmware starts as another program in this repo
   (`apps/<name>/`, beside `apps/terminal` and `apps/hstx_test`), so the
   shared platform is carved out while the terminal's tests, lint and
   check_sram_only.py still catch regressions. The terminal must build
   and behave as before.
2. Once a second firmware works and the platform's API has settled, the
   platform moves to its own repo; the terminal and each emulator become
   repos that take it as a submodule (as pico-sdk and TinyUSB are now).
   Splitting earlier means each platform fix is two commits and a
   submodule bump while the API is still moving.

The platform would hold: `boards/` and board.h; hstx_dvi and the
scanout core of video.c; nvflash, extram, led, rtc, audio/mixer;
usbkbd with the TinyUSB pin, the USB_WA_* switches and the watchdog;
sdcard, usbmsc, usbvol, diskio, FatFs, sdformat; uf2 and fwupdate; the
settings record engine (not the terminal's field table); crash_glue
behind a display hook; scratch, crc32, lz; the SET-UP panel framework,
fwpanel and clockpanel; cmake/dvt.cmake, toolchain.env, the scripts
(setup-toolchain, build, lint, package, check_sram_only.py with
per-program roots) and a reusable CI workflow. All MIT.

The terminal keeps term, vtparse and the personalities, unicode,
telnet, machine/z80pack's picosim configuration, disks/xfer, printer,
modem, monitor, drivepanel and the CP/M disk images.

## SRAM: the constraint that shapes everything

Sock now: .text 166 KB and .data 17 KB (in SRAM), .bss 332 KB,
`__end__` 0x2007e730. The largest .bss: Z80 banks 160 KB (bnk0 +
sram_banks), raster 85 KB, font_copy 24 KB, stash_buf 15 KB, screen
13 KB, line_buf 8 KB. A program without the terminal and the Z80
machine would have roughly 350-400 KB for video memory and the guest
(an estimate: .text of a stripped build is guessed at 50-70 KB).

Framebuffer sizes, for reference:

| Mode | 1 bpp | 2 bpp | 4 bpp | 8 bpp | RGB565 |
|---|---|---|---|---|---|
| 1024x600 | 77 KB | 154 KB | 307 KB | 614 KB (no) | 1.2 MB (no) |
| 800x600 | 60 KB | 120 KB | 240 KB | 480 KB (no) | no |
| 640x480 | 38 KB | 77 KB | 154 KB | 307 KB | 614 KB (no) |
| 320x200 | | | 32 KB | 64 KB | 128 KB |

Core 1 scans out from SRAM only (it never touches flash or PSRAM), so
the guest's video memory must be in SRAM. PSRAM (Frankless, the PSRAM
Feathers) cannot feed scanout: the QSPI bus is shared with XIP and its
bandwidth is marginal even for 640x480 at 8 bpp. It is fine for guest
main memory and assets. The Sock has no PSRAM, so a guest that needs
more than ~300 KB of RAM (the x86) is PSRAM boards only.

## Video: what real PCs and the TRS-80 need

Real VGA used two timings, both at a 31.5 kHz line rate:

| Timing | Pixel clock | PLL_SYS (10x) | For |
|---|---|---|---|
| 720x400 @ 70 Hz | 28.322 MHz | 283.2 MHz (12 MHz x 118 / 5) | text (9x16 cells), 200-line modes doubled, EGA 350-line letterboxed |
| 640x480 @ 60 Hz | 25.175 MHz | 252 MHz (12 MHz x 126 / 6) | 480-line modes, mode X; the TRS-80 Model 4's 640x240 doubled |

Both are lower clocks than today's 400/440 MHz. clk_sys comes from
PLL_USB since bd cpx.1/cpx.4 and only clk_hstx uses PLL_SYS, so the mode
can change at runtime: stop the HSTX, retune PLL_SYS, load the timing,
resume; nothing else is touched. Monitors resync on each change (1-3 s
on modern panels). 720x400@70 is a VESA established timing that most PC
monitors take; some HDMI TVs do not, so a fixed-mode fallback (scaling
into 1024x600: 320x200 x3 = 960x600 exact; 80x25 text in 12x24 cells
= 960x600) is worth keeping as a setting.

At 25-28 MHz a line has ~12,000 cycles of a 384 MHz clk_sys for 640-720
pixels (~17-19 a pixel); today's terminal uses about half of ~10,000
for 1024. Text, planar 16-color, CGA 2 bpp and mode 13h with the
attribute controller and DAC all fit. RGB565 drops a bit of the VGA
DAC's 6-bit red and blue; the HSTX can take 8 bits a lane if that
matters. Composing each scanline from the registers' values at that
moment gives split screens, start-address scrolling, panning and
per-line palette changes almost for free; their timing is only as good
as the emulated CPU's idea of the beam (3DAh).

Two composers cover both guests: a character-cell one (guest video
memory + a character generator in SRAM + cell size + attributes: TRS-80
text and block graphics, MDA/CGA/VGA text) and a packed-pixel one (1/2/4/8
bpp, line doubling, CGA's interleaved banks; EGA/VGA planar later through
the same interface). What CGA, EGA, Tandy and VGA modes still need from
P4: `pc-video.md`.

The SET-UP-style panels (fwpanel, setup, clockpanel) draw into a
screen_t. In an emulator they cannot be drawn into the framebuffer,
which is guest memory: core 1 composes a platform overlay (a band of
text rows from a screen_t) over the guest's image for status, crash
reports, SET-UP, the firmware update and the file picker.

VGA emulation tiers, for the x86: (A) the BIOS's standard modes 0-7 and
Dh-13h, set by an int 10h-level API, no CRTC programming; (B) register
level: CRTC, sequencer, graphics controller, attribute controller, DAC,
write modes 0-3, read modes, latches, bit and map masks, chain-4,
odd/even, line compare, panning, 3DAh, mode X and tweaked modes; most of
it is on the CPU's write path (core 0), not scanout. DOS games need B.
VGA memory is 256 KB (4 planes x 64 KB): it fits in SRAM, leaving
little else there. A physical ISA card (PicoGUS-style PIO on the bus)
would be a separate project.

## The platform gaps (bd c0e.1-c0e.10)

- P1 Several programs on one platform: build.sh picks the program as
  well as the board; per-program check_sram_only roots; CI builds every
  program on every board; a ZIP per firmware under one global release
  tag (user, 2026-12-07: a v* tag releases every firmware in one GitHub
  release; per-firmware tags can wait for step 2); a program can
  require PSRAM (as WIFI_MODEM does).
- P2 Firmware identity and per-firmware settings: an ID in the image;
  every firmware is the same UF2 family, so uf2.c accepts any of them,
  which makes SET-UP's U the way to switch firmwares: the update panel
  names what it found and asks before a switch. Each firmware gets its
  own settings sectors, magic and field table, so a switch does not wipe
  the others' settings. A boot launcher (the RP2350 boot ROM's partition
  tables and chain booting) could come later on 16 MB boards; not on the
  Sock's 4 MB. Built (bd c0e.2) but for the launcher:
  `src/settings/firmware_id.h`, `record.c`, `system_record_t`, the pairs
  of sectors in `nvflash.h`.
- P3 Startup and main-loop services as a library: main.c's order
  (VBUS/PSRAM CS, nvflash_init, settings, video_init, extram_retime,
  nvflash_retime, rtc, audio, serial, crash, USB) and the loop's
  services (usbmsc_poll, usblog_poll, led_poll, blanking, the crash
  heartbeat). Built as src/system (bd c0e.3.1-.4):
  system_start, system_poll, crash.c behind crash_set_display, the USB
  log, and the shell (start screen, menu, firmware update) keyview and
  gfxtest share.
- P4 Scanout core, composers and overlay: video.c split into the
  engine (core 1's line ring, frame latching, blanking, wake handling,
  stats, palette switching) and composers: the terminal's text, the
  character-cell and packed-pixel ones above, and the platform overlay.
  Prior art: frank-386 (below), whose HSTX stage asks the guest's VGA
  for each line as palette indices (hdmi_render_indices, 320 bytes of
  two pixels) and expands them through a palette.
- P5 Runtime video timings: 640x480@60 and 720x400@70 beside today's
  modes, switched while running (above). Built (bd c0e.5), with 720x480@60
  and 720x576@50 for capture cards: `src/video/video_mode.h`,
  `video_set_mode`.
- P6 Raw key events and a host-key policy (bd c0e.6; the mouse split off
  as c0e.11): keyboard.c only made VT100 bytes. Now key events are the
  keyboard's one interface (src/input/hidkeys.c) and the terminal makes
  its bytes of them (src/term/vtkeys.c).
  Guests need key down/up with HID usage and modifiers (the TRS-80's
  matrix at 3800h; PC scan codes on port 60h). How the platform menu
  opens is each program's choice, not the platform's (user, 2026-12-08;
  bd c0e.6.4): the platform gives a menu request and the key-focus
  switch (menu keys to its text UI, ups for the guest's held keys). The
  terminal and CP/M machine keep F12/Pause and CSI ? 999 ~; an x86
  firmware might take a BIOS-style hot key during its boot window and/or
  a guest port write (a DOS SETUP.COM). Every guest also gets an
  escape from a hang, a platform hook whose keys the program sets (a
  chord, at once or held, passed to the guest or not); by default
  Ctrl+Alt+Del held 2-3 s, a short press staying the guest's (the PC's
  warm boot); the terminal's counterpart is F11. Also a USB boot mouse
  (usbkbd takes boot keyboards only; DOS and Windows want a mouse).
  Prior art: frank-386's drivers/usbhid (usbhid_get_key_action: HID
  usage + down/up from a queue; usbhid_get_mouse_event: accumulated
  deltas, wheel, buttons).
- P7 Machine runner: emulated cycles in slices at real speed (Z80 2/4
  MHz; 8088 4.77 MHz or turbo), timed events (TRS-80 heartbeat interrupt,
  PC timer chip), cycle timestamps for sound, idle on HALT, platform
  services between slices; generalizes cpm_glue's 10 ms slices. Built
  (bd c0e.7) as `src/runner`, with the CP/M machine as its first user
  (SET-UP's Z80 speed); `runner_time` gives the time of a cycle inside a
  run, for P9's timestamps.
- P8 Disk images as a block device: built (bd c0e.8.1-.4). Each firmware
  describes its disks to drives_init (directory on the card, extension,
  drives, formats, default mounts; the CP/M machine's is cpmdisks.c); one
  core image type, sectors stored in order, the format told by the size
  (CP/M and PC raw images as they are). ROMs are loaded from the card and
  named in slots (romslots; checksums only tell what a file is). FatFs's fast seek is on: measured, a
  random sector cost 2.4 to 7 card reads on the 8 MB CP/M disks and 43 on
  a 504 MB image, now 1 (an image in more than 7 pieces is read without
  it: a PC firmware may want a larger cluster map, in PSRAM). Drives are
  asked for a sector with its attributes, never for a file offset, so a
  machine that needs a richer image can put one behind that.
- P9 Sound as a timed stream: built (bd c0e.9.1-.3, src/sound/speaker.h).
  An output level with the machine's time becomes samples when it changes,
  not a queue of edges, so its memory is fixed (2 KB, 32 ms). The Model
  4's port 90h and the PC speaker (the timer chip and port 61h) are their
  machines' work on top of it. The Sock has no DAC and stays silent for now (user,
  2026-12-13; PWM audio on a free GPIO would be the way).
- P10 Machine shell UI and test harness. Built (c0e.10.1): one mount
  panel for every machine (drivepanel), the drives described as slots, as
  machines have kinds of drives: a label, the formats it takes, the
  machine's number for it, fixed or not. Built
  (c0e.10.2): the shell keeps a machine's card mounted and has its menu
  entries: the disks, reset, cold boot, the card checked again; portable
  now (`src/ui/shell.c`, the board in `src/system/shell_board.c`).
  Built (c0e.10.3): the screen for a missing ROM and a demo machine,
  `apps/demobox`. Built (c0e.10.6): ROM slots (`romslots`), any file in
  any of them at any address, picked in the shell's ROM panel and kept on
  the card. Built (c0e.10.7): its browser, which copies ROM files from a
  USB stick to the card.
  Built (c0e.10.4): a host harness, `test/harness`, that runs a machine
  in the shell from a script and renders its screen to PPM. Nothing
  runs from a USB stick; whether the firmware should copy images from one
  to the card is open (user, 2026-12-12).

Order (user, 2026-12-07): P6 first (small, portable, host-tested, no
risk to the terminal's output or core 1); then P1 with P4, the scanout
split, behavior-identical for the terminal; then P5, P7-P10 as the
guests need them. The whole frank-386 build is not being pulled in, only
its framebuffer/composer idea.

## TRS-80 Model III/4: its own work

Epic k3o, deferred until the platform is ready (user, 2026-12-12); its
disk images and their converter are k3o.1, the study of the prior art
(below) is k3o.2, the next step.

The target is the Model 4 (user, 2026-12-13): it starts as a Model III,
with that machine's ROM BASIC, 64x16 screen and speed, and software turns
on the rest (80x24, 4 MHz, RAM in place of the ROM, the second 64 KB).
So the Model III comes first as the Model 4's own start-up mode, not as a
machine apart, and memory is banked from the beginning. The Model 4's own
mode needs a disk system (LS-DOS/TRSDOS 6, CP/M): there is no ROM for it.

Its RAM is the board's choice, a setting in the board header: 128 KB where
it fits, 64 KB where it does not (user, 2026-12-13). Every build's SRAM is
to be watched (`__end__`), as for the terminal, whose CP/M machine has 160
KB of Z80 memory on the same boards.

- Z80: z80pack's core in a second configuration (its own sim/simmem/
  simio headers, built with dvt_rebuild). Its CPU state is globals: one
  machine per firmware is fine. IM 1 and NMI exist (int_mode, int_int,
  int_nmi).
- Memory map: ROM, RAM, video RAM, the keyboard matrix at 3800h, Model 4
  banking (port 84h), the interrupt latch (E0h), the FDC's NMI.
- WD1793 FDC over P8; JV1/JV3/DMK images converted on the host, or a
  richer image than P8's flat one if the FDC needs it (open).
- Display: Model III 64x16, Model 4 80x24 (640x240, doubled into
  640x480); a character generator with the 2x3 block graphics generated
  at build time.
- Keyboard: shifted symbols differ from a PC's (Shift+2 is "), so the
  mapping fakes the shift state per symbol, as xtrs does.
- Sound: 1-bit. Later: cassette, the hi-res board.
- ROMs: Tandy's are copyrighted, so the user supplies them on the card.
  LS-DOS 6.3.1 is believed to have been released for free distribution:
  check before relying on it.
- Fits every board, the Sock included.

Prior art, to be studied (k3o.2):

- [xtrs](https://github.com/TimothyPMann/xtrs) (Tim Mann): Model I, III, 4
  and 4P; its `dskspec.html` describes the disk image formats.
- [sdltrs](https://gitlab.com/jengun/sdltrs) (Jens Guenther), the most
  active of xtrs's forks.
- [apuder/TRS-80](https://github.com/apuder/TRS-80) (Arno Puder and
  others): sdltrs as an app for Android, iOS and the web. Its code is
  Apache-2.0 around sdltrs's. The ROMs we develop against come from its
  `var/rom` (user, 2026-12-13). `model4.rom` there is the combination
  that runs on both a Model III and a first generation Model 4 (sums 9639
  407C 1591, CRC-32 1a92d54d); `model2.rom` is the Model I's Level II 1.2,
  not a Model II's; `model3.rom` is a web page saved by mistake, not a
  ROM (the real one, Rev B, CRC-32 bddbf843, is in
  [lkesteloot/trs80](https://github.com/lkesteloot/trs80), Lawrence
  Kesteloot's emulator in TypeScript); `model4p.rom` is not Tandy's but looks like xtrs's free one.
- [The TRS-80 ROMs on trs-80.com](https://www.trs-80.com/main-internal-rom-related.htm):
  checksums by version, commented disassemblies, bugs, entry points.
- [kiwisincebirth/TRS-80-ROMS](https://github.com/kiwisincebirth/TRS-80-ROMS):
  Model I and III ROM source that can be assembled.

The ROMs are Tandy's and Microsoft's, whatever license the repository
around them has: they are kept outside this repository and not shipped.

## x86/DOS: its own work

- CPU core: adopt or write. Candidates: frank-386's (below), pico-286's
  (xrip, 8086/286, Murmulator/FRANK family; not checked out here; license
  and state to check), 8086tiny (MIT, small, known inaccuracies), Fake86
  (GPL).
  Tom Harte's SingleStepTests for the 8088 would play the part of our
  Z80 exercisers.
- Memory: 640 KB+ in PSRAM through the XIP cache, which cold code from
  flash shares: the emulator's hot code must be in SRAM and the main loop
  should avoid cold code while it runs. Perhaps the first 64-128 KB of
  RAM in SRAM. Video memory in SRAM for core 1. PSRAM boards only.
- BIOS (open): a real ROM (GLaBIOS, GPL, loaded from SD or shipped as a
  separate file; SeaVGABIOS, LGPL) or BIOS services in C (int 10h, 13h,
  16h). It decides how exact the chipset must be.
- Chipset: 8259 PIC, 8253 PIT, 8042/port 60h keyboard (HID to XT scan
  codes), minimal 8237 DMA, CMOS clock on our RTC.
- Disks: int 13h over P8 first; an FDC or IDE later.
- Video: CGA first (both composers), EGA/VGA after (above).
- USB mouse: usbkbd takes boot keyboards only; DOS wants a mouse shown
  as a serial or PS/2 one.
- Sound: PC speaker first; AdLib (OPL2) later, CPU-heavy.

## Open decisions

- Sock audio: PWM on a free GPIO, or none without a DAC.
- x86 BIOS: a real ROM or services in C.
- Output: native timing switches (authentic, resync on each change) or
  one fixed mode with scaling, or both as a setting.
- End state: a platform repo plus a repo per system, or one repo with
  separate programs and release tags.

## Prior art: frank-386

../frank-386 (github.com/arlaneenalra/frank-386, MIT; upstream by
Mikhail Matveev and Mike Vengerovich, the FRANK/Murmulator family): an
i386 PC emulator for the RP2350 based on Tiny386 (Chunhui He; CPU code
after Fabrice Bellard's, MIT). The user ported it to the Frankless
(board FL) and added an HSTX output stage derived from this project's
hstx_dvi.c (drivers/hdmi/hdmi_hstx.c). Studied 2026-12-07 at 8aae240;
not taken in whole (user, 2026-12-07).

- What it has: i386/486 with x87, up to 8 MB in PSRAM; VGA text, CGA,
  EGA, planar and 256-color modes rendered a scanline at a time
  (drivers/vga/vga_hw.c render_*_line, src/vga.c); 8042, 8254, 8257,
  8259, IDE, floppy, CD-ROM; AdLib (emu8950), SB16, PC speaker, Tandy,
  Covox; SeaBIOS and the VGA BIOS loaded from SD (386/ on the card);
  config.ini; an OSD with a disk manager (Win+F12) and settings
  (Win+F11).
- Its seams match our gaps: drivers/usbhid (P6), hdmi_render_indices +
  palette (P4), its PIO SD driver and FatFs (P8), audio_i2s.pio (P9),
  psram_init (extram), config.ini and the OSD (P2, the overlay).
- What it lacks next to ours: updates other than BOOTSEL, the hardened
  USB host (watchdog, workarounds, sticks), settings in flash, crash
  reports, board checks, host tests, CI.
- Friction if its emulator were ever used here: it runs at 504 MHz /
  1.65 V (or 378 / 1.60), ours 384 MHz / 1.30 V with clk_sys a multiple
  of 48 MHz from PLL_USB; its core 1 runs audio and a 44.1 kHz timer
  beside video (ours: video only); its SRAM use with our platform's is
  unmeasured; it has an active upstream, so a port should leave its
  emulator files untouched behind thin glue.
