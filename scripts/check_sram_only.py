#!/usr/bin/env python3
"""Check that code which must never touch the flash cannot reach it.

Most code runs from SRAM (COPY_TO_RAM), but cold code and constant data
stay in flash and are read through XIP (ld/section_copy_to_ram_rodata.incl
and the program's apps/<name>/ld/program_cold.incl, bd qur.24, c0e.1.2).
These must never read the flash:
- the firmware update's commit (src/platform/fwupdate.c), which rewrites it;
- core 1 (video) and its DMA interrupt, which must not wait on XIP;
- video_init, which changes clk_sys, and whatever the start-up
  (system_start) calls after it until nvflash_retime sets XIP up for the
  new clock;
- the nvflash operations, which turn XIP off while they run.

From the program's disassembly (<program>.dis), follows every direct call and
branch from each root and fails if any function reached is not in SRAM or
holds a literal pointing into the flash window (0x10000000 - 0x10ffffff:
string literals, const tables, code left in flash) or the PSRAM's
(0x11000000 - 0x11ffffff: DVT_PSRAM_BSS statics). Indirect calls (the
boot ROM's functions) cannot be followed; they are listed.

Also checks, from the link map, that the image ends below the staging area.

The roots are the platform's (PLATFORM_ROOTS and PLATFORM_WINDOWS, each
checked if the program links it) plus what the program's
apps/<name>/sram_check.txt says (bd c0e.1.3; dvt_program records the
directory in <build dir>/programs.txt):
  require NAME...      platform roots the program must link (a renamed
                       function then fails instead of going unchecked)
  root NAME...         roots of its own
  optional-root NAME... the same, on the boards that have them
  window FUNC A B      calls FUNC makes between A and B are roots
  optional-cold PAT... cold code patterns that may place nothing
A program built all in SRAM (kind ram: no cold code) gets the roots
checked, not the cold code patterns; one run from flash (COPY_TO_RAM off)
is skipped.

Usage: check_sram_only.py <build dir> <program> [staging offset, default 0x200000]
"""
import fnmatch
import os
import re
import sys

# The platform's roots, checked in every program that links them (audio.c's
# refill interrupt only on boards with a DAC).
PLATFORM_ROOTS = ('fwupdate_commit_image', 'core1_main', 'dma_irq', 'video_init', 'nvflash_retime',
                  'nvflash_erase', 'nvflash_program', 'nvflash_read', 'nvflash_write_len', 'audio_irq')
# The platform's windows (as a program's window lines), each checked if the
# program links the function: system_start (src/system, bd c0e.3.1) between
# the clock change and XIP set up for it.
PLATFORM_WINDOWS = (('system_start', 'video_init', 'nvflash_retime'),)
# Cold code patterns of ld/ that may place nothing: objects that are not
# archive members, which a program on a board may link without using any
# of their code (the SDK's I2C, used only by an RTC chip).
OPTIONAL_COLD = ('*hardware_i2c/i2c.c.o',)
FLASH_LO, FLASH_HI = 0x10000000, 0x11000000
# The PSRAM's window (QMI chip select 1, cached): its statics (DVT_PSRAM_BSS)
# are off limits to the same roots (XIP off, the old timing, core 1).
PSRAM_LO, PSRAM_HI = 0x11000000, 0x12000000
NOCACHE = 0x04000000  # the same around the cache, from there


def note_section(line, section, in_sram):
    """One line of the link map's memory map: adds the archive member of an
    input section of .text or .rodata placed in SRAM to in_sram. An input
    section is " .name 0xaddr 0xsize file", or its name alone on a line
    and the rest on the next: returns that name, to be passed with the
    next line, else None."""
    m = re.match(r'^ (\.\S+)(?:\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*))?$', line)
    if m and m.group(2) is None:
        return m.group(1)
    n = re.match(r'^\s+0x([0-9a-f]+)\s+0x([0-9a-f]+)\s+(\S.*)$', line)
    if m:
        section, addr, size, path = m.groups()
    elif n and section:
        addr, size, path = n.groups()
    else:
        return None
    if section.startswith(('.text', '.rodata')) and int(size, 16) and 0x20000000 <= int(addr, 16) < 0x20082000:
        a = re.match(r'^\S*?([^/\s(]+\.a)\(([^)]+)\)', path)
        if a:
            in_sram.add((a.group(1), a.group(2)))
    return None
# Flash addresses that code only compares against, never reads or calls.
ADDRESS_ONLY = {
    '__unhandled_user_irq': 'hardware_irq checks a vector against the default handler',
}

FUNC = re.compile(r'^([0-9a-f]{8}) <([^>]+)>:$')
INSN = re.compile(r'^\s*([0-9a-f]+):\s+(?:[0-9a-f]{4,8}\s)+\s*(\S+)\s*(.*)$')
TARGET = re.compile(r'\b[0-9a-f]+ <([^>+]+)(?:\+0x[0-9a-f]+)?>')
WORD = re.compile(r'\.word\s+0x([0-9a-f]{8})')


def functions(path):
    funcs, name = {}, None
    with open(path) as f:
        for line in f:
            line = line.rstrip('\n')
            m = FUNC.match(line)
            if m:
                name = m.group(2)
                funcs.setdefault(name, (int(m.group(1), 16), []))
            elif name and line.strip():
                funcs[name][1].append(line)
    return funcs


def program_settings(build, program):
    """The program's kind and its sram_check.txt (bd c0e.1.3)."""
    kind, srcdir = None, None
    with open(f'{build}/programs.txt') as f:
        for line in f:
            words = line.split()
            if words and words[0] == program:
                kind, srcdir = words[1], words[2] if len(words) > 2 else None
    if kind is None:
        sys.exit(f'check_sram_only: {program} not in {build}/programs.txt')
    settings = {'require': [], 'root': [], 'window': [], 'optional-cold': [], 'optional-root': []}
    path = os.path.join(srcdir, 'sram_check.txt') if srcdir else None
    if path and os.path.exists(path):
        with open(path) as f:
            for n, line in enumerate(f, 1):
                words = line.split('#', 1)[0].split()
                if not words:
                    continue
                if words[0] not in settings or len(words) < 2 or (words[0] == 'window' and len(words) != 4):
                    sys.exit(f'check_sram_only: {path}:{n}: cannot read "{line.strip()}"')
                if words[0] == 'window':
                    settings['window'].append(tuple(words[1:]))
                else:
                    settings[words[0]] += words[1:]
    return kind, settings


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__.rsplit('Usage: ', 1)[1].strip())
    build, program = sys.argv[1], sys.argv[2]
    staging = int(sys.argv[3], 0) if len(sys.argv) > 3 else 0x200000
    kind, settings = program_settings(build, program)
    if kind == 'flash':
        print(f'check_sram_only: {program} runs from flash (COPY_TO_RAM off): not checked')
        return
    funcs = functions(f'{build}/{program}.dis')
    address_only = {funcs[n][0] | 1 for n in ADDRESS_ONLY if n in funcs} | \
        {funcs[n][0] for n in ADDRESS_ONLY if n in funcs}
    errors, indirect, reached = [], [], {}
    for r in settings['require']:
        if r not in PLATFORM_ROOTS:
            errors.append(f'require {r}: not a platform root (root for its own)')
        elif r not in funcs:
            errors.append(f'{r} not found in the disassembly')
    roots = [r for r in PLATFORM_ROOTS if r in funcs] + settings['root'] + [
        r for r in settings['optional-root'] if r in funcs]
    windows = [w for w in PLATFORM_WINDOWS if w[0] in funcs] + settings['window']
    for func, start, end in windows:
        calls = [t.group(1) for line in funcs.get(func, (0, []))[1]
                 for m in [INSN.match(line)] if m and m.group(2).startswith('bl')
                 for t in [TARGET.search(m.group(3))] if t]
        if start not in calls or end not in calls[calls.index(start):]:
            errors.append(f'{func}: no call to {start} followed by {end}')
            continue
        i = calls.index(start)
        roots += calls[i + 1:calls.index(end, i)]
    for root in roots:
        if root not in funcs:
            sys.exit(f'check_sram_only: {root} not found in the disassembly')
        seen, todo = set(), [root]
        while todo:
            name = todo.pop()
            if name in seen:
                continue
            seen.add(name)
            if name not in funcs:
                errors.append(f'{root}: {name}: not in the disassembly')
                continue
            addr, lines = funcs[name]
            if not 0x20000000 <= addr < 0x20082000:
                errors.append(f'{root}: {name}: at {addr:#010x}, not in SRAM')
            for line in lines:
                m = INSN.match(line)
                if not m:
                    continue
                op, args = m.group(2), m.group(3)
                w = WORD.search(line)
                if w and FLASH_LO <= int(w.group(1), 16) < FLASH_HI and int(w.group(1), 16) not in address_only:
                    errors.append(f'{root}: {name}: literal 0x{w.group(1)} points into flash ({line.strip()})')
                if w and (PSRAM_LO <= int(w.group(1), 16) < PSRAM_HI or
                          PSRAM_LO <= int(w.group(1), 16) - NOCACHE < PSRAM_HI):
                    errors.append(f'{root}: {name}: literal 0x{w.group(1)} points into the PSRAM ({line.strip()})')
                if op.startswith(('b', 'cb')):
                    t = TARGET.search(args)
                    if t and t.group(1) != name:
                        todo.append(t.group(1))
                    elif op.startswith('blx') and not t:
                        indirect.append(f'{name}: {line.strip()}')
        reached[root] = seen

    # Every pattern of the cold code's linker script must place something:
    # one that no longer matches (an object or archive renamed or moved)
    # silently puts that code back in SRAM. A pattern for archive members
    # the link took none of is no error: ld/ names the platform's
    # libraries, and a program uses only some of them, or only some of a
    # library's files (bd c0e.1.2, c0e.1.6). The map's first part lists
    # every member taken, as "<path>/libX.a(member)". Nor is one whose
    # members left no .text or .rodata in SRAM: --gc-sections dropped all
    # of it (a program linking the object for a function it never calls),
    # or what is left is kept in SRAM on purpose (__not_in_flash_func's
    # .time_critical sections).
    end, cold, pattern, in_cold, members = None, None, None, False, set()
    in_map, section, in_sram = False, None, set()
    with open(f'{build}/{program}.elf.map') as f:
        for line in f:
            m = re.match(r'^\S*?([^/\s(]+\.a)\(([^)]+)\)', line)
            if m:
                members.add((m.group(1), m.group(2)))
            if line.startswith('Linker script and memory map'):
                in_map = True
            elif in_map:
                section = note_section(line, section, in_sram)
            m = re.match(r'\s+0x([0-9a-f]+)\s+(?:PROVIDE \()?__flash_binary_end\b', line)
            if m:
                end = int(m.group(1), 16)
            if re.search(r'\b__cold_text_start__ = ', line):
                cold, in_cold = {}, True
            elif re.search(r'\b__cold_text_end__ = ', line):
                in_cold = False
            elif in_cold:
                m = re.match(r'^ (\*\S+)\(', line)
                if m:
                    pattern = m.group(1)
                    cold[pattern] = 0
                elif pattern and line.startswith(' .'):
                    cold[pattern] += 1
    if not cold and kind == 'cold':
        errors.append('no cold code patterns between __cold_text_start__ and __cold_text_end__ in the link map')
    for p, n in (cold or {}).items():
        archive = re.match(r'^\*([^/:*]+\.a):(\S+)$', p)
        if archive and not any(a == archive.group(1) and fnmatch.fnmatchcase(m, archive.group(2))
                               for a, m in members):
            continue
        if archive and not any(a == archive.group(1) and fnmatch.fnmatchcase(m, archive.group(2))
                               for a, m in in_sram):
            continue
        if not n and p not in OPTIONAL_COLD and p not in settings['optional-cold']:
            errors.append(f'cold code pattern {p} placed nothing (its code left in SRAM?)')
    if end is None:
        errors.append('__flash_binary_end not in the link map')
    elif end - FLASH_LO > staging:
        errors.append(f'the image ends at {end:#x}, past the staging area at {FLASH_LO + staging:#x}')

    for root, seen in reached.items():
        print(f'check_sram_only: {program}: {len(seen)} functions from {root}')
    for i in sorted(set(indirect)):
        print(f'check_sram_only: indirect call (not followed): {i}')
    if end is not None:
        print(f'check_sram_only: image ends at {end:#x}, staging area at {FLASH_LO + staging:#x}')
    if cold:
        print(f'check_sram_only: {program}: {len(cold)} cold code patterns checked')
    for e in errors:
        print(f'check_sram_only: error: {e}', file=sys.stderr)
    sys.exit(1 if errors else 0)


if __name__ == '__main__':
    main()
