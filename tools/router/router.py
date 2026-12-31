#!/usr/bin/env python3
"""TashRouter with our port for WiFi modems (directport.py). run.sh starts it."""

import argparse
import logging
import pathlib
import signal
import sys
import threading
import time

HERE = pathlib.Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE / "tashrouter-src"), str(HERE.parent)]


def networks(text):
    low, _, high = text.partition("-")
    low, high = int(low), int(high or low)
    if not 1 <= low <= high <= 65534:
        raise argparse.ArgumentTypeError("a network number, or two as 3-5")
    return low, high


def main():
    a = argparse.ArgumentParser(prog="run.sh", formatter_class=argparse.ArgumentDefaultsHelpFormatter,
                                description="An AppleTalk router between our WiFi modems and EtherTalk.")
    a.add_argument("--ethertalk", metavar="DEVICE", help="a network device by cable, as eth0: EtherTalk by a macvtap "
                   "device on it, which is made if need be (root)")
    a.add_argument("--macvtap", metavar="NAME", help="or a macvtap device that is there")
    a.add_argument("--tap", metavar="NAME", help="or a tap device, for a netatalk on this computer")
    a.add_argument("--ether-net", type=networks, default="3-5", help="EtherTalk's network numbers")
    a.add_argument("--ether-zone", default="EtherTalk Network")
    a.add_argument("--wifi-net", type=int, default=1, help="the modems' network number")
    a.add_argument("--wifi-zone", default="LToUDP Network")
    a.add_argument("--interface", default="0.0.0.0", help="this computer's address on the modems' network, "
                   "if it has several (for the group)")
    a.add_argument("--no-group", action="store_true", help="no multicast at all: modems that know this router only")
    a.add_argument("--watch", action="store_true", help="what goes over the modems' network, every 5 s")
    a.add_argument("--debug", action="store_true", help="TashRouter's log of everything: slow")
    args = a.parse_args()

    from ltoudp import Watch
    from directport import DirectPort
    from tashrouter.netlog import set_log_str_func
    from tashrouter.router.router import Router

    logging.basicConfig(level=logging.DEBUG if args.debug else logging.INFO, format="%(asctime)s %(message)s")
    if args.debug:
        set_log_str_func(logging.debug)
    watch, lock = Watch(), threading.Lock()

    def seen(data, now):
        with lock:
            watch.packet(data, now)

    ports = [DirectPort(interface=args.interface, group=not args.no_group, watch=seen if args.watch else None,
                        say=logging.info, seed_network=args.wifi_net, seed_zone_name=args.wifi_zone.encode("mac_roman"))]
    ether = {"seed_network_min": args.ether_net[0], "seed_network_max": args.ether_net[1],
             "seed_zone_names": [args.ether_zone.encode("mac_roman")]}
    if args.macvtap:
        from tashrouter.port.appletalk.ethertalk.macvtap import MacvtapPort
        ports.append(MacvtapPort(macvtap_name=args.macvtap, **ether))
    if args.tap:
        from tashrouter.port.appletalk.ethertalk.tap import LinuxTapPort
        ports.append(LinuxTapPort(tap_name=args.tap, hw_addr=bytes((2, 0, 0, 0x4c, 0x54, 1)), **ether))
    if len(ports) == 1:
        logging.info("no EtherTalk (--ethertalk, --macvtap, --tap): the modems and the group only")
    router = Router("router", ports=tuple(ports))
    router.start()
    logging.info("running; Ctrl+C stops it")
    signal.signal(signal.SIGTERM, lambda *_: sys.exit(0))
    since = time.monotonic()
    try:
        while True:
            time.sleep(5)
            if args.watch:
                now = time.monotonic()
                with lock:
                    text = watch.report(now - since, now)
                since = now
                print(text, flush=True)
    except (KeyboardInterrupt, SystemExit):
        router.stop()


if __name__ == "__main__":
    main()
