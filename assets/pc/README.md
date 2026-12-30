# letni-pc's disk

| File | Used for | Source | License |
|---|---|---|---|
| `FD14-LiteUSB.zip` | `FREEDOS.IMG`, the disk C: starts with (`scripts/pc-card.sh` takes `FD14LITE.img` out of it); the tests' small boot disk (`test/freedos/mkboot.py` takes its `KERNEL.SYS`, with no wait for F5 and F8, and `COMMAND.COM`) | FreeDOS 1.4, "LiteUSB", unchanged: <https://download.freedos.org/1.4/FD14-LiteUSB.zip>, SHA-256 `857dcd2ebf9d3d094320154db5fb5b830acba6fb98f981a95a0ca7ab3350338b` | GPL-2.0 for the kernel and FreeCOM; each package's own license (open-source licenses, mostly GPL), listed with the packages |
| `edit07d.zip` | EDIT on the built-in disk DOSTEST (`test/dostests`) | FreeDOS Edit 0.7d, unchanged, program and source: <https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/dos/edit/0.7/edit07d.zip>, SHA-256 `4eb00520a0c8708d8e2256fb87687d2db61d9294e8fc26effe844e3d42457b5a` | GPL-2.0 (`doc/edit/copying` in it) |

The zip is FreeDOS's release as published, kept here so that a card can
be made without the network. Its programs' source code is on FreeDOS's
site (<https://www.freedos.org/download/>) and in the release's other
media (the LiveCD and the FullUSB image carry the packages' sources).

The image is not in the firmware: it is too large for a UF2. Its kernel,
shell, FORMAT and SYS are, on the built-in disk DOSTEST (`test/dostests`);
letni-pc's release ZIP has their packages with the source
(`test/freedos/packages.py`). EDIT is not the image's 0.9b: that package lacks
the source of the DFlat+ library linked into it, which the GPL asks for.
