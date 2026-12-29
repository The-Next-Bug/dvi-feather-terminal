# Musashi, vendored

From [Musashi](https://github.com/kstenerud/Musashi) by Karl Stenerud,
commit 313ebf1bd9f4d0d93341eb5ce21fd8a119e9dbdd (2026-03-08). `LICENSE` is
its MIT license, from the files' headers. For the Macintosh (bd isx).

| File | What |
|---|---|
| `m68k.h`, `m68kcpu.c`, `m68kcpu.h` | the CPU, 68000 to 68040; we use the 68000 and 68020 |
| `m68k_in.c`, `m68kmake.c` | its instructions, and the generator that multiplies them out by their addressing modes (`m68kops.c`, made by the build, `src/mac/CMakeLists.txt`) |
| `test/` | its test programs, assembled (`test/test_m68k.c` runs them; not in the firmware) |
| `m68kconf.h`, `m68kmem.h` | ours: the configuration, and the memory inlined |

Left out: the FPU and its softfloat, the MMU (`m68kmmu.h` has MAME's old,
non-commercial license) and the disassembler. This copy is ours now and is
not kept in step. Our changes, marked `dvt` where they are more than a
name:

- The FPU's, MMU's and 68040's cache instructions raise the line-F
  exception, as on a CPU without them; the registers are gone.
- The opcode table: a handler's number for each of the 65,536 opcodes
  (128 KB, `m68ki_opcode_index`), and the handlers and their cycles by that
  number, in place of a pointer (256 KB) and five cycle counts (320 KB) for
  each opcode. `M68K_OPCODES_IN_PSRAM` puts it in the PSRAM.
- Memory through two tables of 64 KB pages, inlined (`m68kmem.h`); only what
  is no plain memory calls the machine.
- `M68K_SAVE_REGISTERS` (off): the copy of all registers before every
  instruction, for bus errors. `M68K_COUNT_INSTRUCTIONS`: a count of them.
- Bus errors on the 68020 (`m68k_bus_error`): the long frame (format $B)
  with the special status word and the address, and RTE from it (and from
  format $A), which runs the instruction again from its start.
- MOVES to the CPU's own space (function code 7) gives a bus error: there is
  no coprocessor.
- An interrupt stays asked for until the machine takes it away.
  `m68k_stopped`, `m68k_halted`: for the machine's run loop.
- Address bits 24 to 30 are not looked at (`m68kmem.h`): a Macintosh LC's.
- Shifts C leaves undefined: `1 << 31` and a remainder's `<< 16` unsigned, and LSL.L and LSR.L by
  a register holding 32 or more give 0 without shifting by it.
