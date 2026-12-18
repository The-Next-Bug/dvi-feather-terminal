# The TRS-80's keyboard

The [TRS-80](overview.md) firmware is a Model 4, whose
keyboard is not a PC's. A key on the USB keyboard types what it says on a US
keyboard: where the Model 4 has that character on another key, or under its
Shift where the PC has none, the program presses that key and lets go of the
machine's Shift, or holds it, for as long as the PC key is down. The keys the
Model 4 has and the PC has not are on keys of their own, below.

Sources: `src/trs80/trs80_keyboard.c` (the mapping), `apps/trs80/model4_keys.c`
(the keyboard page), `src/input/usbname.c` (the USB keys' names).

## The keyboard page

**F12**, then **Keyboard page** on set-up's Machine tab, shows the Model 4's
keyboard (once the machine has started). Each key lights
up while the machine's key matrix has it down, so trying a key there shows
what the machine would get. The machine stands still meanwhile and sees none
of it. **Esc** is BREAK on this page too: **F12** or **Pause** goes back to
set-up, which is as it was: its tab, and what was changed and not saved yet.

![The keyboard page, with no key down](../images/generated/trs80-keyboard.png)

Under the keyboard the page shows the last USB key with its modifiers and the
matrix's eight rows in hex, as the machine reads them (row 0 is `@` and A-G,
row 7 the Shifts, CTRL, CAPS and F1-F3, as in the Model 4 Technical Reference
Manual's figure 2-17). The keypad's digits are the same keys as the top row's,
and its ENTER the same as the main one, so they light up together.

The layout is the Model 4's, with its arrows in one cluster, plus `[ {` and
`] }` beside CTRL and CAPS as on replacement keyboards. Tandy's keyboard has
no such keys, but the matrix has places for them in row 3, and LS-DOS reads
them. It reads `\`, `^` and `_` there too, which are on no keycap: the page
shows them on a line of their own.

Here **Alt** and **=** are down, CLEAR and the machine's Shift with minus,
which is how TED is left (CLEAR+=):

![The keyboard page with Alt and = down](../images/generated/trs80-keyboard-clear.png)

## The keys

| PC | TRS-80 |
|---|---|
| Letters, digits, Space, Enter | the same keys; Caps Lock is CAPS, so the letters' case is the machine's |
| Shift | the same Shift, left or right |
| Ctrl | CTRL |
| Esc | BREAK |
| Home, Num Lock, Alt (either) | CLEAR. Alt holds it as Ctrl holds CTRL: Alt+= is CLEAR with = |
| Backspace, Tab | the left and right arrows |
| arrow keys | the arrows |
| Caps Lock, F1-F3 | CAPS, F1-F3 |
| keypad digits, `.`, Enter | the same keys, with the Shift that is held: Shift with keypad 0 is the Model III's Shift+0 (lower case on and off) |
| keypad `/ * - +` | as the characters they type |
| F11 | the reset button: the ROM starts again, the RAM stays |
| F12, Pause | [set-up](settings.md); again leaves it |
| Ctrl+Alt+Del, held 2 s | set-up too |

The characters that the Model 4 has elsewhere:

| PC | TRS-80 |
|---|---|
| `@` (Shift+2) | `@`, without Shift |
| `"` (Shift+') and `'` | Shift+2, Shift+7 |
| `&` `(` `)` | Shift+6, Shift+8, Shift+9 |
| `*` (Shift+8) | Shift+`:` |
| `:` (Shift+;) | `:`, without Shift |
| `=` and `+` | Shift+`-`, Shift+`;` |
| `` ` `` | Shift+`@` |
| `[` `\` `]` `^` `_` | row 3's places 3 to 7, which have no key; `{`, `}`, `~` and the vertical bar the same with Shift |

## Combinations the systems use

Some programs take a key with CLEAR or CTRL held, which on a PC keyboard is
Alt or Ctrl with that key. TED, LS-DOS's editor, is left with CLEAR+`=`:
**Alt+=**, the `=` without Shift, as the picture above shows. Shift+`=` types
`+`, which is Shift+`;` on the Model 4 and does not leave TED.
CTRL with a letter is the control character, as on any terminal.
