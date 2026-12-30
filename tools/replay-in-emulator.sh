#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# replay-in-emulator.sh SYSTEMLESS SIT_PACK APPLICATION.bin TRACE LOG
#
# Replays TRACE in a Classic timing build (GLOBE_TIMING_TITLE=ON tools/build-os9.sh --floppy, then
# build-os9-floppy/PoodleEarth-Finder.bin) in the Systemless emulator and copies its log to LOG.
# No network, no Apple software; needs bubblewrap. SIT_PACK is tools/sit-pack, built.
# Functional evidence only: this is not Mac OS, and its clock counts instructions.
set -eu
[ $# = 5 ] || { sed -n '4,10s/^# \{0,1\}//p' "$0" >&2; exit 2; }
app=$(realpath "$1"); pack=$(realpath "$2"); bin=$(realpath "$3"); trace=$(realpath "$4"); log=$5
out=$(mktemp -d); trap 'rm -rf "$out"' EXIT
mkdir -p "$out/in" "$out/home"
"$pack" -m 13 --date 0 -o "$out/in/app.sit" --mac "Poodle Earth=$bin" \
  --text "PoodleEarth-trace.txt=$trace" >/dev/null
bwrap --ro-bind /usr /usr --symlink usr/lib64 /lib64 --symlink usr/lib /lib \
  --symlink usr/bin /bin --ro-bind /etc/fonts /etc/fonts --proc /proc --dev /dev --tmpfs /tmp \
  --ro-bind "$app" /app --ro-bind "$out/in" /in --bind "$out/home" /home \
  --setenv HOME /home --chdir /home --unshare-all --die-with-parent \
  timeout 580 /app --headless --max-ticks 60000 --screen-size 1024x768 /in/app.sit \
  >"$out/console.txt" 2>&1 || true
# Systemless saves a file as a directory that holds its forks.
found=$(find "$out/home" -path '*PoodleEarth-timing.jsonl/data.fork')
[ -n "$found" ] || { tail -5 "$out/console.txt" >&2; echo "no log" >&2; exit 1; }
cp "$found" "$log"
