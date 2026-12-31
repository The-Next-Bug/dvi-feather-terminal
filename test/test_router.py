#!/usr/bin/env python3
"""tools/router's Hub: who gets which frame, without TashRouter or a network."""
import pathlib
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent / "tools" / "router"))
from directport import FORGET_S, HERE, Hub  # noqa: E402

h = Hub(b"rout")
A, B, M = b"\0\0\0A", b"\0\0\0B", b"emul"
a, b = "10.0.0.5", "10.0.0.6"
assert h.from_modem(A, a, 0) == ([(HERE, a)], None)  # it says hello
assert h.from_modem(A + b"\1", a, 0) == ([], None) and h.from_modem(b"x", "10.0.0.9", 0) == ([], None)
assert h.from_modem(b"rout\5\5\x81", "10.0.0.9", 0) == ([], None) and list(h.modems) == [a]
h.from_modem(B, b, 1)
enq = b"\5\5\x81"
assert h.from_modem(A + enq, a, 1) == ([(A + enq, b), (A + enq, None)], enq)  # is 5 taken? to all others
assert 5 not in h.nodes
data = b"\xff\5\1\0\6x"
assert h.from_modem(A + data, a, 1) == ([(A + data, b), (A + data, None)], data)
assert h.nodes == {5: a}
# To node 5: there alone, whoever sends it.
to5 = b"\5\7\1\0\6x"
assert h.from_group(M + to5) == ([(M + to5, a)], to5)
assert h.send(to5) == [(b"rout" + to5, a)]
assert h.send(b"\7\1\1\0\6x") == [(b"rout\7\1\1\0\6x", None)]
assert h.from_modem(A + b"\7\5\1\0\6x", a, 2)[0] == [(A + b"\7\5\1\0\6x", None)]
assert h.from_group(M + b"\7\7\1\0\6x")[0] == []  # both in the group: they hear each other
# To the router: nobody else's.
h.node = 1
assert h.from_modem(A + b"\1\5\1\0\6x", a, 2) == ([], b"\1\5\1\0\6x")
assert h.from_modem(A + b"\1\1\x81", a, 2)[0]  # but who asks for its number is heard by all
h.node = 0
# Another router says so every 10 s.
rtmp = M + b"\xff\xfd\1\0\x0c\1\1\1" + bytes(7)
assert h.other_router(M + data) is None and h.other_router(rtmp) == 0xFD and h.other_router(rtmp) is None
# To one not heard yet, and to all: everywhere.
assert [t for _, t in h.send(b"\x09\1\1\0\6x")] == [a, b, None] == [t for _, t in h.send(b"\xff\1\1\0\6x")]
# What we have sent to the group ourselves.
assert h.from_group(A + data) == ([], None) == h.from_group(b"rout" + data) == h.from_group(M)
# B says hello, A no more: then its number is anybody's, and it may use the group.
h.from_modem(B, b, FORGET_S)
assert h.tick(FORGET_S + 2.5) == [a] and h.nodes == {7: None}
assert h.from_group(A + data) == ([(A + data, b)], data)
assert h.send(to5) == [(b"rout" + to5, None)]  # and is found there
h = Hub(b"rout", group=False)
h.from_modem(A, a, 0)
assert h.from_modem(A + data, a, 0) == ([], data) and h.send(data) == [(b"rout" + data, a)]
