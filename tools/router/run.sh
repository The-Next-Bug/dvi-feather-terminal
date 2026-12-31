#!/usr/bin/env bash
# An AppleTalk router for our WiFi modems, without multicast (bd 4ps): TashRouter
# (lampmerchant, GPL-3.0; not part of this project) with our port for them. The
# first start fetches it, at the version tried with ours, into tashrouter-src/
# beside this file. Linux, Python 3.8 or later, git.
#
#   run.sh setup                        fetches it, no more
#   sudo run.sh --ethertalk eth0        between the modems and the EtherTalk there
#   run.sh --help                       networks, zones, what goes over the network
#
# --ethertalk DEVICE needs root: it makes a macvtap device (macvtap0) on it if
# there is none, which stays until the computer restarts.
set -euo pipefail
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
src="$here/tashrouter-src"
url=https://github.com/lampmerchant/tashrouter.git
version=09e20d2725495e6b22b31d20cb40657e1e7348cc # 2026-07-25

fetch() {
  local part="$src.part"
  [[ "$(cat "$src/.version" 2>/dev/null)" == "$version" ]] && return
  if [[ -e "$src" ]]; then
    echo "$src is another version; move it away to have it fetched again" >&2
    return
  fi
  echo "fetching TashRouter ${version:0:7}"
  rm -rf "$part"
  GIT_TERMINAL_PROMPT=0 git clone -q "$url" "$part"
  git -C "$part" -c advice.detachedHead=false checkout -q "$version"
  echo "$version" > "$part/.version"
  # Whose this folder is, when sudo runs this: the user's in the source tree,
  # root's where it is installed for the service.
  [[ "$(id -u)" != 0 ]] || chown -R --reference="$here" "$part"
  mv "$part" "$src"
}

fetch
[[ "${1:-}" != setup ]] || exit 0

args=()
while (($#)); do
  if [[ "$1" != --ethertalk ]]; then
    args+=("$1")
    shift
    continue
  fi
  device="${2:?--ethertalk needs a network device}"
  shift 2
  [[ -e "/sys/class/net/$device" ]] || { echo "error: there is no network device $device" >&2; exit 1; }
  [[ "$(id -u)" == 0 ]] || { echo "error: --ethertalk needs root: sudo $0 ..." >&2; exit 1; }
  if [[ ! -e /sys/class/net/macvtap0 ]]; then
    ip link add link "$device" name macvtap0 type macvtap
    echo "made macvtap0 on $device"
  elif [[ ! -e "/sys/class/net/macvtap0/lower_$device" ]]; then
    echo "error: macvtap0 is there, on another device than $device; give --macvtap NAME instead" >&2
    exit 1
  fi
  ip link set dev macvtap0 promisc on # else it gets no broadcasts
  ip link set dev macvtap0 up
  args+=(--macvtap macvtap0)
done
exec python3 "$here/router.py" ${args[@]+"${args[@]}"}
