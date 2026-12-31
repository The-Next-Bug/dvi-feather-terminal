AppleTalk router for the WiFi modem
===================================

Connects Macintoshes on our WiFi modem (AT+LOCALTALK) with an EtherTalk network,
without multicasts over WiFi, which get lost. It needs Linux, Python 3.8 or later,
git, the ip command (iproute2), and a network device by cable. The modem needs the
Zimodem of the same release.

The routing is TashRouter's (https://github.com/lampmerchant/tashrouter, GPL-3.0),
which is not in here: "run.sh setup" fetches it from GitHub.

By hand:

  ./run.sh setup
  sudo ./run.sh --ethertalk eth0 --watch

eth0 is your network device (ip link lists them). Within seconds of the Mac's
"AppleTalk on" it says "modem <address>: direct". Ctrl+C stops it.
./run.sh --help lists the options: networks, zones, other devices.

With the computer, by systemd:

  sudo tar -xzf appletalk-router-VERSION.tar.gz -C /opt
  sudo /opt/appletalk-router/run.sh setup
  sudo cp /opt/appletalk-router/appletalk-router.service /etc/systemd/system/
  sudo nano /etc/systemd/system/appletalk-router.service     (eth0, networks, zones)
  sudo systemctl daemon-reload
  sudo systemctl enable --now appletalk-router
  journalctl -u appletalk-router -f                          (its log)

For a newer version: sudo systemctl stop appletalk-router, unpack it over the old
one, run setup again, and start it. If setup says that tashrouter-src is another
version, move that folder away and run it again.

- Stop any other TashRouter, and "ltoudp.py relay", first. The log says
  "ANOTHER ROUTER" if there is one.
- A firewall must let UDP ports 1954 and 1956 in.
- The networks' numbers must be the same as any other router's on that EtherTalk.
  A netatalk that keeps an address of the start-up range needs --ether-net 65280.
- A netatalk on this same computer is not reached with --ethertalk: use --tap.

Files: run.sh (starts it), router.py, directport.py (the port for the modems),
ltoudp.py (watches the network; relays for other routers),
appletalk-router.service (the example), LICENSE (MIT, for these files).
