# USB keyboards and hubs

Every firmware takes its keys from a USB keyboard; what they do is each
firmware's own: [the terminal's keys](../terminal/keyboard.md), the
[Z80 CP/M machine's](../cpm/overview.md#keys), the
[TRS-80's keyboard](../trs80/keyboard.md), [letni-pc](../pc/overview.md#set-up-and-resets),
where nearly every key is the PC's, and the
[Macintosh](../mac/overview.md#the-keyboard-and-mouse).

Sources: `src/usb/usbkbd.c` (the USB host), `src/input/` (key events).

## Connecting one

The board is the USB host. Plug a USB keyboard into its USB port: on the
Pico 2 and the Feathers through an OTG adapter or cable, on the Frankless
into its hub (with the USB switch on the hub). Hubs work too, and
keyboards with one built in: up to three hubs in all (the Frankless's own
counts), so on the Frankless one more hub with a hub keyboard behind it.
Two hubs have been tried; a third is experimental (not yet tried on
hardware).
A fourth hub is refused: after about 20 s its port is turned off, and
devices plugged in meanwhile are set up then.

On the Pico 2 and the Feathers the port is no longer the board's power
input, and the board does not switch 5 V onto the connector by itself, so
the keyboard needs 5 V from elsewhere. Either:

- **A powered USB OTG adapter** (an OTG adapter or hub with its own power
  input): its supply powers the keyboard, and the board too, through its
  USB port. Nothing to wire.
- **5 V fed into the board**: on the Pico 2 into **VBUS** (pin 40), on a
  Feather into its **USB** pin; both are the USB connector's 5 V, so the
  keyboard gets it through a plain OTG adapter.

Never connect a PC or a charger to the USB port while 5 V is fed in either
way: both would drive VBUS. To flash, disconnect the 5 V supply (or the
powered adapter) and the keyboard first, then use the port as usual (see
[Flashing](../start/flashing.md)).

USB sticks can share the port through the hub, for
[moving files](../cpm/moving-files.md) and
[firmware updates](firmware-update.md).

## Keys every firmware shares

| Key | Action |
|---|---|
| **F12**, **Pause** | [set-up](setup.md), in the terminal and the TRS-80 (letni-pc and the Macintosh: **Ctrl+Alt+F12**) |
| **F11** | in the Z80 CP/M machine and the TRS-80, the reset button; in the terminal the [call window](../terminal/telnet.md#dialing-f11) |
| any key while the screen is blanked | wakes it ([Screen blanking](displays.md#screen-blanking)); the key goes no further |

Caps Lock and Num Lock light the keyboard's LEDs, and the layout is a US
keyboard's. In the Z80 CP/M machine and the terminal, a held key repeats
after 0.5 s at about 30 a second; the TRS-80 gets the keys as they are held,
and its own system repeats them. letni-pc sends them as a PC keyboard does,
and DOS has the layout; the Macintosh gets them as an Apple keyboard's, and Mac
OS has the layout and the repeats.

If no key does anything, see [Troubleshooting](troubleshooting.md#the-keyboard-does-nothing).
