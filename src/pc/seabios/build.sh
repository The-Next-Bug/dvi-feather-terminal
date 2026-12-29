#!/bin/sh
# SeaBIOS for letni-pc (bd adn.2): build.sh OUT, from lib/seabios (a
# submodule, LGPL-3.0) with letni-pc.config and our patches (*.patch
# here: 386-no-bswap.patch, so that it runs on a 386; mono-mode.patch,
# the VGA BIOS in mode 07h; bell-scroll.patch, its bell;
# graphics-pages.patch, its drawing in an EGA mode's other pages;
# scan-lines.patch, text modes of 200 and 350 lines;
# any-floppy.patch, any disk in a floppy drive and its change line), into OUT
# (bios.bin, 128 KB, and vgabios.bin). The submodule is left untouched:
# OUT/src is a patched copy, made again when the patches or the
# submodule's commit change. SeaBIOS's own build: the host's gcc (it
# makes 16- and 32-bit x86 code), python3, make. The same sources make the
# same bytes (with the same gcc): set-up tells by the checksum whether the
# card has the firmware's (bd adn.19), so the version is ours, below, not
# SeaBIOS's date and host name.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
upstream=$(cd "$here/../../../lib/seabios" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
cfg="$out/.config"
src="$out/src"
stamp="$out/src.stamp"
want=$( (git -C "$upstream" rev-parse HEAD 2>/dev/null || echo unknown; cat "$here"/*.patch "$here/letni-pc.config" "$here/build.sh") | cksum)
version="-letni-pc-$(echo "$want" | cut -d' ' -f1)"
if [ ! -d "$src" ] || [ "$(cat "$stamp" 2>/dev/null)" != "$want" ]; then
	rm -rf "$src"
	mkdir -p "$src"
	(cd "$upstream" && tar --exclude=.git -cf - .) | (cd "$src" && tar -xf -)
	for p in "$here"/*.patch; do
		patch -s -d "$src" -p1 < "$p"
	done
	echo 1.17.0 > "$src/.version"
	rm -f "$out/letni-pc.config" # configure again, and so build everything again
	echo "$want" > "$stamp"
fi
if ! cmp -s "$here/letni-pc.config" "$out/letni-pc.config"; then
	cp "$here/letni-pc.config" "$out/letni-pc.config"
	make -s -C "$src" OUT="$out/" KCONFIG_CONFIG="$cfg" KCONFIG_ALLCONFIG="$out/letni-pc.config" alldefconfig >/dev/null
fi
make -s -C "$src" OUT="$out/" KCONFIG_CONFIG="$cfg" PYTHON=python3 EXTRAVERSION="$version"
cp "$out/bios.bin" "$out/BIOS.BIN"
cp "$out/vgabios.bin" "$out/VGABIOS.BIN"
