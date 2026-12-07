#!/usr/bin/env python3
"""Intel HEX (as DRI's MAC and RMAC write it) to a binary image.

Usage: hex2bin.py HEX BASE SIZE OUTPUT

Writes the SIZE bytes from address BASE (both hex or decimal, as Python
reads them: 0xE400) to OUTPUT; bytes the file does not set are 0. Fails if
the file sets a byte outside them, has a bad checksum or no end record
(type 1, or DRI's: a record of length 0, as LOAD takes it).
A ^Z ends the file, as on CP/M.
"""

import sys


def records(data, where="HEX file"):
    """(address, bytes) for each data record of Intel HEX text data, up
    to the end record (type 1, or DRI's: a record of length 0)."""
    text = data.split(b"\x1a")[0].decode("ascii")
    for number, line in enumerate(text.split(), 1):
        if not line.startswith(":"):
            sys.exit(f"{where}:{number}: not a HEX record")
        record = bytes.fromhex(line[1:])
        if sum(record) & 0xFF:
            sys.exit(f"{where}:{number}: bad checksum")
        length, address, kind = record[0], record[1] << 8 | record[2], record[3]
        if kind == 1 or length == 0:  # DRI's tools end with a 0-length record
            return
        if kind != 0 or len(record) != length + 5:
            sys.exit(f"{where}:{number}: unexpected record")
        yield address, record[4:4 + length]
    sys.exit(f"{where}: no end record")


def load(path, base, size):
    image = bytearray(size)
    with open(path, "rb") as f:
        data = f.read()
    for address, data in records(data, path):
        if not (base <= address and address + len(data) <= base + size):
            sys.exit(f"{path}: {address:04X}H-{address + len(data) - 1:04X}H is outside "
                     f"{base:04X}H-{base + size - 1:04X}H")
        image[address - base:address - base + len(data)] = data
    return image


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    path, base, size, output = sys.argv[1], int(sys.argv[2], 0), int(sys.argv[3], 0), sys.argv[4]
    with open(output, "wb") as f:
        f.write(load(path, base, size))


if __name__ == "__main__":
    main()
