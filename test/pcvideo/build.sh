#!/bin/sh
# letni-pc's video tests (bd adn.18): build.sh OUT makes OUT/VIDTEST.IMG, a
# 1 MB hard disk image that boots into them (video.c says what they are).
# The host's gcc and ld (as SeaBIOS's build), and nasm.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
nasm -f bin -o "$out/boot.bin" "$here/boot.asm"
nasm -f elf32 -o "$out/entry.o" "$here/entry.asm"
gcc -m16 -march=i386 -Os -ffreestanding -fno-pic -fno-pie -fno-builtin -fno-tree-loop-distribute-patterns \
	-fno-asynchronous-unwind-tables -fno-stack-protector -Wall -Wextra -Werror -c -o "$out/video.o" "$here/video.c"
ld -m elf_i386 --no-warn-rwx-segments -T "$here/../pcbench/link.ld" --defsym=BASE=0 -o "$out/video.elf" \
	"$out/entry.o" "$out/video.o"
objcopy -O binary "$out/video.elf" "$out/video.bin"
size=$(wc -c < "$out/video.bin")
if [ "$size" -gt 32768 ]; then
	echo "video.bin: $size bytes, more than its 32 KB" >&2
	exit 1
fi
img="$out/VIDTEST.IMG"
dd if=/dev/zero of="$img" bs=1024 count=1024 status=none
dd if="$out/boot.bin" of="$img" conv=notrunc status=none
dd if="$out/video.bin" of="$img" bs=512 seek=1 conv=notrunc status=none
