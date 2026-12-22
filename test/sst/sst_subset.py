#!/usr/bin/env python3
"""Make test_sst's subset of a SingleStepTests suite (scripts/sst.sh subset).

sst_subset.py SUITE_DIR PASSES CSV|- PER_FILE OUT.sstp

SUITE_DIR's *.MOO.gz files; PASSES, sst_run -p's lines ("NAME i j ...",
the tests the core passed); CSV, the 386 suite's 80386.csv for its
undefined flags (or -); PER_FILE tests a file, spread evenly over the
ones that passed. Each file is cut down to a MOO file of those tests: the
header and META counts set to match, the cycle traces (CYCL) emptied and
GMET dropped (test_sst needs neither). See test/test_sst.c for the .sstp
layout.
"""
import gzip
import os
import struct
import sys


def chunks(b, o, end):
    while o + 8 <= end:
        tag = b[o:o + 4]
        n = struct.unpack_from('<I', b, o + 4)[0]
        yield tag, o + 8, n
        o += 8 + n


def chunk(tag, payload):
    return tag + struct.pack('<I', len(payload)) + payload


def trim_test(b, o, n):
    out = bytearray(b[o:o + 4])  # the test's index
    for tag, so, sn in chunks(b, o + 4, o + n):
        if tag == b'CYCL':
            out += chunk(tag, struct.pack('<I', 0))
        elif tag != b'GMET':
            out += chunk(tag, b[so:so + sn])
    return chunk(b'TEST', bytes(out))


def cut(data, keep):
    head = bytearray()
    tests = []
    for tag, o, n in chunks(data, 0, len(data)):
        if tag == b'TEST':
            tests.append((o, n))
        elif tag == b'MOO ':
            p = bytearray(data[o:o + n])
            struct.pack_into('<I', p, 4, len(keep))
            head += chunk(tag, bytes(p))
        elif tag == b'META':
            p = bytearray(data[o:o + n])
            struct.pack_into('<I', p, 15, len(keep))
            head += chunk(tag, bytes(p))
        else:
            head += chunk(tag, data[o:o + n])
    return bytes(head) + b''.join(trim_test(data, *tests[i]) for i in keep)


def umasks(csv):
    masks = {}
    if csv == '-':
        return masks
    with open(csv) as f:
        next(f)
        for line in f:
            col = line.rstrip('\n').split(',')
            if len(col) < 40:
                continue
            key = col[0] + ('.' + col[4] if col[4] else '')
            masks[key] = int(col[39], 16) if col[39] else 0xffffffff
    return masks


def file_mask(masks, name):
    key = name.split('.MOO')[0]
    while key[:2] in ('66', '67') and len(key) > 2:
        key = key[2:]
    return masks.get(key, 0xffffffff)


def main():
    suite, passes_path, csv, per_file, out = sys.argv[1:6]
    per_file = int(per_file)
    passes = {}
    with open(passes_path) as f:
        for line in f:
            words = line.split()
            if words:
                passes[words[0]] = [int(w) for w in words[1:]]
    masks = umasks(csv)
    records = []
    for name in sorted(passes):
        ok = passes[name]
        if not ok:
            continue
        step = len(ok) / min(per_file, len(ok))
        keep = sorted({ok[int(i * step)] for i in range(min(per_file, len(ok)))})
        with gzip.open(os.path.join(suite, name)) as g:
            moo = cut(g.read(), keep)
        nb = name.encode()
        records.append(struct.pack('<H', len(nb)) + nb +
                       struct.pack('<II', file_mask(masks, name), len(moo)) + moo)
    with open(out, 'wb') as f:
        f.write(b'SSTP' + struct.pack('<I', len(records)) + b''.join(records))
    print(f'{out}: {len(records)} files, {os.path.getsize(out)} bytes')


if __name__ == '__main__':
    main()
