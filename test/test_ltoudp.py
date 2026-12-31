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

# All answered here, but the asker lacks the last two and asks again a second later.
w = lt.Watch()
w.packet(short(1, 2, 250, 251, 0x60, 0xFF, 5), 1.0)
for i in range(8):
    w.packet(short(2, 1, 251, 250, 0x90 if i == 7 else 0x80, i, 5), 1.01)
w.packet(short(1, 2, 250, 251, 0x60, 0xC0, 5), 2.01)
w.packet(short(2, 1, 251, 250, 0x80, 6, 5), 2.02)
w.packet(short(2, 1, 251, 250, 0x90, 7, 5), 2.02)
text = w.report(5, 5)
assert "2 requests, 1 made again after 1000 ms (middle), lacking #6 x1 #7 x1 | answered in 10 ms" in text, text
w.packet(short(1, 2, 250, 251, 0x40, 0, 6), 2.02)  # a keep-alive
assert w.asked == 0
w.packet(short(1, 2, 250, 251, 0xC0, 0, 5), 2.03)
w.packet(short(1, 2, 250, 251, 0x60, 0xFF, 7), 2.5)  # routed on by a second router
w.packet(short(1, 2, 250, 251, 0x60, 0xFF, 7), 2.501)
assert w.again == 0 and "1 SEEN TWICE" in w.report(5, 2.6)
w.packet(short(1, 2, 250, 251, 0xC0, 0, 7), 2.6)
assert not w.open
w.packet(short(1, 2, 250, 251, 0x60, 0xFF, 5), 3.0)  # released: a new one
assert w.asked == 1 and w.again == 0
w = lt.Watch()
w.packet(bytes(4) + b"\xff\x05\x81", 0)  # LLAP's own: a frame, no transaction
assert w.frames == 1 and w.asked == 0
