# FatFs R0.16 with patches 1 and 2

ChaN's FatFs (http://elm-chan.org/fsw/ff/), from `ff16.zip`
(sha256 `99f7dc1f7e095356e4a9e3dbe29959090d8b948afe2bbc5441e52fdf4b85449e`),
1-clause BSD licence (`LICENSE.txt`). Only the files the terminal uses:
`ff.c`, `ff.h`, `diskio.h`, `ffconf.h`.

`ff.c` has both of the patches of http://elm-chan.org/fsw/ff/patches.html as
of 2026-12-19, `ff16p1.diff` (smaller volumes) and `ff16p2.diff` (2026-07-10:
volumes made to crash it, CVE-2026-6682, -6683, -6687), and no other change.
The patches have LF line ends, the sources CRLF: take the CRs out, patch,
put them back.

`ffconf.h` changes from the release: `FF_USE_FIND 1` (listing disk images),
`FF_USE_FASTSEEK 1` (seeks in disk images without reading the FAT),
`FF_USE_EXPAND 1` (an installed image in one piece),
`FF_USE_MKFS 1` (host tests; formatting a card), `FF_CODE_PAGE 437`,
`FF_VOLUMES 2`
(0: the SD card, 1: a USB stick), `FF_FS_TINY 1`
(open files share the volume's sector buffer instead of 512 bytes each:
SRAM over disk speed). No long file names: disk images are 8.3 names.

The disk I/O layer (`disk_*`) is `src/storage/diskio.c` on the board and
`test/diskio_ram.c` in the host tests.
