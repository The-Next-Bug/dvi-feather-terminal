#!/usr/bin/env python3
"""Take packages with their sources out of FreeDOS's LiteUSB zip, for the
release's dvi-source ZIP: the kernel and shell on DOSTEST.IMG are GPL-2.0.

Usage: packages.py FD14-LiteUSB.zip OUT_DIR NAME...

Writes OUT_DIR/FreeDOS-NAME.zip for each, unchanged; an error if one has no
SOURCE/NAME/SOURCES.ZIP, or if the kernel or shell in it is not the one
mkboot.py puts on the disk.
"""

import io
import os
import sys
import zipfile

import mkboot

ON_DISK = {"KERNEL": ("KERNEL.SYS", "BIN/KERNL386.SYS"), "FREECOM": ("COMMAND.COM", "BIN/COMMAND.COM")}


def main():
    if len(sys.argv) < 4:
        sys.exit(__doc__.split("\n\n")[1])
    image = mkboot.lite_image(sys.argv[1])
    for name in sys.argv[3:]:
        file = name + ".ZIP"
        data = mkboot.fat16_files(image, (file,), ("PACKAGES", "BASE"))[0][file]
        with zipfile.ZipFile(io.BytesIO(data)) as z:
            if f"SOURCE/{name}/SOURCES.ZIP" not in z.namelist():
                sys.exit(f"packages.py: no source in {file}")
            if name in ON_DISK:
                ours, theirs = ON_DISK[name]
                if mkboot.fat16_files(image, (ours,))[0][ours] != z.read(theirs):
                    sys.exit(f"packages.py: {ours} is not {file}'s")
        with open(os.path.join(sys.argv[2], f"FreeDOS-{name}.zip"), "wb") as f:
            f.write(data)


if __name__ == "__main__":
    main()
