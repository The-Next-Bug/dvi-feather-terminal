#!/usr/bin/env python3
"""Make letni-pc's small FreeDOS boot disk (bd adn.2) from the LiteUSB zip.

Usage: mkboot.py [--autoexec FILE] [--ctmouse] [--package NAME:FILE ...] FD14-LiteUSB.zip OUT.IMG [FILE[=NAME] ...]

A 4 MB hard disk image: an MBR with one FAT16 partition holding only
FreeDOS's KERNEL.SYS and COMMAND.COM, as the LiteUSB image has them, and an
FDCONFIG.SYS and AUTOEXEC.BAT of ours (--autoexec: that file, its lines'
ends made DOS's), CuteMouse's CTMOUSE.EXE from the image's package (--ctmouse),
BIN/FILE of its other packages (--package FORMAT:FORMAT.EXE) and the FILEs, in the root, as NAME or their own names, so it boots straight to the prompt
(no installer, no date and time asked, and no wait for F5 or F8 in the
kernel: its SkipConfigSeconds is 0). The MBR's code and the partition's
boot sector (FreeDOS's FAT16 boot code, which finds KERNEL.SYS in the root
and follows its clusters) are the LiteUSB image's, the boot sector's BIOS
parameter block written for this partition. For test_pc's test_dos: the
FreeDOS prompt and DIR, quickly enough for every test run; and for
test/dostests's disk. FreeDOS is
GPL-2.0, as assets/pc/README.md says (its source is there too).
"""

import argparse
import io
import os
import struct
import sys
import zipfile

SECTOR = 512
DISK_SECTORS = 8064  # about 4 MB
SPT = 63
# The IDE drive's geometry, as src/pc/pc_disk.c's chs() gives it: 16 heads,
# fewer for a small image, so that it has 64 cylinders or more (here 2).
HEADS = 16
while HEADS > 1 and DISK_SECTORS // (HEADS * SPT) < 64:
    HEADS //= 2
PART_START = SPT  # the partition from the second track, as DOS has it
FILES_FROM_LITE = ("KERNEL.SYS", "COMMAND.COM")
FDCONFIG = b"FILES=20\r\nBUFFERS=10\r\nSHELL=C:\\COMMAND.COM C:\\ /E:1024 /P=C:\\AUTOEXEC.BAT\r\n"
AUTOEXEC = b"@ECHO OFF\r\nPROMPT $P$G\r\nECHO letni-pc's FreeDOS boot disk\r\n"
DOS_DATE = (2026 - 1980) << 9 | 12 << 5 | 22  # 2026-12-22
DOS_TIME = 12 << 11


def lite_image(zip_path):
    with zipfile.ZipFile(zip_path) as z:
        name = next(n for n in z.namelist() if n.upper().endswith(".IMG"))
        return z.read(name)


def fat16_files(img, names, path=()):
    """The named files of the image's first partition (FAT16), in the root or
    in the directory path (names from the root down)."""
    start = struct.unpack_from("<I", img, 446 + 8)[0] * SECTOR
    bs = img[start : start + SECTOR]
    spc = bs[13]
    reserved, = struct.unpack_from("<H", bs, 14)
    fats = bs[16]
    root_entries, = struct.unpack_from("<H", bs, 17)
    spf, = struct.unpack_from("<H", bs, 22)
    fat = start + reserved * SECTOR
    root = fat + fats * spf * SECTOR
    data = root + root_entries * 32

    def chain(cluster, size=1 << 30):
        out = bytearray()
        while 2 <= cluster < 0xFFF8 and len(out) < size:
            at = data + (cluster - 2) * spc * SECTOR
            out += img[at : at + spc * SECTOR]
            cluster, = struct.unpack_from("<H", img, fat + 2 * cluster)
        return bytes(out[:size])

    entries = img[root:data]
    for part in path:
        for i in range(0, len(entries), 32):
            if entries[i + 11] & 0x10 and entries[i : i + 11] == part.ljust(11).encode():
                entries = chain(struct.unpack_from("<H", entries, i + 26)[0])
                break
        else:
            sys.exit(f"mkboot.py: no directory {part} in the image")
    found = {}
    for i in range(len(entries) // 32):
        e = entries[32 * i : 32 * i + 32]
        if e[0] == 0:
            break
        if e[0] == 0xE5 or e[11] & 0x18:
            continue
        name = e[:8].decode("ascii").rstrip() + "." + e[8:11].decode("ascii").rstrip()
        if name not in names:
            continue
        cluster, size = struct.unpack_from("<H", e, 26)[0], struct.unpack_from("<I", e, 28)[0]
        found[name] = chain(cluster, size)
    missing = [n for n in names if n not in found]
    if missing:
        sys.exit(f"mkboot.py: not in the image: {', '.join(missing)}")
    return found, bs


def no_config_wait(kernel):
    """KERNEL.SYS with SkipConfigSeconds 0, as FreeDOS's SYS CONFIG
    SKIPCONFIGSECONDS=0 sets it: F5 and F8 still looked at, but no two
    seconds' wait for them. Its kernel config block: "CONFIG", a 16-bit
    size, then DLASortByDriveNo, InitDiskShowDriveAssignment,
    SkipConfigSeconds..."""
    k = bytearray(kernel)
    at = k.find(b"CONFIG")
    while at >= 0 and struct.unpack_from("<H", k, at + 6)[0] not in range(3, 64):
        at = k.find(b"CONFIG", at + 1)
    if at < 0:
        sys.exit("mkboot.py: no kernel config block in KERNEL.SYS")
    k[at + 10] = 0
    return bytes(k)


def chs(lba):
    c, rest = divmod(lba, HEADS * SPT)
    h, s = divmod(rest, SPT)
    c = min(c, 1023)
    return bytes([h, (s + 1) | (c >> 8) << 6, c & 0xFF])


def main():
    args = argparse.ArgumentParser(usage=__doc__.split("\n\n")[1].removeprefix("Usage: "))
    args.add_argument("--autoexec")
    args.add_argument("--ctmouse", action="store_true")
    args.add_argument("--package", action="append", default=[])
    args.add_argument("zip")
    args.add_argument("out")
    args.add_argument("files", nargs="*")
    args = args.parse_args()
    autoexec = AUTOEXEC
    if args.autoexec:
        with open(args.autoexec, "rb") as f:
            autoexec = f.read().replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
    lite = lite_image(args.zip)
    found, lite_bs = fat16_files(lite, FILES_FROM_LITE)
    files = [("KERNEL.SYS", no_config_wait(found["KERNEL.SYS"])), ("COMMAND.COM", found["COMMAND.COM"]),
             ("FDCONFIG.SYS", FDCONFIG), ("AUTOEXEC.BAT", autoexec)]
    for arg in ["CTMOUSE:CTMOUSE.EXE"] * args.ctmouse + args.package:
        package, _, name = arg.partition(":")
        package += ".ZIP"
        data = fat16_files(lite, (package,), ("PACKAGES", "BASE"))[0][package]
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            member = next((n for n in z.namelist() if n.upper() == "BIN/" + name), None)
            if not member:
                sys.exit(f"mkboot.py: no {name} in {package}")
            files.append((name, z.read(member)))
    for arg in args.files:
        path, _, name = arg.partition("=")
        with open(path, "rb") as f:
            files.append((name or os.path.basename(path), f.read()))

    # The partition: FAT16, a sector a cluster (at least 4085 clusters), up
    # to the last cylinder, which the BIOS keeps back (SeaBIOS's INT 13h
    # AH=08h, as a PC BIOS does; FDISK leaves it too, or the kernel warns of
    # a suspect partition).
    end = DISK_SECTORS - HEADS * SPT
    total = end - PART_START
    reserved, fats, root_entries = 1, 2, 512
    root_sectors = root_entries * 32 // SECTOR
    spf = 1
    while True:
        clusters = total - reserved - fats * spf - root_sectors
        need = -(-(clusters + 2) * 2 // SECTOR)
        if need <= spf:
            break
        spf = need
    assert 4085 <= clusters < 65525

    disk = bytearray(DISK_SECTORS * SECTOR)
    # The MBR: the LiteUSB image's code, one active partition (FAT16, type 6).
    disk[:446] = lite[:446]
    entry = bytes([0x80]) + chs(PART_START) + bytes([0x06]) + chs(end - 1) + struct.pack(
        "<II", PART_START, total)
    disk[446:462] = entry
    disk[510:512] = b"\x55\xaa"

    # The boot sector: FreeDOS's code, our parameter block.
    bs = bytearray(lite_bs)
    struct.pack_into("<HBHBHHBHHHII", bs, 11, SECTOR, 1, reserved, fats, root_entries, total, 0xF8, spf,
                     SPT, HEADS, PART_START, 0)
    bs[36] = 0x80  # drive
    bs[38] = 0x29
    struct.pack_into("<I", bs, 39, 0x1E7A1C00)  # volume serial
    bs[43:54] = b"LETNI-PC   "
    bs[54:62] = b"FAT16   "
    part = PART_START * SECTOR
    disk[part : part + SECTOR] = bs

    fat = bytearray(spf * SECTOR)
    struct.pack_into("<HH", fat, 0, 0xFFF8, 0xFFFF)
    root = bytearray(root_sectors * SECTOR)
    data = part + (reserved + fats * spf + root_sectors) * SECTOR
    label = b"LETNI-PC   " + bytes([0x08]) + bytes(10) + struct.pack("<HHHI", DOS_TIME, DOS_DATE, 0, 0)
    root[0:32] = label
    cluster = 2
    for i, (name, body) in enumerate(files, start=1):
        base, ext = name.split(".")
        n = max(1, -(-len(body) // SECTOR))
        if len(base) > 8 or len(ext) > 3 or name != name.upper():
            sys.exit(f"mkboot.py: not a DOS name: {name}")
        if cluster + n > clusters + 2:
            sys.exit(f"mkboot.py: no room for {name}")
        for k in range(n):
            struct.pack_into("<H", fat, 2 * (cluster + k), 0xFFFF if k == n - 1 else cluster + k + 1)
        at = data + (cluster - 2) * SECTOR
        disk[at : at + len(body)] = body
        root[32 * i : 32 * i + 32] = (base.ljust(8).encode() + ext.ljust(3).encode() + bytes([0x20]) +
                                      bytes(10) + struct.pack("<HHHI", DOS_TIME, DOS_DATE, cluster, len(body)))
        cluster += n
    for k in range(fats):
        at = part + (reserved + k * spf) * SECTOR
        disk[at : at + len(fat)] = fat
    at = part + (reserved + fats * spf) * SECTOR
    disk[at : at + len(root)] = root

    with open(args.out, "wb") as f:
        f.write(disk)


if __name__ == "__main__":
    main()
