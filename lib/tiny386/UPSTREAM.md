# Tiny386, vendored

From [Tiny386](https://github.com/hchunhui/tiny386) by Chunhui He, commit
10003c36b948662e5851cff5ca448aaeea78c207 (2026-12-20). `LICENSE` is its
BSD-3-Clause license. The devices are Fabrice Bellard's from TinyEMU and
QEMU (MIT, in each file's header), as Tiny386 has them.

Only what letni-pc uses is here (bd adn.2):

| File | What |
|---|---|
| `i386.c`, `i386.h`, `i386ins.def` | the CPU, 386 to 586 |
| `i8259.c`, `i8259.h` | the two interrupt controllers |
| `i8254.c`, `i8254.h` | the timer |
| `i8042.c`, `i8042.h` | the keyboard controller, the keyboard and the mouse |
| `ide.c`, `ide.h` | the IDE disks and CD drives |

Upstream moves fast; this copy is ours now and is not kept in step. Our
changes, each marked `letni-pc` where it is:

- No malloc: the CPU, its TLB, the interrupt controllers, the timer, the
  keyboard controller and its devices, the IDE interfaces and drives are
  static (one of each; `IDE_IFS` interfaces).
- `i386.c`: a halted CPU returns from `cpui386_step` at once (no `usleep`);
  the machine waits. The time stamp counter is `cpui386_nticks()`, the
  machine's (ns). `dolog` prints only with `I386_DOLOG`. `I386_SMALL_TLB`
  halves the TLB (256 entries). IDIV of the most negative number by -1
  raises #DE before dividing (it traps on an x86 host; on the M33 `sdiv`
  does not).
- `ide.c`, `ide.h`: the file, ESP32 SD card and CISO backends, CD changing
  and the PIIX3 PCI function are gone; `BlockDevice` is in `ide.h`, and the
  machine attaches its own with `ide_attach_bs` and `ide_attach_cd_bs`.
- The timer and the keyboard controller read `get_uticks()`, the machine's
  time in microseconds.
- `cpu_abort` no longer calls `abort()`: it calls `cpui386_shutdown()`,
  supplied by the machine (a PC resets), and halts the CPU.
- `cpui386_get_state` reports `next_ip`, where the CPU goes on (after a
  step `ip` is still the last instruction's).
- Undefined behavior the SingleStepTests found under UBSan, which made a
  host's results differ from the board's: SHL of a byte or word by more
  than its width (its CF: zeros shifted out), `1 << 31` in BTS/BTR/BTC,
  BSR shifting a signed value, the 16-bit IDIV's dividend.
- Added: `cpui386_waiting` (halted with nothing to wake it), `ide_reset_all`
  (the interfaces allocated again at a reset).
- `CR0_PG` is unsigned (`1u << 31`); the build defines `I386_ALIGNED_ONLY`
  (packed-struct loads, not undefined casts). The keyboard controller's two
  messages on stderr only with `DEBUG_KBD`.
