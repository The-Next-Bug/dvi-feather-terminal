#!/usr/bin/env python3
"""AppleTalk over WiFi (LToUDP, a WiFi modem's AT+LOCALTALK), from a computer on
the same network: best the one the router (TashRouter) runs on, by cable.

  ltoudp.py watch [--interface IP]
      what goes over the network, every 5 seconds: frames and bytes, and of
      AppleTalk's transactions (ATP, which file servers use) how long the
      answers take and how many requests were made again, as when a packet is
      lost: after how long, and which of the up to eight packets of an answer
      were missing ("#7 x5": the last one, five times). Answers seen here and
      asked for again were lost between here and the Mac. Sends nothing.

  ltoudp.py relay [--interface IP] [--to IP]...
      sends each packet of the group to every other sender heard, or to the
      modems given, at its own address too (UDP port 1955). Our Zimodem takes
      those and drops the multicasts while the relay runs: over WiFi multicasts
      are slow, are not sent again when lost, and wait while any station of the
      network sleeps. What the modems send still goes to the group.

--interface is this computer's address on that network, needed if it has more
than one. Both can run beside the router and each other. Stop with Ctrl+C."""

import argparse
import select
import socket
import statistics
import struct
import time

GROUP, PORT, RELAY_PORT = "239.192.76.84", 1954, 1955
ALIVE_S = 2.0    # a word to the modems, frames or not (they wait 5 s)
FORGET_S = 600.0  # a sender not heard for so long
ATP = 3
TREQ, TRESP, TREL = 0x40, 0x80, 0xC0
TWICE_S = 0.005  # no Mac asks again so soon
SAME_S = 30.0  # the same number later is another transaction


class Relay:
    """Who gets what: packets and times in, (packet, address) out."""

    def __init__(self, fixed=()):
        self.fixed = list(fixed)
        self.heard = {}
        self.alive = 0.0

    def targets(self):
        return self.fixed or list(self.heard)

    def packet(self, data, sender, now):
        if len(data) < 4:
            return []
        self.heard[sender] = now
        return [(data, to) for to in self.targets() if to != sender]

    def tick(self, now):
        self.heard = {a: t for a, t in self.heard.items() if now - t < FORGET_S}
        if now - self.alive < ALIVE_S:
            return []
        self.alive = now
        return [(bytes(4), to) for to in self.targets()]


def atp(data):
    """(from, to, control, bitmap or number, transaction) of an ATP packet, or None."""
    frame = data[4:]
    if len(frame) < 3:
        return None
    if frame[2] == 1 and len(frame) >= 3 + 5 + 8:  # DDP's short header
        dst, src = (0, frame[0], frame[5]), (0, frame[1], frame[6])
        kind, body = frame[7], frame[8:]
    elif frame[2] == 2 and len(frame) >= 3 + 13 + 8:
        dnet, snet, dnode, snode, dsock, ssock, kind = struct.unpack(">HHBBBBB", frame[7:16])
        dst, src, body = (dnet, dnode, dsock), (snet, snode, ssock), frame[16:]
    else:
        return None
    if kind != ATP:
        return None
    return src, dst, body[0], body[1], body[2] << 8 | body[3]


class Watch:
    """Counts since the last report."""

    def __init__(self):
        self.open = {}  # (asker, answerer, transaction): [asked at, answers awaited, answered at, asked last]
        self.clear()

    def clear(self):
        self.frames = self.bytes = self.asked = self.again = self.twice = 0
        self.times, self.waits, self.lacking = [], [], [0] * 8

    def packet(self, data, now):
        self.frames += 1
        self.bytes += max(len(data) - 4, 0)
        p = atp(data)
        if not p:
            return
        src, dst, control, bits, tid = p
        if control & 0xC0 == TREQ and not bits:
            return  # a session's keep-alive: no answer, and the same again and again
        if control & 0xC0 == TREQ:
            key = (src, dst, tid)
            self.asked += 1
            t = self.open.get(key)
            if t and now - t[3] < TWICE_S:
                self.twice += 1
            elif t and now - (t[2] or t[0]) < SAME_S:
                self.again += 1
                self.waits.append(now - (t[2] or t[0]))
                for i in range(8):
                    self.lacking[i] += bits >> i & 1
                t[1], t[3] = bits, now
            else:
                self.open[key] = [now, bits, None, now]
        elif control & 0xC0 == TRESP:
            key = (dst, src, tid)
            if key not in self.open:
                return
            t = self.open[key]
            left = t[1] & ~(1 << (bits & 7))
            if control & 0x10:  # the last one: none after it
                left &= (1 << (bits & 7)) - 1
            if t[1] and not left:
                if not t[2]:
                    self.times.append(now - t[0])
                t[2] = now
            t[1] = left
        elif control & 0xC0 == TREL:  # the asker has it all
            self.open.pop((src, dst, tid), None)

    def report(self, seconds, now):
        self.open = {k: v for k, v in self.open.items() if now - (v[2] or v[0]) < 60}
        text = "%5d frames %7.1f KB/s" % (self.frames, self.bytes / 1024 / seconds)
        text += " | %4d requests, %d made again" % (self.asked, self.again)
        if self.waits:
            text += " after %.0f ms (middle), lacking %s" % (statistics.median(self.waits) * 1000, " ".join(
                "#%d x%d" % (i, n) for i, n in enumerate(self.lacking) if n))
        if self.twice:
            text += " | %d SEEN TWICE: a second router?" % self.twice
        if self.times:
            ms = [t * 1000 for t in self.times]
            text += " | answered in %.0f ms (middle), %.0f ms (longest)" % (statistics.median(ms), max(ms))
        self.clear()
        return text


def open_group(interface):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    if hasattr(socket, "SO_REUSEPORT"):
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
    s.bind(("", PORT))
    s.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP,
                 socket.inet_aton(GROUP) + socket.inet_aton(interface))
    return s


def main():
    a = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    a.add_argument("what", choices=["watch", "relay"])
    a.add_argument("--interface", default="0.0.0.0")
    a.add_argument("--to", action="append", default=[])
    args = a.parse_args()
    group = open_group(args.interface)
    out = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    relay, watch = Relay(args.to), Watch()
    known, since = set(), time.monotonic()
    while True:
        ready = select.select([group], [], [], 0.5)[0]
        now = time.monotonic()
        send = []
        if ready:
            data, (sender, _) = group.recvfrom(2048)
            if args.what == "relay":
                send = relay.packet(data, sender, now)
            else:
                watch.packet(data, now)
        if args.what == "relay":
            send += relay.tick(now)
            for to in set(relay.targets()) - known:
                known.add(to)
                print("to", to, flush=True)
            for data, to in send:
                try:
                    out.sendto(data, (to, RELAY_PORT))
                except OSError as e:
                    print("%s: %s" % (to, e), flush=True)
        elif now - since >= 5:
            print(watch.report(now - since, now), flush=True)
            since = now


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
