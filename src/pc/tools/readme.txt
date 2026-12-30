letni-pc's tools
================

CLRBAD   clears a drive's bad-cluster marks (FAT12 and FAT16)

ScanDisk marks the clusters it cannot read, and never takes a mark back.
letni-pc up to v0.24.0 could not reach beyond 504 MB of a hard disk image,
and ScanDisk took the rest for damaged. The room is lost until the marks
are cleared:

  1. Keep a copy of the image: there is no undo.
  2. Leave Windows.
  3. A:\CLRBAD C:      counts the marks and changes nothing
  4. A:\CLRBAD C: /W   clears them
  5. Restart the PC (Ctrl+Alt+Del), then run SCANDISK.

On a real disk, a mark can be right: this is for images. If a file leads
into a marked cluster, CLRBAD changes nothing: run SCANDISK first.

It needs DOS 4 or later. CLRBAD.ASM is its source (nasm).
