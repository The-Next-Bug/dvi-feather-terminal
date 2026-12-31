# LS-DOS 6.3.1 source (vendored)

The source of Misosys's LS-DOS 6.3.1 for the TRS-80 Model 4, as Pete
Cervasio typed it in from Logical Systems' "The Source" (6.2) and brought it
to 6.3.1 with Misosys's PRO-DUCE disassembler, 1997-1998 (bd 9cf.1). Its
`Howto.txt` says it assembles to byte-for-byte copies of the files on
`LD4-631.DSK`, the disk that `lib/misosys/lsdos-631.dsk` is made from (SYS8
after the SETKI1/FIX patch). So it does here: `tools/lsdos.py` assembles
all of it for the built-in LS-DOS disk (`tools/mras.py`, ours, does what the
source needs of MRAS), and `test/test_lsdos.py` compares the disk (bd 9cf.2).
There is no source here
for BREF, TED, BASIC (Microsoft's) or DOS/HLP.

- Source: Tim Mann's TRS-80 pages, http://www.tim-mann.org/misosys.html,
  "LS-DOS 6.3.1H source": `l631srci.zip` (the individual files; MD5
  `50a3f6b543858d7e761edcfb602b8eaf`), as it is: CR/LF line ends, the
  file names' case, the binaries `BLDLIBS.CMD` and `MSDOSTIM.CMD`.
  `l631srcd.zip` has the same files on two disk images.
- Vendored: 2026-12-15
- Building there: Misosys's MRAS (PRO-MRAS) under LS-DOS, by `l631utl/*.jcl`
  (written for Jeff Vavasour's emulator); `Howto.txt` tells how.
- License: Roy Soltoff "grants free permission to everyone to download and
  use this software and documentation and to redistribute it to others,
  provided this notice is retained. All other rights are reserved."
  `NOTICE.txt` is the zip's notice in full; `Howto.txt` carries it too. The
  zip's one exception: "Additional scripts and building tools were written
  by Pete Cervasio and are supplied with his permission." His own terms, in
  `Howto.txt`: "Changes are copyright 1997-98 Peter W. Cervasio. Permission
  to do whatever you want with my changes is granted, as long as my
  copyright notice is left intact."
