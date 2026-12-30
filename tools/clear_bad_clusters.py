#!/usr/bin/env python3
"""Clear the "bad" marks in the FAT of a disk image, or of a drive.

    clear_bad_clusters.py IMAGE            say what is marked; change nothing
    clear_bad_clusters.py IMAGE --write    clear the marks
    clear_bad_clusters.py IMAGE --undo FILE    put back what --write changed

ScanDisk marks clusters that it cannot read, and never takes a mark back. An
image has no bad sectors of its own: letni-pc up to v0.24.0 could not reach
beyond 504 MB of a disk, which ScanDisk took for damage. Only the marks
change: files stay as they are. FAT12, FAT16 and FAT32, with a partition
table (logical drives too) or without. The PC must not be running from the
image meanwhile.
"""

import argparse
import os
import struct
import sys
import time

SECTOR = 512
FAT_TYPES = {0x01, 0x04, 0x06, 0x0B, 0x0C, 0x0E}
EXTENDED = {0x05, 0x0F, 0x85}


def read_at(f, sector, count=1):
    f.seek(sector * SECTOR)
    data = f.read(count * SECTOR)
    if len(data) != count * SECTOR:
        raise ValueError(f"the image ends before sector {sector + count}")
    return data


def table(sector):
    """The entries of a partition table: type, first sector."""
    if sector[510:512] != b"\x55\xaa":
        return []
    entries = [sector[446 + 16 * i:462 + 16 * i] for i in range(4)]
    return [(e[4], struct.unpack_from("<I", e, 8)[0]) for e in entries if e[4]]


def is_boot_sector(b):
    size, per_cluster, reserved, fats = struct.unpack_from("<HBHB", b, 11)
    return (size == SECTOR and per_cluster and per_cluster & (per_cluster - 1) == 0
            and reserved and fats in (1, 2) and (b[21] >= 0xF8 or b[21] == 0xF0))


def volumes(f):
    """The first sectors of the FAT volumes."""
    first = read_at(f, 0)
    if is_boot_sector(first):
        return [0]
    found = []
    for kind, start in table(first):
        if kind in FAT_TYPES:
            found.append(start)
        elif kind in EXTENDED:
            at, seen = start, set()
            while at not in seen:
                seen.add(at)
                following = None
                for k, s in table(read_at(f, at)):
                    if k in FAT_TYPES:
                        found.append(at + s)
                    elif k in EXTENDED:
                        following = start + s
                if following is None:
                    break
                at = following
    return found


class Volume:
    def __init__(self, f, start):
        b = read_at(f, start)
        if not is_boot_sector(b):
            raise ValueError(f"no FAT file system at sector {start}")
        self.start = start
        per_cluster, reserved, self.fats, root, total, _, fat_size = struct.unpack_from("<BHBHHBH", b, 13)
        self.fat_size = fat_size or struct.unpack_from("<I", b, 36)[0]
        total = total or struct.unpack_from("<I", b, 32)[0]
        data = reserved + self.fats * self.fat_size + (root * 32 + SECTOR - 1) // SECTOR
        if not self.fat_size or total <= data:
            raise ValueError(f"the boot sector at {start} makes no sense")
        self.fat_at = start + reserved
        self.cluster_bytes = per_cluster * SECTOR
        clusters = (total - data) // per_cluster
        self.bits = 12 if clusters < 4085 else 16 if clusters < 65525 else 32
        self.end = min(clusters + 2, self.fat_size * SECTOR * 8 // self.bits)
        self.bad = {12: 0xFF7, 16: 0xFFF7, 32: 0x0FFFFFF7}[self.bits]
        self.info = start + struct.unpack_from("<H", b, 48)[0] if self.bits == 32 else None

    def entries(self, fat):
        if self.bits == 16:
            return struct.unpack_from(f"<{self.end}H", fat)
        if self.bits == 32:
            return [v & 0x0FFFFFFF for v in struct.unpack_from(f"<{self.end}I", fat)]
        pairs = (struct.unpack_from("<H", fat, n * 3 // 2)[0] >> (n & 1) * 4 & 0xFFF for n in range(self.end))
        return list(pairs)

    def free(self, fat, n):
        if self.bits == 16:
            struct.pack_into("<H", fat, n * 2, 0)
        elif self.bits == 32:  # the top four bits are not the entry's
            struct.pack_into("<I", fat, n * 4, struct.unpack_from("<I", fat, n * 4)[0] & 0xF0000000)
        else:
            at = n * 3 // 2
            keep = 0x000F if n & 1 else 0xF000
            struct.pack_into("<H", fat, at, struct.unpack_from("<H", fat, at)[0] & keep)


def ranges(numbers):
    out = []
    for n in numbers:
        if out and out[-1][1] == n - 1:
            out[-1][1] = n
        else:
            out.append([n, n])
    return ", ".join(str(a) if a == b else f"{a}-{b}" for a, b in out[:8]) + (", ..." if len(out) > 8 else "")


def plan(f, start):
    """What to write to clear a volume's marks: [(sector, old, new)]."""
    v = Volume(f, start)
    copies = [bytearray(read_at(f, v.fat_at + i * v.fat_size, v.fat_size)) for i in range(v.fats)]
    tables = [v.entries(c) for c in copies]
    marked = {n for t in tables for n in range(2, v.end) if t[n] == v.bad}
    # A file that runs into a bad cluster would run into a free one.
    used = {t[n] for t in tables for n in range(2, v.end) if t[n] in marked}
    print(f"FAT{v.bits} volume at sector {start}, clusters of {v.cluster_bytes // 1024 or 0.5} KB:")
    if not marked:
        print("  no cluster is marked bad")
        return []
    clear = sorted(marked - used)
    print(f"  {len(marked)} marked bad ({len(marked) * v.cluster_bytes / 1048576:.1f} MB): {ranges(sorted(marked))}")
    if used:
        print(f"  left as they are, a file leads to them: {ranges(sorted(used))}")
    writes = []
    for i, copy in enumerate(copies):
        old = bytes(copy)
        for n in clear:
            if tables[i][n] == v.bad:
                v.free(copy, n)
        for s in range(v.fat_size):
            a, b = old[s * SECTOR:(s + 1) * SECTOR], bytes(copy[s * SECTOR:(s + 1) * SECTOR])
            if a != b:
                writes.append((v.fat_at + i * v.fat_size + s, a, b))
    if v.info and writes and v.info != start:  # FAT32's count of free clusters: not known
        old = read_at(f, v.info)
        if old[:4] == b"RRaA" and old[484:488] == b"rrAa":
            writes.append((v.info, old, old[:488] + b"\xff" * 4 + old[492:]))
    return writes


def undo(path, saved):
    with open(saved, "rb") as u:
        data = u.read()
    if len(data) % (8 + SECTOR) or not data:
        raise ValueError(f"{saved} is no undo file")
    with open(path, "r+b") as f:
        for at in range(0, len(data), 8 + SECTOR):
            f.seek(struct.unpack_from("<Q", data, at)[0] * SECTOR)
            f.write(data[at + 8:at + 8 + SECTOR])
        f.flush()
        os.fsync(f.fileno())
    print(f"{len(data) // (8 + SECTOR)} sectors put back")


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("image")
    p.add_argument("--write", action="store_true", help="clear the marks (without: only list them)")
    p.add_argument("--undo", metavar="FILE", help="put back the sectors saved in FILE")
    a = p.parse_args()
    if a.undo:
        undo(a.image, a.undo)
        return 0
    with open(a.image, "rb") as f:
        starts = volumes(f)
        if not starts:
            raise ValueError("no FAT volume in it")
        writes = [w for s in starts for w in plan(f, s)]
    if not writes:
        return 0
    if not a.write:
        print("Nothing changed. Add --write to clear the marks.")
        return 0
    saved = f"{a.image}.{time.strftime('%Y%m%d-%H%M%S')}.undo"
    with open(saved, "xb") as u:  # never over an earlier one
        for sector, old, _ in writes:
            u.write(struct.pack("<Q", sector) + old)
        u.flush()
        os.fsync(u.fileno())
    with open(a.image, "r+b") as f:
        for sector, _, new in writes:
            f.seek(sector * SECTOR)
            f.write(new)
        f.flush()
        os.fsync(f.fileno())
    print(f"Cleared: {len(writes)} sectors written. The old ones are in {saved}")
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError) as e:
        sys.exit(f"clear_bad_clusters: {e}")
