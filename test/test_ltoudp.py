#!/usr/bin/env python3
"""tools/ltoudp.py's relay and transaction times, without a network."""
import importlib.util
import pathlib

spec = importlib.util.spec_from_file_location(
    "ltoudp", pathlib.Path(__file__).resolve().parent.parent / "tools" / "ltoudp.py")
lt = importlib.util.module_from_spec(spec)
spec.loader.exec_module(lt)

r = lt.Relay()
assert r.packet(b"idA\0\x05\x05\x81", "10.0.0.5", 0) == []  # nobody else yet
p = b"idB\0\xff\x07\x01x"
assert r.packet(p, "10.0.0.7", 1) == [(p, "10.0.0.5")]
assert r.packet(b"x", "10.0.0.9", 1) == [] and "10.0.0.9" not in r.heard
assert r.tick(3) == [(bytes(4), "10.0.0.5"), (bytes(4), "10.0.0.7")]
assert r.tick(4) == []
assert r.packet(p, "10.0.0.7", 500) and r.tick(700) == [(bytes(4), "10.0.0.7")]  # .5 forgotten
assert lt.Relay(["10.0.0.5"]).packet(p, "10.0.0.7", 0) == [(p, "10.0.0.5")]


def short(to, sender, dsock, ssock, control, bits, tid):
    return bytes(4) + bytes([to, sender, 1, 0, 13, dsock, ssock, 3, control, bits, tid >> 8, tid & 255]) + bytes(4)


def long(to, sender, dsock, ssock, control, bits, tid):
    return (bytes(4) + bytes([9, 9, 2, 0, 21, 0, 0, 0, 3, 0, 3, to, sender, dsock, ssock, 3,
                              control, bits, tid >> 8, tid & 255]) + bytes(4))


for make in short, long:
    w = lt.Watch()
    w.packet(make(1, 2, 250, 251, 0x40, 0b111, 77), 10.0)
    w.packet(make(1, 2, 250, 251, 0x40, 0b111, 77), 10.1)  # made again
    w.packet(make(2, 1, 251, 250, 0x80, 0, 77), 10.2)
    assert not w.times
    w.packet(make(2, 1, 251, 250, 0x90, 1, 77), 10.5)  # the last: two were enough
    assert w.asked == 2 and w.again == 1 and abs(w.times[0] - 0.5) < 1e-6
    text = w.report(5, 11)
    assert "1 made again" in text and "500 ms" in text
w = lt.Watch()
w.packet(bytes(4) + b"\xff\x05\x81", 0)  # LLAP's own: a frame, no transaction
assert w.frames == 1 and w.asked == 0
