# Sourced by the CP/M build scripts one folder down (cpm22, cpm3, mpm,
# f83, plm80/build.sh): the repository's root, the Python to run (PYTHON,
# as diskimg.cmake passes it), and diskimg_gen.py's disk image commands.
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
python="${PYTHON:-python3}"
edit() { "$python" "$root/src/disks/diskimg_gen.py" --edit "$@"; }   # image, then its commands
blank() { "$python" "$root/src/disks/diskimg_gen.py" --blank FD "$1"; } # an empty 8" floppy image
