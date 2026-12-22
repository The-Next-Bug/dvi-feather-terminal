#!/bin/sh
# SeaBIOS for letni-pc (bd adn.2): build.sh OUT, from lib/seabios (a
# submodule, LGPL-3.0) with letni-pc.config, into OUT (bios.bin, 128 KB,
# and vgabios.bin), the submodule left untouched. SeaBIOS's own build:
# the host's gcc (it makes 16- and 32-bit x86 code), python3, make.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
src=$(cd "$here/../../../lib/seabios" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
cfg="$out/.config"
if ! cmp -s "$here/letni-pc.config" "$out/letni-pc.config"; then
	cp "$here/letni-pc.config" "$out/letni-pc.config"
	make -s -C "$src" OUT="$out/" KCONFIG_CONFIG="$cfg" KCONFIG_ALLCONFIG="$out/letni-pc.config" alldefconfig >/dev/null
fi
make -s -C "$src" OUT="$out/" KCONFIG_CONFIG="$cfg" PYTHON=python3
cp "$out/bios.bin" "$out/BIOS.BIN"
cp "$out/vgabios.bin" "$out/VGABIOS.BIN"
