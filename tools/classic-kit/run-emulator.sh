#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# run.sh SYSTEMLESS: runs archives 1 to 3 of kit @REV@ in the Systemless emulator, without network
# access, and judges the logs. It needs bubblewrap, and no Apple software. Functional evidence
# only: its clock counts instructions, so no time in these logs says anything about a Mac.
set -eu
app=$(realpath "$1"); kit=$(realpath "$(dirname "$0")/.."); out=$(mktemp -d); bad=0
trap 'rm -rf "$out"' EXIT
for run in 1-smoke 2-held 3-names; do
  n=${run%%-*}; mkdir -p "$out/$n/home"
  bwrap --ro-bind /usr /usr --symlink usr/lib64 /lib64 --symlink usr/lib /lib \
    --symlink usr/bin /bin --ro-bind /etc/fonts /etc/fonts --proc /proc --dev /dev --tmpfs /tmp \
    --ro-bind "$app" /app --ro-bind "$kit/send-to-mac" /in --bind "$out/$n" /out \
    --setenv HOME /out/home --chdir /out --unshare-all --die-with-parent \
    timeout 580 /app --headless --max-ticks 60000 --screen-size 1024x768 \
    "/in/PE-@REV@-$run.sit" >"$out/$n/console.txt" 2>&1 || true
  # Systemless saves a file as a directory that holds its forks.
  log=$(find "$out/$n/home" -path '*PoodleEarth-timing.jsonl/data.fork')
  if [ -z "$log" ]; then echo "run $n replay: no log (emulator)"; bad=1; continue; fi
  cp "$log" "$kit/emulator/$n-emulator.jsonl"
  if python3 "$kit/host/classic_timing_report.py" "$kit/emulator/$n-emulator.jsonl" \
    --revision @REV@ --trace "$kit/src/$run.txt" --last >"$kit/emulator/$n-emulator-report.md"
  then echo "run $n replay: complete (emulator)"
  else echo "run $n replay: INCONCLUSIVE (emulator)"; bad=1; fi
done
exit $bad
