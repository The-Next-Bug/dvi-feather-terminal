#!/usr/bin/env python3
"""LS-DOS 6.3.1's disk without MODELA/III (UPSTREAM.md).

Usage: remove_modela.py LD4-631.DSK OUTPUT.dsk [ROM...]

MODELA/III is the Model III's ROM as a file, which a Model 4P loads into its
RAM; the machine here has its own, and that ROM is not ours to give. The file
leaves the directory, as REMOVE would take it, and its sectors are wiped, as
REMOVE would not. Nothing else on the disk changes. With ROMs it checks that
no whole sector of theirs is left.
"""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[2] / "tools"))
sys.dont_write_bytecode = True
import trs80disk  # noqa: E402

NAME = b"MODELA  III"
DIRECTORY = 20    # the track; sector 0 has the granules in use, 1 the names' hashes, the rest the entries
ENTRY = 32
GRANULE = 6       # sectors, of 18 on a track
GRANULES = 3      # on a track


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    disk = trs80disk.read(Path(sys.argv[1]).read_bytes())

    def index(track, number):
        return next(i for i, s in enumerate(disk.at(track, 0)) if s.number == number)

    def change(track, number, data):
        i = index(track, number)
        sector = disk.at(track, 0)[i]
        assert len(data) == len(sector.data)
        disk.at(track, 0)[i] = sector._replace(data=bytes(data))

    def data(track, number):
        return bytearray(disk.at(track, 0)[index(track, number)].data)

    used, hashes = data(DIRECTORY, 0), data(DIRECTORY, 1)
    found = [(n, at) for n in range(2, 18) for at in range(0, 256, ENTRY)
             if data(DIRECTORY, n)[at] & 0x90 == 0x10 and data(DIRECTORY, n)[at + 5:at + 16] == NAME]
    if len(found) != 1:
        sys.exit("no MODELA/III on it")
    number, at = found[0]
    entries = data(DIRECTORY, number)
    entry = entries[at:at + ENTRY]
    if entry[24] != 0xff:
        sys.exit("MODELA/III is in more pieces than this can follow")
    first = entry[22] * GRANULES + (entry[23] >> 5)
    wiped = []
    for granule in range(first, first + (entry[23] & 0x1f) + 1):
        track, part = divmod(granule, GRANULES)
        if not used[track] >> part & 1:
            sys.exit("its granules are not in use")
        used[track] &= ~(1 << part)
        for sector in range(part * GRANULE, (part + 1) * GRANULE):
            change(track, sector, b"\xe5" * 256)
            wiped.append((track, sector))
    entries[at:at + ENTRY] = bytes(ENTRY)
    hashes[(at & 0xe0) | (number - 2)] = 0
    change(DIRECTORY, 0, used)
    change(DIRECTORY, 1, hashes)
    change(DIRECTORY, number, entries)
    for rom in sys.argv[3:]:
        rom = Path(rom).read_bytes()
        for track in range(len(disk.tracks)):
            for sector in disk.at(track, 0):
                if len(set(sector.data)) > 16 and sector.data in rom:
                    sys.exit(f"{track}, {sector.number}: still a piece of a ROM")
    Path(sys.argv[2]).write_bytes(trs80disk.write_jv3(disk))
    print(f"MODELA/III removed: {len(wiped)} sectors wiped, tracks {wiped[0][0]} to {wiped[-1][0]}")


if __name__ == "__main__":
    main()
