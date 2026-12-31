"""A TashRouter port for AppleTalk over WiFi without multicast (bd 4ps).

Our WiFi modem (Zimodem's AT+LOCALTALK) looks for it by broadcast; frames then go
between the two addresses only. Over WiFi an access point sends multicasts once,
unacknowledged, and each one lost costs a Mac some 2 s.

  modem to router, UDP port 1956: its four bytes alone, every 2 s (by broadcast
      until it is answered); or those and an LLAP frame
  router to modem, UDP port 1955: 0 0 0 1, the answer to that; or the sender's
      four bytes and an LLAP frame

What speaks LToUDP by multicast (Mini vMac, Snow, a modem that has not found the
router) is on the same LocalTalk network through the port, unless group=False.

In a TashRouter script of your own, in place of LtoudpPort:

  from directport import DirectPort
  DirectPort(seed_network=1, seed_zone_name=b'LToUDP Network')

TashRouter (lampmerchant, GPL-3.0) is not part of this project: run.sh fetches it."""

import os
import select
import socket
import struct
import threading
import time

try:
    from tashrouter.port.appletalk.localtalk import LocalTalkPort
except ImportError:  # the test, which needs Hub alone
    LocalTalkPort = object

GROUP, GROUP_PORT = "239.192.76.84", 1954
MODEM_PORT, ROUTER_PORT = 1955, 1956
HERE = bytes((0, 0, 0, 1))
FORGET_S = 10.0  # a modem not heard: it gives up on us after 5 s
FRAME_MAX = 603
ALL = 0xFF


class Hub:
    """Who is where: frames in, [(frame with its sender's bytes, address or None
    for the group)] out."""

    def __init__(self, own_id, group=True):
        self.own_id = own_id
        self.group = group
        self.node = 0  # the router's own number, once it has one
        self.routers = set()  # others heard
        self.modems = {}  # address: [its four bytes, last heard]
        self.nodes = {}   # LocalTalk node: address, None: in the group

    def _to(self, data, but):
        """To whom a frame goes: a node that was heard, there alone."""
        places = list(self.modems) + ([None] if self.group else [])
        node, kind = data[4], data[6]
        if kind < 0x80 and node == self.node and node:
            return []  # the router's alone: another one on the group would route it too
        if node != ALL and kind < 0x80 and self.nodes.get(node, ALL) in places:
            places = [self.nodes[node]]
        return [(data, to) for to in places if to != but]

    def send(self, frame):
        return self._to(self.own_id + frame, but=ALL)

    def _heard(self, data, place):
        """A frame from there: on to the others. A node is there once it sends data;
        an ENQ asks for a number that may be another's."""
        if data[6] < 0x80:
            self.nodes[data[5]] = place
        return self._to(data, but=place)

    def from_modem(self, data, address, now):
        """(what to send, the frame for the router or None)"""
        if len(data) < 4 or len(data) > 4 + FRAME_MAX or data[:4] == self.own_id:
            return [], None
        self.modems[address] = [data[:4], now]
        if len(data) == 4:
            return [(HERE, address)], None
        if len(data) < 7:
            return [], None
        return self._heard(data, address), data[4:]

    def from_group(self, data):
        # What we have sent there comes back: our own, and the modems'.
        if not 7 <= len(data) <= 4 + FRAME_MAX or data[:4] == self.own_id or \
                any(data[:4] == m[0] for m in self.modems.values()):
            return [], None
        return self._heard(data, None), data[4:]

    def other_router(self, data):
        """The node of another router that has just been heard for the first time:
        it tells its network's number (RTMP, DDP type 1, from socket 1)."""
        if len(data) < 12 or data[6] != 1 or data[10:12] != b"\1\1" or data[5] in self.routers:
            return None
        self.routers.add(data[5])
        return data[5]

    def tick(self, now):
        """The addresses given up."""
        gone = [a for a, m in self.modems.items() if now - m[1] > FORGET_S]
        for a in gone:
            del self.modems[a]
        self.nodes = {n: a for n, a in self.nodes.items() if a not in gone}
        return gone


class DirectPort(LocalTalkPort):
    """interface: this computer's address on the modems' network, needed for the
    group if it has several. watch: called with each packet and the time."""

    def __init__(self, interface="0.0.0.0", group=True, watch=None, say=print, **kwargs):
        super().__init__(respond_to_enq=True, **kwargs)
        self._interface = interface
        self._hub = Hub(struct.pack(">L", os.getpid()), group)
        self._watch, self._say = watch, say
        self._lock = threading.Lock()  # the hub: the router sends from its own threads
        self._direct = self._group = self._thread = None
        self._stop = False

    def short_str(self):
        return "WiFi modems"

    __str__ = __repr__ = short_str

    def start(self, router):
        self._direct = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self._direct.bind(("", ROUTER_PORT))
        if self._hub.group:
            s = self._group = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            if hasattr(socket, "SO_REUSEPORT"):
                s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEPORT, 1)
            s.bind(("", GROUP_PORT))
            own = socket.inet_aton(self._interface)
            s.setsockopt(socket.IPPROTO_IP, socket.IP_ADD_MEMBERSHIP, socket.inet_aton(GROUP) + own)
            s.setsockopt(socket.IPPROTO_IP, socket.IP_MULTICAST_IF, own)
        super().start(router)
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def stop(self):
        super().stop()
        self._stop = True
        self._thread.join()
        for s in self._direct, self._group:
            if s:
                s.close()

    def set_node_id(self, node):
        super().set_node_id(node)
        self._hub.node = node

    def _transmit(self, packets):
        for data, to in packets:
            try:
                if to is None:
                    self._group.sendto(data, (GROUP, GROUP_PORT))
                else:
                    self._direct.sendto(data, (to, MODEM_PORT))
            except OSError as e:  # a network that is away: as a cable pulled out
                self._say("%s: %s" % (to or "the group", e))

    def _seen(self, data):
        if self._watch and len(data) >= 7:
            self._watch(data, time.monotonic())

    def send_frame(self, frame_data):
        with self._lock:
            packets = self._hub.send(bytes(frame_data))
        self._seen(self._hub.own_id + frame_data)
        self._transmit(packets)

    def _run(self):
        sockets = [s for s in (self._direct, self._group) if s]
        while not self._stop:
            for s in select.select(sockets, [], [], 0.25)[0]:
                try:
                    data, (address, _) = s.recvfrom(2048)
                except OSError:  # an ICMP error of an earlier packet
                    continue
                new = False
                with self._lock:
                    if s is self._direct:
                        new = address not in self._hub.modems
                        packets, frame = self._hub.from_modem(data, address, time.monotonic())
                        new = new and address in self._hub.modems
                    else:
                        packets, frame = self._hub.from_group(data)
                        other = self._hub.other_router(data) if frame else None
                        if other:
                            self._say("ANOTHER ROUTER on this network: %s, node %d. Stop one of the two: with both, "
                                      "requests may reach a server twice." % (address, other))
                if new:
                    self._say("modem %s: direct" % address)
                self._transmit(packets)
                if frame:
                    self._seen(data)
                    # Data for other nodes is not the router's.
                    if frame[0] in (ALL, self.node) or frame[2] >= 0x80:
                        self.inbound_frame(frame)
            with self._lock:
                gone = self._hub.tick(time.monotonic())
            for address in gone:
                self._say("modem %s: gone" % address)
