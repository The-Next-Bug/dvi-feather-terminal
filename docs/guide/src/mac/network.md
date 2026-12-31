# Networking

The board's one serial line is either of the Mac's two ports, as **Use** on
set-up's **Line** tab says:

| Mode | Use | The Mac has |
|---|---|---|
| serial port | `modem port` | its modem port on the board's [serial port](../platform/serial.md), at the rate its program sets |
| WiFi modem | `modem port` | the [WiFi modem](../platform/wifi-modem.md) on its modem port: for [dialing out](#the-modem-port) and [TCP/IP](#tcpip-on-the-mac) |
| WiFi modem | `printer port` | [AppleTalk over WiFi](#appletalk-over-wifi) on its printer port, and nothing on the modem port |

So it is TCP/IP or AppleTalk, not both at once. With `modem port` nothing is on
the printer port: leave AppleTalk **Inactive** in the Chooser.

Only the Frankless has a WiFi modem of its own. On the Feathers a Zimodem can be
wired to the serial port ([Set-up](../platform/setup.md#the-line-tab), a
**bare** one); that has not been tried with the Mac.

## The modem port

A terminal program such as ZTerm talks to what is on the serial port, or dials
with the WiFi modem by Hayes commands (`ATDT host:port`) and hangs up with DTR.
The line to the Frankless's modem stays at the Line tab's **Modem rate** (921600 baud unless changed) whatever the program
sets; what comes in still reaches the Mac at the program's rate.

## Turning the WiFi modem on

This is for the Frankless; a Zimodem wired to a Feather is set up on the modem
itself.

1. Shut the Mac down: saving a new Mode restarts the board.
2. On set-up's **Line** tab set **Mode** to **WiFi modem**; on the Frankless
   **Modem** is then `managed`.
3. **Return** on **WiFi network** opens its page: type the **Network** and its
   **Password**.
4. **F10** saves and restarts the board, and the modem joins the network. The
   same page then shows it at **Joined**.

TCP/IP and AppleTalk both need a recent Zimodem on the modem. It is a
ZIP of its own in the release, `dvi-modem-<version>.zip`: `esp12f/ZIMODEM.ZMI`
for the ESP-12F, `xhc3f/ZIMODEM.ZMI` for the XH-C3F. Copy it to the root of the
card or a stick and choose **Update its firmware** on the WiFi network page
([more](../terminal/wifi-modem.md#updating-the-modules-firmware)). A module that
never had Zimodem takes it only once the **Modem** row says `no answer`, about 80
seconds after the start.

## TCP/IP on the Mac

MacTCP, which System 7.5.3's Easy Install puts in, and MacPPP, from that CD,
put the Mac on the network through the WiFi modem's
[PPP](../platform/wifi-modem.md#a-computers-own-tcpip-ppp-and-slip). The modem
needs a Zimodem that has it working: see there. (Runs on a Frankless with the
XH-C3F.)

1. [Turn the WiFi modem on](#turning-the-wifi-modem-on), with **Use** at **modem
   port**.
2. On the 7.5.3 CD open `CD Extras`, then `MacPPP`. Drag `Config PPP` and `PPP`
   onto the System Folder, let the Mac put them where they belong, and restart.
3. In the Chooser (Apple menu) make AppleTalk **Inactive**.
4. Control panel **MacTCP**: click **PPP**, then **More**. Leave Obtain Address
   at **Server**, so that the modem gives the Mac its address. Under Domain Name
   Server Information put `.` as the domain and your router's address (or
   another name server's), and click its Default.
5. Control panel **Config PPP**: Port Name is **Modem Port**. In **Config** set
   Port Speed to 57600 and Phone num to `5517546`; the rest stays as it is.
6. **Open** connects, and so does any program that uses MacTCP. **Close** hangs
   up.

The port has one user at a time: quit ZTerm first. MacPPP's "not a reliable
connection" means an older Zimodem on the modem.

## AppleTalk over WiFi

The Mac's printer port can be a LocalTalk network that goes over WiFi, for file
sharing with other Macs, emulators and, through a router, EtherTalk. It takes the
line that the modem port has otherwise, so it is this or MacPPP.

1. The modem needs a Zimodem with
   [`AT+LOCALTALK`](../platform/wifi-modem.md#appletalk-localtalk-over-wifi).
   [Turn it on and join it to the network](#turning-the-wifi-modem-on).
2. On the Line tab set **Use** to **printer port** (no restart; **F10** keeps
   it). The status line then says `AppleTalk on` once the modem has it;
   `refused` means that the modem has no WiFi network, or a Zimodem too old for
   this, `no modem` that nothing answers. It tries again by itself.
3. In the Chooser make AppleTalk **Active**. If it was active while the modem
   still started, turn it off and on again, so that the Mac makes sure its node
   number is free.
4. **AppleShare** in the Chooser lists the file servers.

A second Mac here, or an emulator that speaks LToUDP, such as Snow, is on the
same network without more. For EtherTalk, which netatalk and later Macs speak,
run [a router](#the-router) on a computer on that network. The computer needs a
cable to the network for that: WiFi often does not carry EtherTalk. WiFi access
points that keep their clients apart, or hold back multicasts, stop LToUDP.

### The router

`tools/router/run.sh` (in the source; Linux, Python 3.8 or later, git) runs
[TashRouter](https://github.com/lampmerchant/tashrouter), which it fetches at the
first start, with a port of ours for the WiFi modem. The modem finds it by itself
and then sends to it, and gets from it, without multicasts: over WiFi those are
not sent again when lost, and each one lost costs the Mac 2 seconds. A copy that
took minutes is done in half a minute without them. The Zimodem must be this
release's.

```
sudo tools/router/run.sh --ethertalk eth0
```

`eth0` is the computer's network device by cable; `ip link` lists them. The log
says `modem 192.168.1.20: direct` once the modem has found it: a few seconds after
the status line has `AppleTalk on`. If it does not come, let UDP port 1956 through
the computer's firewall. More:

- `--ether-net 3-5`, `--ether-zone NAME`, `--wifi-net 1`, `--wifi-zone NAME`: the
  networks' numbers and zones.
- `--watch`: what goes over the modems' network, every 5 seconds
  ([below](#if-appletalk-is-slow)).
- `--interface ADDRESS`: the computer's address on the modems' network, if it has
  several.
- `--no-group`: no multicasts at all. Otherwise emulators that speak LToUDP are on
  the modems' network through the router.
- `--tap NAME` instead of `--ethertalk`: a tap device, for a netatalk on the same
  computer.

Run one router only, and no `tools/ltoudp.py relay` with it. With a second one,
such as a TashRouter from before, requests can reach the file server twice: the log
then says `ANOTHER ROUTER`, and `--watch` has requests `SEEN TWICE`.

#### Starting it with the computer

`scripts/package-router.sh` (in the source, from a git clone) packs the router into
`dist/appletalk-router-<version>.tar.gz`, with an example systemd unit. On the
computer that is to run it:

```
sudo tar -xzf appletalk-router-<version>.tar.gz -C /opt
sudo /opt/appletalk-router/run.sh setup
sudo cp /opt/appletalk-router/appletalk-router.service /etc/systemd/system/
sudo nano /etc/systemd/system/appletalk-router.service
sudo systemctl daemon-reload
sudo systemctl enable --now appletalk-router
```

`setup` fetches TashRouter; the service itself writes nothing there. In the unit's
`ExecStart` line, put your network device in place of `eth0`, and your networks and
zones (a name with spaces: `"--ether-zone=My Zone"`). It runs as root, for the
macvtap device, with no other of root's privileges.

`journalctl -u appletalk-router -f` shows its log. For a newer version, stop the
service, unpack that one over it, run `setup` again and start it.

#### In a TashRouter script of your own

With a TashRouter script of your own, put `tools/router` on `PYTHONPATH`, and in
place of its `LtoudpPort(...)`:

```python
from directport import DirectPort
DirectPort(seed_network=1, seed_zone_name=b'LToUDP Network')
```

### If AppleTalk is slow

- Set a faster **Modem rate** on the Line tab, with this release's Zimodem in the
  module ([Faster than 921600](../terminal/wifi-modem.md#faster-than-921600)).
- Use [our router](#the-router). With another one, run `tools/ltoudp.py relay`
  (Python 3; in the source) on its computer, which at least sends the network's
  packets to the modem without multicasts. The Zimodem must be this release's.
- The router's `--watch`, or for another router `tools/ltoudp.py watch` on its
  computer, shows every 5 seconds what goes over the network,
  how long file servers' answers take, and how many requests were made again,
  after how long. `lacking #6 x3 #7 x5` then says which of an answer's up to
  eight packets had not reached the Mac: each costs it a second or more.
- `AppleTalk 12 bad` on the status line, in place of `AppleTalk on`: so many
  frames came damaged from the modem. Set a slower **Modem rate**.

`tools/ltoudp.py` takes `--interface` and the computer's address on that network,
if it has more than one.

A server that the Chooser lists but cannot connect to may still have the address
it had before the router: atalkd's `atalkd.conf` then has one like `65280.10`,
outside the router's networks. Restart netatalk while the router runs, or, if you
cannot, give the router's EtherTalk that network (`--ether-net 65280`). Apple keeps those numbers for networks without a router,
so other Macs may not like it.
