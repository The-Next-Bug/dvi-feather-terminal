# Keyboard

What the keys send to the host. Connecting the keyboard, hubs and its
power are on [USB keyboards and hubs](../platform/keyboard.md).

## What the keys send

The keys (US layout) send what a VT100 sends; the full tables are in
[Keys sent](keys.md). In short:

- Letters honor Caps Lock; Ctrl makes control characters; Alt sends ESC
  first (meta).
- **Return** sends CR (CR LF with New line mode, LNM, on).
- **Backspace** sends BS and Ctrl-Backspace DEL, or the other way round
  (set-up's Backspace sends, or the host's DECBKM).
- The **cursor keys** follow the cursor key mode (DECCKM): `ESC [ A` or
  `ESC O A`.
- **F1-F4** are PF1-PF4 (`ESC O P` to `ESC O S`).
- The **keypad** follows the keypad mode (DECKPAM/DECKPNM) while Num Lock
  is on, and is cursor and editing keys when it is off, as on a PC. The
  PC's keypad + is the VT100's keypad comma.
- **Home, End, Insert, Delete, Page Up/Down and F5-F10** send the
  xterm/VT220 codes (`ESC [ H`, `ESC [ 2 ~`, ...).
- Keys repeat after 0.5 s at about 30 a second. Caps Lock and Num Lock
  light the keyboard's LEDs.

Keys with a special meaning:

| Key | Action |
|---|---|
| **F12**, **Pause** | open [SET-UP](setup.md) (nothing is sent) |
| **F11** | in CP/M mode: reset the Z80 machine; in terminal mode the [call window](telnet.md#dialing-f11), to dial a host through a WiFi modem or hang up (it sends nothing) |
| any key while the screen is blanked | wakes it (not sent) |

In VT52 mode and on the ADM-3A the keys send what those terminals send
(see [Terminal types](terminal-types.md)). SET-UP
always gets the VT100's keys.

## Checking a keyboard

The [status line](status-line.md) shows `kbd` while a keyboard is
attached. Its **debug serial** choice (the Status line on set-up's Display tab) also shows
the last key sent (`key ESC [A`, `key ^C`, ...), so a keyboard can be
checked without a host.
