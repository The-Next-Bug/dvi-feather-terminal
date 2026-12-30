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
| `i8257.c`, `i8257.h` | the DMA controllers, Vassili Karpov's (MIT; bd adn.3.2) |
| `i8042.c`, `i8042.h` | the keyboard controller, the keyboard and the mouse |
| `ide.c`, `ide.h` | the IDE disks and CD drives |
| `vga.c`, `vga.h` | the VGA: its registers and planes, as the CPU reaches them (bd adn.5) |

Upstream moves fast; this copy is ours now and is not kept in step. Our
changes, each marked `letni-pc` where it is:

- No malloc: the CPU, its TLB, the interrupt controllers, the timer, the
  DMA controllers, the keyboard controller and its devices, the IDE interfaces and drives are
  static (one of each; `IDE_IFS` interfaces).
- `i386.c`: a halted CPU returns from `cpui386_step` at once (no `usleep`);
  the machine waits. The time stamp counter is `cpui386_nticks()`, the
  machine's (ns). `dolog` prints only with `I386_DOLOG`. `I386_NO_COLD`
  marks no code cold (below). IDIV of the most negative number by -1
  raises #DE before dividing (it traps on an x86 host; on the M33 `sdiv`
  does not).
- `ide.c`, `ide.h`: the file, ESP32 SD card and CISO backends, CD changing
  and the PIIX3 PCI function are gone; `BlockDevice` is in `ide.h`, and the
  machine attaches its own with `ide_attach_bs` and `ide_attach_cd_bs`;
  its `wanted` tells it how much more the command will read (bd adn.24);
  `ide_fill_cmos` sets the BIOS's translation, CMOS 39h (bd adn.33).
  The drives, with their buffers, are in the PSRAM.
- `i8254.c`: `pit_get_loads` counts the counts loaded into a channel, for
  the speaker (bd adn.6.1).
- `i8257.c`: silent, its copies to and from memory in one go, its code for
  a debugger and its unused callbacks gone. The machine runs a channel
  (`i8257_dma_run`) when it is asked for and not masked.
- `vga.c`, `vga.h`: only the guest's half is kept (registers, the planes
  and every way the CPU reaches them, the retraces): the frame drawing,
  scaling, VBE (Bochs' interface), the PCI function, the text hooks, the
  NTSC composite filter and the font loading are gone, and `VGAState` is
  public in `vga.h`, set up by `vga_init` over the machine's memory. The
  chain-4 and string writes are bounds-checked (a smaller VRAM), the
  planes written are flagged in `plane_updated` (upstream's, commented
  out: the picture's copies of plane 2's fonts are made again), and a read of 3C0h
  returns the index on either side of the flip-flop.
- The timer, the keyboard controller and the VGA read `get_uticks()`, the machine's
  time in microseconds.
- `i8042.c`, the mouse (bd adn.7): motion left unsent goes out from
  `kbd_step` when it may, not with the next event (the end of a movement
  waited for the next one); before a change of buttons, the motion that adds
  up to more than a packet; and a mouse byte in the output buffer stays there
  until it is read, though a key comes meanwhile.
- `vga.c`: a write to the planes no longer reads them first (`write_planes`):
  they are in the PSRAM, around its cache (bd adn.30.8).
- `vga.c`: the planes are zeros at reset, not blank characters.
- `vga.c`: the vertical retrace begins when a frame has ended on the screen
  (`vga_frame`), and by upstream's clock only without a picture.
- `cpu_abort` no longer calls `abort()`: it calls `cpui386_shutdown()`,
  supplied by the machine (a PC resets), and halts the CPU.
- `cpui386_get_state` reports `next_ip`, where the CPU goes on (after a
  step `ip` is still the last instruction's).
- Undefined behavior the SingleStepTests found under UBSan, which made a
  host's results differ from the board's: SHL of a byte or word by more
  than its width (its CF: zeros shifted out), `1 << 31` in BTS/BTR/BTC,
  BSR shifting a signed value, the 16-bit IDIV's dividend.
- Behavior a 386 has, as SingleStepTests' 386 suite shows (bd adn.13;
  from 88.8% of its tests passed to 99.98%):
  - segment limits are checked in every mode (upstream had the check
    under `#if 0`): a real-mode word at FFFF or a 32-bit offset past it
    raises #GP, or #SS on SS; expand-down segments take a slow path. A
    reset leaves every limit at FFFF, and real mode keeps the limit and
    attributes of DS, ES, FS and GS when they are loaded ("unreal mode");
  - a near or far transfer past CS's limit (RET, RETF, IRETD, JMP and CALL
    through a register or memory) raises #GP before anything changes;
  - ENTER with a nesting level, rewritten as Intel's (it copied the wrong
    frame pointers from a stale SP);
  - BT/BTS/BTR/BTC: a register bit offset is signed and moves the address
    in steps of the operand, wrapped as a 16-bit address; an immediate one
    is masked and never moves it;
  - LOCK raises #UD unless the instruction writes memory and may take it;
  - C6/C7 and 8F with a reg field other than 0, and 8C/8E with segment
    register 6 or 7, raise #UD before the address is worked out;
  - REPNE repeats INS and OUTS as REP does (it raised #UD); the REP fast
    paths stop where the offset wraps (16-bit addresses) or leaves the
    segment, so the checked path wraps or faults there;
  - flags: SHR clears OF for counts above 1; a byte shifted by 16 or 24
    takes CF as for 8 and sets AF; ROL/ROR take OF from the result's top
    bit when the count is a whole turn; RCL/RCR set OF when it is a whole
    turn (17 or 9); AAM 0 clears OF, SF, ZF, AF and CF and sets PF before
    #DE;
  - a 16-bit SHLD/SHRD shifts the 48 bits dst:src:src (SHRD: src:src:dst),
    so a count past 16 gives src rotated;
  - POPAD on a 16-bit stack takes ESP's top half from the ESP it pops;
  - a SIB byte with no index and a scale other than 0 scales the base.

- Protected mode as a 386 has it, found with test386.asm (`lib/test386`,
  bd adn.15; its ROM passes to POST FF):
  - paging: the accessed bits of a directory and table entry are set only
    when the access is allowed; a table outside the RAM has no pages (it was
    read and written there);
  - what a segment's type forbids raises #GP: writes to read-only data or
    code, reads of execute-only code (`deny[]`, by `seg_fast`);
  - loading a segment register checks the type, the privilege and the
    present bit (`load_seg`, `stack_ok`); a null selector no longer reads
    the GDT's entry 0. LTR and LLDT check theirs, LTR marks the TSS busy;
  - task switches (`task_switch`) with 16-bit TSSs too, the checks, the busy
    bits, the back link and NT, by a far CALL or JMP to a TSS or task gate,
    an interrupt's task gate, and IRET; CR3 is loaded only with paging on;
  - a more privileged level's stack comes from either kind of TSS, checked,
    and a fault while it is filled leaves the old one (`inner_stack`);
    16-bit gates out of V86 mode;
  - a far CALL to a bad descriptor and an IRET to a bad SS raise #GP, an
    IRET outside ring 0 leaves VM alone (all three reset the machine);
  - ENTER takes all of ESP as the frame, and page-faults, before it
    changes anything, if the stack's new top would;
  - VERW never allows code; LAR and LSL check a system segment's privilege;
    SMSW into a 32-bit register gives all of CR0.

  Not done: a fault while an exception is delivered resets the machine (no
  #DF), descriptors' accessed bits are not set, and LAR, LSL, VERR and VERW
  take a page fault on the descriptor table as a bad selector.
- With paging on, an access to a page of plain RAM used lately is made in one
  step (`hot[]`, `hot_host`, `host_paged`; bd adn.30.14): 256 pages, each with
  its host address and a tag for reads and one for writes, which hold the
  page and the CPL. The write tag is set only by a write that marked the page
  dirty, so the guest's table is written once. `translate_lpgno` fills an
  entry, a page fault takes it out, `tlb_clear` all of them. `paged[]` is the
  part of a segment that needs no other check (`seg_fast`). `tlb_refill` and
  `page_fault` stay calls (`noinline`): folded into the common path they cost
  CheckIt some 15% under EMM386.
- The single-step trap (bd vj1; upstream has none): with TF set
  `cpui386_step` runs one instruction, then raises #DB, but not after an INT
  or between a load of SS and the next instruction. POPF and IRET that set
  TF end the run. DR7's breakpoints are not there.
- Also for the 386:
  - instructions a later generation added raise #UD below it (G4, G5,
    G6 in `i386ins.def`): on the 386, CPUID, BSWAP, XADD, CMPXCHG,
    INVD/WBINVD, INVLPG; RDTSC, RDMSR/WRMSR, CMPXCHG8B on the 486; CMOV,
    SYSENTER/SYSEXIT and the hint NOPs before the 686. letni-pc runs the
    core as a 386 (gen 3).

  Not done: an instruction that runs past CS's limit (its fetch is cached
  by page and never checks), and the undocumented flags of BT and of
  shifts by more than the width where the suite's mask does not hide them.
- Added: `cpui386_waiting` (halted with nothing to wake it), `ide_reset_all`
  (the interfaces allocated again at a reset).
- `CR0_PG` is unsigned (`1u << 31`); the build defines `I386_ALIGNED_ONLY`
  (packed-struct loads, not undefined casts). The keyboard controller's two
  messages on stderr only with `DEBUG_KBD`.
- Speed on the M33 (bd adn.13; `test/pcbench` on the board), where code
  runs from SRAM with no cache, so calls and taken branches cost dearly:
  - `noinline` was defined empty off the ESP32, which also emptied every
    `__attribute__((noinline))`: it is the attribute again;
  - `translate` takes the common case (inside the limit, a limit not 0,
    paging off) in few registers (`translate_fast`) and calls
    `translate_slow` for the rest; it stays a call at its ~400 sites;
  - `ea_host`: a memory operand's ModRM/SIB decoding and translation
    in one call, for `E_helper` and `EG_helper`; the `__GE_helper`s do both
    inline;
  - `fast[]`: for ES to GS, how much of the segment is plain RAM and its
    host address (bd adn.30.14); length 0 with paging on. `host_at` and
    `stack_load`/`stack_store` take it, or go by `host_paged` (above), which
    leaves the rest to `translate`. Call `seg_fast` after any change of a
    segment's base, limit or flags, and `seg_fast_all` after one of CR0;
  - `fetch8`'s fast path is inline everywhere (`fetch8_slow` the rest);
  - the fetch has one position, a host pointer (`ifetch.pos`), in place of
    `next_ip` and a physical address both counted up at each byte (bd
    adn.30.14). While it is not 0, `next_ip` is stale: use `get_ip` and
    `set_ip`, or `ip_sync` first in a function that uses `next_ip` itself
    (the interrupt, far call and task code do), and before CS's base or the
    paging changes. A jump inside the page costs no new look-up;
  - `cpu_exec1` counts its instructions (`cycle`) once a run, and takes off
    those not run on its way out: in it the macros' returns are jumps there
    (`TRY`, `THROW`, `END_RUN`), and `stepcount` changes by `MORE_STEPS`.
    `sp_mask` is read where it is used; the opcode stays in a register;
  - the gate-type message in `pmcall` goes through `dolog`: its `fprintf`
    pulled newlib's stdio and float formatting into the firmware.
- Rare code apart, so that a firmware can leave it in flash (bd adn.22,
  adn.5.6; `COLD_CODE`, GCC's `.text.unlikely.*`; 60 KB of SRAM). letni-pc did
  until the VGA's memory moved to the PSRAM; since bd adn.30.9 it defines
  `I386_NO_COLD` and the whole core is in SRAM. To go back, drop that and place
  `i386.c.o`'s `.text.unlikely*` in `apps/letni-pc/ld/program_cold.incl`:
  - rows of `i386ins.def` marked `COLD` have their handlers in
    `cpu_exec_cold`, which `cpu_exec1` calls; it returns `COLD_NEXT` to go
    on. They ran fewer than 15 times in a million instructions in each of
    BENCH.IMG, the video tests, FreeDOS's boot, JEMM386 with zip,
    WordStar 7, Word 5.5 and CheckIt with its benchmarks (REP CMPS, 20, is
    there too), and are 100 bytes or more. To make one hot again, give its
    row back its table's name (`I`, `I2`, `IG2v`...). A handler that uses
    `stepcount` cannot be cold: it does not compile;
  - `call_isr` keeps real mode's interrupts, `call_isr_pm` has the rest;
  - `pmcall`, `pmret`, `task_switch`, the BCD helpers, IRETD in real mode
    and `ide.c`'s `ide_atapi_cmd` (still in flash) are cold as they were;
  - with fewer handlers GCC kept `cpu_exec1`'s `cpu` in r11 (4% slower on
    the board): the firmware compiles `i386.c` with `-fira-region=one`
    (`src/pc/CMakeLists.txt`), which puts it in r4, at `-O3` (`-O2`: 18 KB
    less, 2% slower). After a change to
    `cpu_exec1`, look in the .dis that it is in r0-r7.
