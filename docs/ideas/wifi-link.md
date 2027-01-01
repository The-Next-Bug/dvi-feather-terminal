# Idea: one link to the WiFi module for several ports

Status: an idea, deferred (user, 2027-01-01, bd adk); researched, nothing built.
Older notes: [esp-at-modem.md](esp-at-modem.md) (ESP-AT in Zimodem's place),
[second-modem.md](second-modem.md) (a second module for printing). Plan for the Mac
alone, set aside for this: bd isx.22.

## The problem

The module has one serial line, and Zimodem does one thing on it at a time: one
`currMode`, or one connection's stream. Every machine wants more:

| Machine | Wants at once | Today |
|---|---|---|
| Terminal | a session; state of the WiFi | one session; state from the start-up only |
| CP/M, MP/M | TTY2 (a caller or AUX:) and the printer | one or the other (Use) |
| TRS-80 | RS-232 and the printer | both, in turns: `lineshare.c` takes the modem out of a connection with `+++` for a job |
| letni-pc | COM, LPT, later an NE2000 (bd d3x) | nothing on the line |
| Mac | modem port (terminal programs, MacPPP), AppleTalk (also for printing) | one or the other (Use) |

And out of band, for all: join and scan, signal strength, address, a network lost or
back, errors, version. Now that is asked once, before a machine has the line.

So there are five kinds of traffic: byte streams out (TCP, telnet, SSH), byte streams
in (a listener), print jobs, LocalTalk frames (LToUDP), and IP packets (MacPPP, NE2000).
AppleTalk and IP need packets, not sockets: that decides between the candidates.

## Candidates

| | Both modules | Several at once | AppleTalk | IP packets | Out of band state |
|---|---|---|---|---|---|
| Zimodem as it is | yes | no | yes (ours) | yes (ours) | no |
| ESP-AT | C3; the ESP8266 gets fixes only | 5 links | by UDP, multicast too | none found | mixed into the text |
| ESP-Hosted-MCU | no ESP8266 | everything: a network card | ours to do | yes | yes |
| eppp_link | ESP-IDF, so no ESP8266 | IP and up to 8 channels | ours, on a channel | yes, behind NAT | ours, on a channel |
| esp-link | ESP8266 only | some sockets | no | no | some |
| Our own | yes | yes | yes | yes | yes |

- **Zimodem, extended throughout:** some 21000 lines round one serial port, one mode
  and global state. Several ports inside it would mean rewriting its middle, and our
  fork would leave upstream for good. It stays good at what it is: a Hayes modem.
- **ESP-AT:** Apache-2.0, but its core is a closed library. Data comes as `+IPD` text
  with a length and no check; each send is a command and an answer. Up to 5000000 baud
  on the C3. Without IP packets, no MacPPP or NE2000.
- **ESP-Hosted-MCU:** Apache-2.0, hosts by SDIO, SPI or UART. The module is only a
  radio: TCP/IP, and a port of its host side, would be the RP2350's.
- **eppp_link** (Espressif's esp-protocols): the nearest to what we want. PPP or a
  tunnel plus channels over a UART; its authors measured 2 Mbit/s at 3 Mbaud with NAT.
  Not a base for us because of the ESP8266; good proof that the design works.
- **TCP/IP on the RP2350** (lwIP, the module only passing packets): one kind of traffic
  and the simplest module. But it costs every machine SRAM (the TRS-80 on the Frankless
  has some 17 KB left), and brings TLS and SSH to core 0. Not for all machines; the IP
  channel below leaves it possible for one.

## Recommendation

**A small firmware of our own on the module, with a framed link, and Zimodem kept as the
other choice.** On the Arduino cores already in `.toolchain`, one source for both
modules. Ours already, to take over from the fork (Apache-2.0): LocalTalk and its router
(`zlocaltalkmode`), IP packets (`zhostnet`), the UART's rates and flow control. Flashing
(`ZIMODEM.ZMI`, `espflash.c`) serves any firmware. Set-up would offer both.

What it costs: Hayes commands move to our side, for every machine with a serial port.
One portable, host-tested library does dialing, answering, hang-up, and for MacPPP the
PPP end. Zimodem's extras (its phonebook, FTP, IRC, CommodoreServer and so on) are not
there; who wants them runs Zimodem.

## The link, a first sketch

- **Frames:** SLIP's or COBS's delimiters; a header of channel, kind and sequence
  number; up to 1500 bytes of data; CRC-16. A damaged frame is counted and shown (the
  bad ground joint of bd fus would have been visible at once).
- **Channel 0, control:** version and abilities, join, scan, leave, static address;
  events by themselves: network up or down, address, signal strength every few seconds.
- **Other channels,** opened with a type: TCP out, TCP listener, print job (IPP),
  LocalTalk, IP packets; SSH on the C3.
- **Credits per channel:** each side says how much it can take, so a printer that
  stalls never stops AppleTalk. RTS/CTS stays underneath, for the UART only.
- **Turns:** a frame from each channel that has one; control first. At 4 Mbaud a full
  frame is about 4 ms.
- **Losses:** packet channels drop a bad frame, as a network does. Streams must not:
  sent again by sequence number.
- **Start-up:** our side asks for the version in a frame; no answer, then `AT`: that is
  Zimodem, used as today.
- The same C for framing, credits and turns on the RP2350, the modules and the host,
  where the tests run both ends against each other over a line that loses bytes.

## Open questions

1. **ESP-12F memory.** Zimodem leaves about 37 KB before WiFi and buffers. A smaller
   firmware leaves more, but TLS for printing may not fit beside AppleTalk.
2. **Who shares the module's address?** MacPPP and the NE2000 use it as their own today;
   beside TCP channels the ports must be told apart, or NAT used.
3. **SSH and TLS:** on the module, C3 only. Is that enough?
4. **Is the ESP-12F worth keeping?** C3 only would allow ESP-IDF, eppp_link, more memory.

## First prototype, if we go on

Small enough to throw away, and it answers question 1:

1. The framing library and its host tests.
2. A module firmware with control (join, signal strength), one TCP channel, LocalTalk.
3. A test program on the Frankless: a telnet session and an AppleTalk copy at once,
   with the signal strength on the screen. To beat: 69 KB/s, the ESP-12F's copy today.

Then decide. Print, IP packets, Hayes and set-up come after that.

## Other modules

The user, 2027-01-01: the ESP-12F (16 x 24 mm) is old, the XH-C3F hard to get; another
layout of the carrier is fine. An ESP32-C3 keeps the XH-C3F's build and flashing.

| Module | Size (mm) | Soldering | For us |
|---|---|---|---|
| **ESP32-C3-WROOM-02-N4** | 18 x 20 | 18 pads on the edges, 1.5 mm apart; the ground pad below may stay open | the pick: Espressif's own, every pin we use is brought out |
| ESP32-C3-MINI-1-N4X | 13.2 x 16.6 | pads below: hot air or an oven | the smallest; chip v1.1 needs ESP-IDF 4.4.7, which our core has |
| Ai-Thinker ESP-C3-12F | 16 x 24 | as the ESP-12F | nearest shape; its pads' order and straps to check; few sellers |
| ESP32-S3-MINI-1 | 15.4 x 20.5 | pads below | more memory; a port, and a flasher for the S3 |
| ESP32-C6-MINI-1 | 13.2 x 16.6 | pads below | WiFi 6; needs a newer Arduino core: a port |

- Pins on the WROOM-02: RXD 11, TXD 12, CTS IO5, RTS IO10, DCD IO3, DTR IO4, boot IO9,
  IO8 pulled up, EN; USB on IO18 and IO19, worth bringing out this time.
- Not the part numbers ending in **-A** (ESP32-C3-MINI-1-N4-A): AWS firmware with secure
  boot, and no way to flash them. MINI-1 without the X (N4, H4): not for new designs.
- The user, 2027-01-01: no modules with pads below. Of the table that leaves the
  WROOM-02 (its datasheet: soldering the ground pad "is not a must", it helps with heat)
  and the ESP-C3-12F. The ESP32-C6-WROOM-1 (18 x 25.5) says the same of its pad.
- Not Espressif's, pads on the edges, none tried: Ai-Thinker's Ai-M62-12F (BL616, WiFi 6)
  and Ai-WB2-12F (BL602), 16 x 24, open SDKs; BW16 (RTL8720DN, 5 GHz too). Each needs the
  link firmware of our own first, and another flasher: no Zimodem. Raspberry Pi's RM2
  (CYW43439, 14.5 x 16.5, $4, made until 2036 at least) is a radio only: SPI, and TCP/IP
  on the RP2350, in every machine's SRAM.
- The flash size must be 4 MB or more, as `boards/frankless.h` has it.

### A carrier for the WROOM-02

No ticket yet (user, 2027-01-01). For the layout, beside the pins above:

- J1 and J8 as the frankless-wifi carrier has them, so the same GPIOs and the XH-C3F's
  Zimodem should run unchanged (not tried).
- Under the module's ground pad covered copper, nothing exposed: it stays unsoldered.
  Ground then goes through pad 9 alone: a wide trace and several vias (a bad ground joint
  on the XH-C3F gave garbled replies, then silence: bd fus).
- IO18 and IO19 to a USB connector or test pads: the module can be tested and flashed
  without the board.
- Pull-ups on EN, IO8, IO9 and IO2 (a boot strap too); bulk capacitance at 3V3.
- No copper under the antenna, which goes at the board's edge.

## Sources

Read 2027-01-01: ESP-AT's
[README](https://github.com/espressif/esp-at) and v4.1
[TCP/IP commands](https://docs.espressif.com/projects/esp-at/en/release-v4.1.0.0/esp32c3/AT_Command_Set/TCP-IP_AT_Commands.html);
[ESP-Hosted-MCU](https://github.com/espressif/esp-hosted-mcu);
[eppp_link](https://github.com/espressif/esp-protocols/tree/master/components/eppp_link);
[esp-link](https://github.com/jeelabs/esp-link). None of them was run here. That
ESP-AT's core is closed is from esp-at-modem.md (2026-11), not checked again. Modules:
Espressif's datasheets (C3-WROOM-02 v1.7, C3-MINI-1 v2.3, S3-MINI-1, C6-MINI-1) and
[COMPATIBILITY.md](https://github.com/espressif/esp-idf/blob/master/COMPATIBILITY.md).
