# Printing

<!-- Documents: src/printer/printjob.[ch], apps/terminal/printer_glue.c,
     src/bios-ui/w_line.c (the Line tab's printer rows),
     apps/terminal/terminal_bios.c (TTY2's uses), machine.c's ports 05h/06h and the BIOSes' LIST
     (src/machine/cpm/bios.asm, cpm3/bnkbios3.asm, mpm/bnkxios.mac). -->

The Z80 machine's printer (LST:) can print over WiFi, through a
[Zimodem](https://github.com/bozimmerman/Zimodem) on an ESP8266 module
(an ESP-12F, for example) wired to the board's serial port, TTY2. Each
print job gets a fresh connection: the modem's `AT+PRINT` sends it over
**IPP** to a network printer or a CUPS queue. Printers that only take raw
TCP (JetDirect, port 9100) can be reached through a CUPS queue.

This works only in CP/M mode, with the line's Mode on the WiFi modem and
its **Use** set to *TTY2 printer* (set-up's [Line tab](../terminal/setup.md#the-line-tab)).
Then TTY2 belongs to the printer. CP/M 3's AUX:, CP/M 2.2's
RDR: and PUN:, and MP/M's console 1 then get no input, and anything they
send is dropped. With the use *TTY2 serial port*, TTY2 is the serial port.
One modem cannot dial in to MP/M and print at the same time.

## The modem

On a board wired for one (the Frankless), set the Line tab's **Mode** to
*WiFi modem* (its **Modem** *managed*): the terminal then sets the module up
at every start, with the network from the tab's
[WiFi network](../platform/setup.md#the-wifi-network) page, and the line is
fixed at the tab's Modem rate (921600 baud unless changed), 8N1,
RTS/CTS (see [WiFi modem](../terminal/wifi-modem.md); the module and its
wiring are on the platform's [WiFi modem](../platform/wifi-modem.md)
page). Nothing needs setting on the module by hand.

A Zimodem on the serial port of another board (the Modem *bare*) works
too, set up by hand: the Line tab's line settings and the modem's must
agree, and the modem joins the WiFi once and saves it
(`ATW"ssid,password"`, then `AT&W`).

Either way the firmware sets the rest per job: it sends `ATE0Q0V1`, so
echo and quiet settings saved on the modem do not matter.

## The printer's rows

With the use *TTY2 printer*, the Line tab shows the printer's rows under it:

![Set-up's Line tab in CP/M mode, the printer chosen](../images/generated/terminal-setup-line-cpm.png)

- **IPP sends**: text uses `AT+PRINTA`, which Zimodem sends as
  `text/plain`; it fixes up CR LF and wraps lines at 80 columns. Raw uses
  `AT+PRINTR`, sent as `application/octet-stream`, for PostScript and for
  text wider than 80 columns. The printer (or CUPS) has to recognize what
  raw data is.
- **Job ends after**: how long the Z80 must send nothing before the job is
  closed and goes to the printer. WordStar's background printing pauses
  between pages, so a short time can split a document into several jobs.
- **Printer**: `host:port/path`, for example `192.168.1.10:631/ipp/print`
  (a CUPS queue: `host:631/printers/NAME`). Type it on its row; Backspace
  takes the last character off.
- **Last job**: how the last job went since power-on, once there was one.
  The [HWINFO](tools/hwinfo.md) tool shows the same as a Printer record.

They are saved by set-up's F10, and in use as set-up closes.

## Printing

Print to LST: as usual:

```
A>PIP LST:=REPORT.TXT
```

In CP/M 3, `DEVICE LST:=NULL` turns the printer off until the next cold
boot, and `DEVICE LST:=LPT` turns it back on. In MP/M II, LST: is shared
by the consoles in turn.

The status line shows `PRN` while TTY2 is the printer. It is lit while a job
is being opened, printed or ended, and reads `PRN!` after a job failed.

A job goes like this:

1. The first byte opens a job. Up to 128 bytes are kept while the modem
   answers; after that, the printer reads busy and the BIOS waits.
2. The firmware gets the modem's attention: CR, `ATE0Q0V1`, then `AT`. If
   `OK` does not come back (the modem may still be in an earlier job), it
   sends `+++` with 1.5 s of silence on each side, then `ATH`, and tries
   once more.
3. `ATS61=` the idle time, then `AT+PRINTA:` or `AT+PRINTR:` and the
   target. Zimodem answers nothing when it has connected and `ERROR` when
   it could not; the data starts 2 s after the command if no `ERROR` came,
   or at once once the WiFi modem's DCD line says it has connected (the
   managed modem).
4. The data goes straight to the modem.
5. The end, after the idle time without a byte, or after `OUT 05h,01h`
   (see [the ports](reference/ports.md#printer-05h-06h)): the firmware
   stops taking data, and Zimodem ends the job itself once it has had
   nothing for the idle time (that is what `ATS61` set), then answers
   `OK`. If no `OK` comes, the job counts as failed (`no end`), and the
   next job gets the modem back first.

A job does not end with `+++`. Zimodem times the pause around the pluses
when it reads them, not when they arrive, so after a backlog (a printer
slow to take the data) it took them as data, and they were printed.

If the modem does not answer, the printer cannot be reached, or the
connection is lost, the job fails. The rest of its bytes are dropped and
the printer stays ready, so the Z80 never hangs on it. The next job tries
again from the start.

A line that begins with `+++` after more than a second's pause would end
a job early: that is Zimodem's escape.

## WordStar

WordStar 4 prints to LST:. Its PostScript printer, `PS`, wants **IPP
sends: raw**. A plain-text printout (`ASCII`, `XTRACT`) works with text,
as long as its lines fit 80 columns. See [WordStar 4](wordstar.md#printing).
