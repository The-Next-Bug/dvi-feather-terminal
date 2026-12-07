#!/usr/bin/env bash
# The PL/M-80 toolchain for DRI's PL/M programs (bd y6u.6): Mark Ogden's
# C ports of Intel's ISIS-II tools (lib/c-ports: plm80c = PL/M-80 V4.0,
# asm80 = ASM80 V4.1, link, locate, objhex, lib), built here with the host
# C compiler (CC, default cc), and PL/M-80's run-time library plm80.lib,
# assembled and put together with them from Ogden's reconstructed source
# (lib/intel80tools/plm80.lib_all.src).
#
#   build.sh OUTDIR
#
# Writes OUTDIR/{plm80c,asm80,link,locate,objhex,lib} and OUTDIR/plm80.lib
# (its modules' sources and objects in OUTDIR/plm80lib). Each tool's
# objects are the ones c-ports' own Linux Makefile lists, compiled from
# the submodule's sources straight into OUTDIR: c-ports' make would write
# _version.h and Install/ into the submodule. Run by
# src/disks/diskimg.cmake.
#
# Usage notes for the tools (lib/intel80tools/UPSTREAM.md has more):
# :Fn: in a name is the environment's ISIS_Fn (unset: nothing); asm80
# needs ISISNAME for DRI's sources (only 6 characters of a name count, as
# in Intel's ASM80: PUTF.ASM's ccpflg1 is ccpflg); locate needs an
# explicit TO (it crashes making the default name).
set -euo pipefail

out="$1"
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
root="$here/../../../.."
cports="$root/lib/c-ports"
libsrc="$root/lib/intel80tools/plm80.lib_all.src"
mkdir -p "$out"

[[ -f "$cports/plm80c/main.c" ]] ||
  { echo "lib/c-ports is missing: git submodule update --init lib/c-ports" >&2; exit 1; }

# A tool's objects from Linux/<tool>/Makefile: OBJS (APPOBJS spelled out),
# each from the tool's own directory or shared/, plus the version stamp
# (shared/_appinfo.c) and the utility library, an archive as c-ports
# links it (a tool's own Exit, in os.c, takes the place of utility's).
objects() {
  sed -e ':a' -e '/\\$/N; s/\\\n/ /; ta' "$cports/Linux/$1/Makefile" |
    awk -F= '/^(APP)?OBJS[ \t]*=/ { gsub(/\$\(APPOBJS\)/, apps, $2); if ($1 ~ /APP/) apps = $2; else print $2 }'
}
build_tool() { # tool
  local tool=$1 sources=() o c
  for o in $(objects "$tool"); do
    c="${o%.o}.c"
    if [[ -f "$cports/$tool/$c" ]]; then
      sources+=("$cports/$tool/$c")
    elif [[ -f "$cports/shared/$c" ]]; then
      sources+=("$cports/shared/$c")
    else
      echo "plm80/build.sh: $tool: no source for $o" >&2; exit 1
    fi
  done
  (( ${#sources[@]} )) || { echo "plm80/build.sh: $tool: no objects in its Makefile" >&2; exit 1; }
  "${CC:-cc}" -O2 -w -fno-common -I"$cports/$tool" -I"$cports/shared" -I"$cports/utility" \
    -o "$out/$tool" "${sources[@]}" "$cports/shared/_appinfo.c" "$out/utility.a"
}
build_utility() {
  local obj="$out/utility" c
  rm -rf "$obj" "$out/utility.a"
  mkdir -p "$obj"
  for c in "$cports"/utility/*.c; do
    "${CC:-cc}" -O2 -w -fno-common -I"$cports/utility" -I"$cports/shared" -c -o "$obj/$(basename "${c%.c}").o" "$c"
  done
  "${AR:-ar}" rcs "$out/utility.a" "$obj"/*.o
}

build_utility
pids=()
for tool in plm80c asm80 link locate objhex lib; do
  build_tool "$tool" &
  pids+=($!)
done
for pid in "${pids[@]}"; do
  wait "$pid" || { echo "plm80/build.sh: building c-ports' tools failed" >&2; exit 1; }
done

# plm80.lib: the packed source is one file, each module after a form feed
# and its name on a line of its own (Ogden's unpack format), in order.
work="$out/plm80lib"
rm -rf "$work"
mkdir -p "$work"
"${PYTHON:-python3}" - "$libsrc" "$work" <<'EOF'
import os, sys
src, work = sys.argv[1], sys.argv[2]
with open(src, "rb") as f:
    parts = f.read().split(b"\x0c")[1:]
names = []
for part in parts:
    name, _, body = part.partition(b"\n")
    name = name.strip().decode()
    if not name.endswith(".asm") or "/" in name:
        sys.exit(f"plm80/build.sh: unexpected module name {name!r} in {src}")
    with open(os.path.join(work, name), "wb") as f:
        f.write(body)
    names.append(name)
with open(os.path.join(work, "modules"), "w") as f:
    f.write("\n".join(names) + "\n")
EOF
objs=()
while read -r asm; do
  (cd "$work" && "$out/asm80" "$asm" > "$work/asm80.log" 2>&1) ||
    { cat "$work/asm80.log" >&2; exit 1; }
  grep -q "ASSEMBLY COMPLETE, *NO ERRORS" "$work/asm80.log" ||
    { cat "$work/asm80.log" >&2; echo "plm80/build.sh: $asm did not assemble" >&2; exit 1; }
  objs+=("${asm%.asm}.obj")
done < "$work/modules"
# In the packed file's order, which is intel80tools' makefile's.
rm -f "$out/plm80.lib"
(cd "$work" && "$out/lib" i "${objs[@]}" to plm80.lib > "$work/lib.log" 2>&1) ||
  { cat "$work/lib.log" >&2; exit 1; }
mv "$work/plm80.lib" "$out/plm80.lib"
