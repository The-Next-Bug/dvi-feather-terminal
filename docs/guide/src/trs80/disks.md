# Disks

The machine has four floppy drives, 0 to 3, and four [hard disks](#hard-disks),
4 to 7. The floppies are DMK image files in `/TRS80` on the SD card, the hard
disks `.HDV` files there, which [set-up's Storage
tab](../platform/setup.md#the-storage-tab) puts in and takes out: **F12**,
then Tab to Storage (or **B** on the start screen).

Sources: `apps/trs80/model4.c` (the drives and the built-in disks),
`src/trs80/wd1793.c` (the disk controller), `src/trs80/trs80_hard.c` and
`trs80_frehd.c` (the hard disks'), `src/trs80/dos/hd.asm` (their driver), `src/disks/` (the images),
`src/ui/w_storage.c` (the Storage tab), `tools/trs80disk.py` (images on a PC),
`tools/trs80basic.py` (BASIC programs for LS-DOS).

## The built-in disks

**The card**, **Install the built-in disks** on the Storage tab installs
them, and beside them `MISOSYS.TXT`, the [permission](../hacking/licenses.md)
they come with, and the [ROMs](roms.md).

**Built-in disks already on the card are replaced, and what was saved on
them is lost**: programs, files, high scores. Set-up asks first when there
are any; only **Y** goes on. Keep your work on [disks of your
own](#new-disks), or rename the disk before (**Disks on the card**): under
another name it stays. ROM files already there are kept.

It also writes six [drive
sets](../platform/drives.md#drive-sets), each with the Model 4's second
[ROM](roms.md), `MODEL4G2.ROM`, where
the card has none of that name yet: `LSDOS` (LS-DOS in drive 0), `LDOS` (LDOS
in drive 0), `GAMES` (LDOS in drive 0, GAMES in drive 1), `LSGAMES`
(LS-DOS in drive 0, LSGAMES in drive 1), and `LSUTIL` and `LDUTIL`, LS-DOS and
LDOS with their utilities in drive 1.

| Disk | |
|---|---|
| `LSDOS` | LS-DOS 6.3.1, the Model 4's own system, 80 columns at 4 MHz, with its BASIC. Put into drive 0 if that is empty, with `MODEL4G2.ROM` as the ROM unless you picked another |
| `LDOS` | LDOS 5.3.1, for the Model III mode |
| `GAMES` | Model I/III games from the Misosys collection, an LDOS data disk of 80 tracks and two sides ([below](#the-games)) |
| `LSGAMES` | Those of the games that run under LS-DOS, in its BASIC ([below](#games-under-ls-dos)) |
| `LSUTIL`, `LDUTIL` | Commands for LS-DOS and for LDOS that [move files](moving-files.md) to and from the SD card or a USB stick, and WORMS; data disks of 40 tracks and two sides, most of them free |

## Changing disks

**F12**, Tab to Storage: Up and Down pick a drive, Left and Right (or
Space) a disk for it, **Return** puts it in; `none` takes the disk out. The
**Set** row puts a whole set in at once (`GAMES` for the games). **Esc**
goes on where the machine was. [The Storage
tab](../platform/setup.md#the-storage-tab) has the rest: saving sets, and
renaming, deleting, write-protecting and making disks.

![LDOS in drive 0, GAMES in drive 1](../images/generated/trs80-mounted.png)

Nothing is reset: the system finds the new disk the next time it looks, as
on the real machine. To start another system, put its disk in drive 0,
leave set-up and press **F11**.

## The games

`GAMES` holds Cornsoft's Frogger, Scarfman, Bounce, Painter and Castle; Leo
Christopherson's Dancing Demon, Android Nim, Bee Wary, Snake Eggs and more;
Lance Micklus's Dog Star, Star Flite, Treasure and more, with their manuals
(`/DOC`); and Galactic Software's Ultra-Trek (`ULTREK/BAS`, its manual
`ULTRATRK/TXT`). They are Model I and III programs: they run under LDOS.

![GAMES's directory under LDOS](../images/generated/trs80-games.png)

With `LDOS` in drive 0 and `GAMES` in drive 1:

- a `/CMD` program by its name: `FROGGER`;
- a `/BAS` program from BASIC: `BASIC`, Return at its two questions, then
  `RUN "DEMON/BAS:1"`; `CMD"S"` goes back to LDOS;
- a manual: `LIST ULTRATRK/TXT:1` (BREAK, Esc, ends it).

`DIR :1` lists them, a page at a time (Return for the next).

### Games under LS-DOS

LS-DOS reads `GAMES` too, but cannot run what is on it: the `/CMD` games use
the Model III's ROM and screen, and its BASIC programs are saved in a form
LS-DOS's BASIC takes for other words (one may even hang it). `LSGAMES` has
the BASIC ones that need neither the Model III's graphics nor its memory,
converted:

| Program | |
|---|---|
| `DOGSTAR/BAS` | Dog Star, an adventure; its manual is `DOGSTAR/DOC`. Type in capitals. `SAVE MYGAME:1` and `LOAD MYGAME:1` keep a game |
| `ULTREK/BAS` | Ultra-Trek; its manual is `ULTRATRK/TXT` |
| `TREASURE/BAS` | Treasure Hunt |
| `CONCENT/BAS` | Concentrate, for two |
| `BANKO/BAS` | Banko, a number game like Black Jack. Type in capitals |
| `EZPLOT/BAS` | EZ-Plot, which draws graphs, on the printer unless told `OUTPUT *DO`; `HELP` lists its words. Type in capitals |
| `SINWAVE/BAS` | writes sample data for it, `SINWAVE/DAT` |

With the set `LSGAMES` (**Set** on the Storage tab, Return, then Esc and
**F11**): `BASIC`, then `RUN "ULTREK/BAS:1"`; BREAK (Esc) stops a program and
`SYSTEM` goes back to LS-DOS. The others, Frogger and the Dancing Demon among
them, need LDOS.

## New disks

**Disks on the card**, **New blank disk** on the Storage tab makes a blank
one: its size first (**Blank disk's format**: 40 tracks with one side or two,
or 80 tracks with two), then a name. A blank floppy disk is not formatted: put it in a
drive and format it with the system, as a new floppy: `FORMAT :1`.
LDOS and LS-DOS use all four drives: `DEVICE` lists them. (An `LSDOS` disk
installed by v0.25.0 or older has drives 2 and 3 off: install the built-in disks
again, or type `SYSTEM (DRIVE=2,ENABLE)` and the same for 3, each time it starts.)
`BACKUP :0 :1` copies a whole disk onto it.

## Hard disks

The built-in LDOS and LS-DOS disks have the driver on them and load it as they
start: a hard disk image in one of the drives 4 to 7 is there without a command.
(Disks installed before this need **Install the built-in disks** again, which
replaces them.)

1. Make one: **Disks on the card**, **Blank disk's format**: `5 MB`, `10 MB` or
   `13 MB hard disk`, then **New blank disk** and a name.
2. Put it into **Drive 4 (hard)** on the Storage tab, leave set-up, and press
   **F11**. The system says `Hard disks: drives 4 to 7`.

It is formatted already, for both systems: named `HARDDISK`, with the password
`PASSWORD` (`ATTRIB :4 (NAME="MYDISK")` changes the name). To empty one again, or for an
image that is not formatted (made by v0.26.0-rc3 or older, or by FreHD's
programs): `FORMAT :4`, a name, a password, and **Y** at both of its questions
(`Disk contains data` and `The target drive is a hard disk`).

Then it is a drive as any other: `DIR :4`, `BACKUP /CMD:0 :4` copies the
programs of drive 0 onto it, `COPY`, and so on. Both systems read and write the
same disk.

- The images are FreHD's, xtrs's and sdltrs's: copy one into `/TRS80`, and take
  yours to them. They need 32 sectors a track and at most 8 heads; a system uses
  the first 203 cylinders (13 MB) of a larger one, LDOS 202 when it formats.
- An image can be changed for another while the system runs. But the driver is
  loaded only if there was one at the start, and takes no memory otherwise: with
  the first one put in, press **F11**, or type `HD/DCT`.
- The `AUTO` command loads it (`HD/DCT`, followed by the serial port's
  [driver](serial.md)). LDOS skips that when **Return** is held at the start, or
  when you answer its `Time ?` on a board without a clock: type `HD/DCT`.
- `SYSTEM (DRIVE=2,DRIVER="HD")` puts one at another number: drives 0 and 4 are
  the first hard disk, 1 and 5 the second, and so on.
- `SYSTEM (DRIVE=4,WP)` protects one until the next start.

### Starting from a hard disk

LS-DOS 6.3.1 and LDOS 5.3.1 start from the hard disk in **Drive 4 (hard)** when
there is no floppy disk in drive 0:

1. Start the system from its floppy disk, with the hard disk made as above.
2. `BACKUP :0 :4 (SYS,INV)` copies all of it, the system's own files too.
3. On the Storage tab put `none` into **Drive 0**, leave set-up, and press **F11**.

- The hard disk is then drive 0, the floppy drive 0 is drive 4, and the other
  hard disks are 5 to 7. The floppy drives 1 to 3 keep their numbers.
- A disk in drive 0 always goes first: to start from a floppy again, put one in
  and press **F11**.
- No driver has to be loaded. LS-DOS's `AUTO` command comes along with the copy;
  LDOS's does not: for the serial port, type `AUTO SET *CL RS232T/DVR` once.
- One system on each hard disk: to change from one to the other, `FORMAT` it first.
- It works with any of the [ROMs](roms.md) that start a disk. Hold **Esc**
  (BREAK) at the start for the ROM's BASIC.
- Save the drives (**F10** in set-up) to have it so each time. A [drive
  set](../platform/drives.md#drive-sets) keeps them under a name: one with the hard
  disk and an empty drive 0 beside `LSDOS`, say, to go from one to the other.

### Images from and for FreHD and emulators

The images are ordinary `.HDV` files:

- **To the machine**: copy the file into `/TRS80` on the card (8 letters and
  digits at most before `.HDV`), put it into a hard drive on the Storage tab,
  and press **F11**. A disk made with another driver can have its directory where
  this one does not look: then copy its files on the machine it comes from.
- **From it**: copy the file off the card, with the power off or the system at
  its prompt and not writing. It needs a driver for FreHD's (or the emulator's) hard disks there.
- FreHD's mark for starting from an image is neither needed nor looked at: the
  machine looks for a system on the disk itself. For a start on a real FreHD,
  set it there.

### FreHD's own programs

The machine answers FreHD's commands (as its firmware 2.17) at the same ports, so its
programs for LDOS and LS-DOS run. They are not on the built-in disks, which have
[commands of their own](moving-files.md) for files.

| Command | What it does here |
|---|---|
| `VHDUTL (DIR)` | lists the images in `/TRS80` |
| `VHDUTL (MNT)` | shows the images in the drives: 1 is **Drive 4 (hard)**, 4 is **Drive 7 (hard)** |
| `VHDUTL (MNT,VHD="WORK.HDV",ADDR=2)` | puts one into a drive, as set-up does; with `CREATE` a new one of 13 MB, to `FORMAT` |
| `EXPORT2 NOTES/TXT:0 NOTES.TXT` | copies a file to `/XFER` on the card |
| `IMPORT2 NOTES.TXT NOTES/TXT:4` | copies one from there |

Not as on a FreHD: programs see `/TRS80`'s images and `/XFER`'s files, not the
rest of the card; there are four drives, not eight; its firmware and its
start menu are not there.

## Dates

Both systems take dates from 1980 to 2079, by Matthew Reed's patches: at the
start, in `DATE`, and in the dates of files and disks that `DIR`, `PURGE` and
`BACKUP` show and choose by. LS-DOS says `Level-1L`.

- With the board's [clock](../terminal/clock.md) running (a clock chip, or the
  time set in set-up since the power came on) both take the date and time from it
  whenever they start, and do not ask. While they run they keep their own time,
  which stands still during disk transfers: **F11** or `BOOT` sets it right.
- The disks installed by v0.25.0 or older stop at 2011 and ask again for a later
  date: install the built-in disks again. That replaces them, so copy your own
  files off first.
- Another LDOS or LS-DOS without the patches shows a file from 2012 or later 32
  or 64 years too early. Files up to 2011 are the same for all.
- `REPAIR`, for disks of other systems, sets its files' dates back to the 1980s,
  as it always did.
- LDOS's own patch `SYS0CLK5/FI1`, for a clock chip this machine does not have,
  no longer goes onto the disk.

## Other disks

The drives take DMK images, which keep everything that was on a real
floppy. Most TRS-80 disks on the net are JV1 or JV3 images, often called
`.DSK`: `tools/trs80disk.py` (in the source, Python 3) converts them on a
PC.

```bash
tools/trs80disk.py convert GAMES.DSK GAMES.DMK
tools/trs80disk.py info GAMES.DMK
```

Then copy the DMK into `/TRS80` on the card (8.3 names). With the card back
in the board, **The card**, **Look at the card again** on the Storage tab
finds it (or switch the power off to change the card). The tool also:

- makes blank DMKs: `tools/trs80disk.py blank NEW.DMK --tracks 80 --sides 2`;
- converts back, DMK to JV1 or JV3 (`--to jv3`), for other emulators,
  where those formats can keep what is on the disk;
- makes an LDOS data disk with files from the PC on it, as `GAMES` is made:

```bash
tools/trs80disk.py ldos --boot lib/misosys/ldos-531.dsk --name WORK \
    --date 12/15/91 --tracks 80 --sides 2 WORK.DMK MYPROG.BAS text:NOTES.TXT=NOTES/TXT
```

  A file's TRS-80 name is its own (`MYPROG.BAS` is `MYPROG/BAS`), or the one
  after `=`; a ZIP puts every file in it on the disk; `text:` turns a PC
  text file into the TRS-80's (CR line ends), and `basic6:` a Model III BASIC
  program into text LS-DOS's BASIC loads, if it uses nothing that BASIC
  lacks. LS-DOS reads the disk as well as LDOS.

`tools/trs80disk.py --help` has the rest.
