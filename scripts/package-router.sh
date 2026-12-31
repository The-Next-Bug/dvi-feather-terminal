#!/usr/bin/env bash
# The AppleTalk router (tools/router) on its own, for the computer that runs it:
# DIST_DIR/appletalk-router-<git describe>.tar.gz, with an example systemd unit.
# TashRouter is not in it (GPL-3.0): its run.sh fetches it.
#   DIST_DIR   where it is written (default: dist)
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
DIST_DIR="${DIST_DIR:-dist}"
name="appletalk-router-$(git describe --tags --always --dirty)"
stage="$(mktemp -d)"
trap 'rm -rf "$stage"' EXIT
dir="$stage/appletalk-router" # no version: the unit names it
mkdir -p "$dir" "$DIST_DIR"
install -m 755 tools/router/run.sh "$dir/"
install -m 644 tools/router/{router.py,directport.py,appletalk-router.service,README.txt} tools/ltoudp.py LICENSE "$dir/"
# Root's when root unpacks it: a service runs it as root.
tar -C "$stage" --owner=0 --group=0 --numeric-owner --sort=name --mode=u=rwX,go=rX \
  -czf "$DIST_DIR/$name.tar.gz" appletalk-router
echo "$DIST_DIR/$name.tar.gz"
