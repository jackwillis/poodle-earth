#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# make-kit.sh SIT_PACK OUTPUT: the Mac OS 9 acceptance kit from this checkout's finished timing
# build (GLOBE_TIMING_TITLE=ON tools/build-os9.sh --floppy). Refuses a changed checkout and a
# stale, dirty or release build. The same inputs give the same files.
set -eu
here=$(realpath "$(dirname "$0")"); src=$(realpath "$here/../.."); pack=$(realpath "$1"); out=$2
build=$src/build-os9-floppy; app=$build/PoodleEarth-Finder.bin
full=$(git -C "$src" rev-parse HEAD); rev=$(printf %.7s "$full")
date=$(git -C "$src" show -s --format=%ct HEAD)
refuse() { echo "make-kit.sh: $1" >&2; exit 1; }
grep -qx "revision=$full" "$build/build-info.txt" || refuse "the build is not of $rev"
grep -qx tree=clean "$build/build-info.txt" || refuse "the build is of a changed tree"
[ -z "$(git -C "$src" status --porcelain --untracked-files=no)" ] ||
  refuse "the checkout is changed"
grep -q PoodleEarth-trace "$app" || refuse "not a timing build"
[ ! -e "$out" ] || refuse "$out exists"
mkdir -p "$out/host" "$out/src" "$out/send-to-mac" "$out/returned" "$out/emulator"
out=$(realpath "$out")
fill() { sed "s/@FULL@/$full/g; s/@REV@/$rev/g" "$here/$1" >"$out/$2"; }
cp "$here"/read-me-?.txt "$out/src/"
cp "$src/tests/classic-replay/smoke.txt" "$out/src/1-smoke.txt"
cp "$src/tests/classic-replay/held_drag.txt" "$out/src/2-held.txt"
cp "$src/tests/classic-replay/names_cost.txt" "$out/src/3-names.txt"
cp "$src/tools/classic_names_cost.py" "$src/tools/classic_timing_report.py" \
  "$build/build-info.txt" "$out/host/"
cp "$app" "$out/host/PoodleEarth-$rev-timing.bin"
cp "$here/answers.txt" "$out/returned/ANSWERS.txt"
fill instructions.md README.md
fill check-returned.sh check-returned.sh
fill run-emulator.sh emulator/run.sh
chmod +x "$out/check-returned.sh" "$out/emulator/run.sh"
for run in 1-smoke 2-held 3-names 4-cover; do
  trace=$out/src/$run.txt # run 4 is done by hand and has no trace
  if [ -f "$trace" ]; then set -- --text "PoodleEarth-trace.txt=$trace"; else set --; fi
  "$pack" -m 13 --date "$date" -o "$out/send-to-mac/PE-$rev-$run.sit" --mac "Poodle Earth=$app" \
    "$@" --text "Read me first=$out/src/read-me-${run%%-*}.txt"
done
(cd "$out" &&
  find . -type f ! -name SHA256SUMS -exec sha256sum {} + | LC_ALL=C sort -k 2 >SHA256SUMS)
echo "$out"
