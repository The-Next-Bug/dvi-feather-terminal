# letni-pc's disk

| File | Used for | Source | License |
|---|---|---|---|
| `FD14-LiteUSB.zip` | `FREEDOS.IMG`, the disk C: starts with (`scripts/pc-card.sh` takes `FD14LITE.img` out of it); the tests' small boot disk (`test/freedos/mkboot.py` takes its `KERNEL.SYS`, with no wait for F5 and F8, and `COMMAND.COM`) | FreeDOS 1.4, "LiteUSB", unchanged: <https://download.freedos.org/1.4/FD14-LiteUSB.zip>, SHA-256 `857dcd2ebf9d3d094320154db5fb5b830acba6fb98f981a95a0ca7ab3350338b` | GPL-2.0 for the kernel and FreeCOM; each package's own license (open-source licenses, mostly GPL), listed with the packages |

The zip is FreeDOS's release as published, kept here so that a card can
be made without the network. Its programs' source code is on FreeDOS's
site (<https://www.freedos.org/download/>) and in the release's other
media (the LiveCD and the FullUSB image carry the packages' sources).

The image is not in the firmware: it is too large for a UF2. Its kernel and
shell are, on the built-in disk DOSTEST (`test/dostests`); letni-pc's release
ZIP has their packages with the source (`test/freedos/packages.py`).
