#!/bin/sh
# letni-pc's CPU benchmark (bd adn.13): build.sh OUT makes OUT/BENCH.IMG,
# a 1 MB hard disk image that boots, runs work.c as 16-bit real-mode code
# and then as 32-bit protected-mode code, and shows each one's time in
# BIOS ticks and its checksum, and then the memory's (POST codes B1/B2,
# B3/B4 and B5/B6 around them, BF at the end, for pc_bench). The host's gcc and ld (as SeaBIOS's build),
# and nasm.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
out=$(mkdir -p "$1" && cd "$1" && pwd)
cflags="-ffreestanding -fno-pic -fno-pie -O2 -march=i386 -fno-builtin -fno-tree-loop-distribute-patterns
	-fno-asynchronous-unwind-tables -fno-stack-protector -Wall -Wextra -Werror"
nasm -f bin -o "$out/boot.bin" "$here/boot.asm"
nasm -f elf32 -o "$out/entry16.o" "$here/entry16.asm"
nasm -f elf32 -o "$out/entry32.o" "$here/entry32.asm"
# shellcheck disable=SC2086
gcc -m16 $cflags -c -o "$out/work16.o" "$here/work.c"
# shellcheck disable=SC2086
gcc -m32 $cflags -c -o "$out/work32.o" "$here/work.c"
ld -m elf_i386 --no-warn-rwx-segments -T "$here/link.ld" --defsym=BASE=0 --defsym=_start=_start16 -o "$out/part16.elf" \
	"$out/entry16.o" "$out/work16.o"
ld -m elf_i386 --no-warn-rwx-segments -T "$here/link.ld" --defsym=BASE=0x20000 --defsym=_start=_start32 -o "$out/part32.elf" \
	"$out/entry32.o" "$out/work32.o"
objcopy -O binary "$out/part16.elf" "$out/part16.bin"
objcopy -O binary "$out/part32.elf" "$out/part32.bin"
for p in part16 part32; do
	size=$(wc -c < "$out/$p.bin")
	if [ "$size" -gt 32768 ]; then
		echo "$p.bin: $size bytes, more than its 32 KB" >&2
		exit 1
	fi
done
img="$out/BENCH.IMG"
dd if=/dev/zero of="$img" bs=1024 count=1024 status=none
dd if="$out/boot.bin" of="$img" conv=notrunc status=none
dd if="$out/part16.bin" of="$img" bs=512 seek=1 conv=notrunc status=none
dd if="$out/part32.bin" of="$img" bs=512 seek=65 conv=notrunc status=none
