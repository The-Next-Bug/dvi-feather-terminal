# exFAT cards and sticks: what it would take

Status: study (2026-12-19), nothing built; deferred bd qvy (user: a reference
for later). FatFs is R0.16 with patches 1 and 2 (`lib/fatfs`). Sizes are
measured with our compiler and `-Os` unless it says estimated; measure again
before relying on them.

What it settled:

- **It is feasible**: FatFs has it, behind two options. The work is in our
  own code, which takes every file name for a short (8.3) one.
- **It fits every board**: about 8 KB of flash and 1.8 KB of SRAM. The
  tightest, the Feather with the Adalogger, has 4.9 KB of SRAM left.
- **The gain is convenience**: cards over 32 GB (SDXC) and big USB sticks
  would work as they come. Now set-up formats such a card as FAT32
  (`src/disks/sdformat.c`), and a stick has to be formatted on a PC.
- **A product sold with it may need a license from Microsoft** (below).

## The options

In `lib/fatfs/ffconf.h` (CRLF line ends: edit it byte-wise):

- `FF_FS_EXFAT 1`.
- `FF_USE_LFN 1`: exFAT needs long file names. 1 is a static buffer; 2 puts
  it on the stack, which is too small, and 3 needs malloc, which nothing
  here uses.
- `ffunicode.c`, from the same release, joins `lib/fatfs.cmake` and the cold
  objects (`ld/section_copy_to_ram_rodata.incl`). With code page 437 its
  tables are small.
- `FF_LBA64` stays 0: sectors have 32-bit numbers up to 2 TB.
- `FF_FS_TINY`, fast seek and `f_expand` work with exFAT.

## What it costs

| | now | long names | and exFAT |
|---|---|---|---|
| `ff.c`, flash | 8.8 KB | 10.5 KB | 15.6 KB |
| `ffunicode.c`, flash | - | 1.2 KB | 1.2 KB |
| `ff.c`'s own data, SRAM | 10 bytes | 522 | 1130 |
| `FIL` (an open file) | 44 bytes | 44 | 88 |
| `DIR` | 48 bytes | 52 | 88 |
| `FATFS` (a volume) | 560 bytes | 564 | 572 |
| `FILINFO` (a directory entry) | 24 bytes | 280 | 288 |

SRAM, estimated from these for the terminal: 1.1 KB in `ff.c`, and about 0.6 KB
for the eight drives' files, the few static ones and the two volumes.

**The stack** is the one to watch: core 0's is 2 KB, and `FILINFO` grows
twelvefold. `rom_files` (`romfile.c`) and `list` (`drivecfg.c`) have a `DIR`
and a `FILINFO` each on it: 72 bytes now, 376 then. Make them static, as
other big things are, or measure how deep set-up's Storage tab goes.

## What has to change in our code

With long names on, `FILINFO.fname` is the long name, up to 255 characters,
**on FAT32 cards too**, not only on exFAT ones: those that work now are
affected. The short name moves to `altname`, which is empty on exFAT (it has
no short names), and on FAT for a name that is a plain short one already:
then `fname` has it. Names may come in lower case, where the short ones are
upper case.

- **`rom_files` (`src/disks/romfile.c`) copies `fname` into 13 bytes
  (`ROM_FILE_MAX`) without looking at its length.** Safe now; with long
  names it runs over. It and `may_be_rom` compare the extension in upper case.
- `list` (`src/disks/drivecfg.c`) checks the length, but cuts the name at its
  first dot, and expects upper case.
- `find_next` (`src/disks/xfer.c`, CP/M's file transfer) goes through
  `fat_name`, which refuses what is not 8.3: safe, but long-named files it
  shows now by their short names would disappear, and lower case needs a look.
- Other users of `FILINFO`: `drivemount.c`, `drivecfg.c` (`f_stat`),
  `src/bios-ui/fwflow.c`, `apps/keyview/keyview_storage.c`.
- `FSIZE_t` becomes 64 bits: look at each cast to `uint32_t` and each
  `printf`. A file of 4 GB or more must be refused, not cut to its low half.

Suggested: one function that gives a directory entry's 8.3 name in upper
case, or says it has none, used by all of these. Files whose names do not fit
8.3 are passed over, as exFAT has no short name to show for them; on FAT32
`altname` keeps showing them as now (`LONGNA~1.DSK`). Then drives, sets and
the CFG files stay as they are.

## What stays

- **Set-up's format makes FAT32**, also over 32 GB: every computer reads it,
  and cards stay usable by older releases. An exFAT card is left as it is.
- The 1 KB-at-a-time writes as one command (`sdcard.c`) are below FatFs: the
  same for exFAT.

## Going back

An older release does not read an exFAT card: it says it has no FAT file
system. So a firmware update from such a card works one way only; going back
takes a FAT32 card or BOOTSEL. Say so in the guide.

## License

FatFs's own documentation (`documents/doc/appnote.html` in its release)
says that exFAT is a patent of Microsoft's, and that commercial products
with it may need a license from Microsoft, depending on where they go. The
patents on long file names have expired, it says. Not looked into further:
do so before a board is sold with it, and perhaps make it a build option,
off there.

## Testing

- Host: `test/diskio_ram.c` and `test_sdcard` with an exFAT volume (needs
  `f_mkfs` with `FM_EXFAT`); mount, the drives' lists, saving, an install,
  the ROM list, CP/M's file transfer, the USB log. On FAT32 too: files with long
  and lower-case names beside ours.
- `__end__` on every board, `scripts/check_sram_only.py`, the stack's depth.
- Hardware: a new card over 32 GB as it comes, a big stick, an update from
  each, and the FAT32 cards in use now.

## The guide

Pages that say exFAT is not read: `platform/storage.md`,
`platform/drives.md`, `platform/troubleshooting.md`, `appendix/faq.md`,
`cpm/new-card.md`; and the message in `src/storage/usbmsc.c`. The license
goes in `docs/THIRD-PARTY.md` and `hacking/licenses.md`.
