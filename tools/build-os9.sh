#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
set -eu
cd "$(dirname "$0")/.."
CONTAINER=${CONTAINER:-podman}
IMAGE=${RETRO68_IMAGE:-ghcr.io/autc04/retro68}
case ${1:-} in
''|--floppy) ;;
*) echo 'usage: tools/build-os9.sh [--floppy]' >&2; exit 2 ;;
esac
GLOBE_BUILD_COMMIT=$(git show -s --format=%H%x20%ct HEAD)
SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-${GLOBE_BUILD_COMMIT#* }}
export GLOBE_BUILD_COMMIT SOURCE_DATE_EPOCH
"$CONTAINER" run --rm -e GLOBE_TIMING_TITLE -e GLOBE_DRAG_LABEL_CADENCE -e GLOBE_DRAG_CITIES -e GLOBE_NAME_TURNS -e GLOBE_BUILD_COMMIT -e SOURCE_DATE_EPOCH \
  -v "$PWD":/src:Z -w /src "$IMAGE" sh -ec '
  cmake -S os9 -B build-os9-floppy -DGLOBE_TIMING_TITLE=${GLOBE_TIMING_TITLE:-OFF} -DGLOBE_DRAG_LABEL_CADENCE=${GLOBE_DRAG_LABEL_CADENCE:-4} -DGLOBE_DRAG_CITIES=${GLOBE_DRAG_CITIES:-0} -DGLOBE_NAME_TURNS=${GLOBE_NAME_TURNS:-0,0,0} -DCMAKE_TOOLCHAIN_FILE=/Retro68-build/toolchain/powerpc-apple-macos/cmake/retroppc.toolchain.cmake
  cmake --build build-os9-floppy -j2
  tools/package-floppy.sh build-os9-floppy'
# The owner approved the trace replay for test and timing builds only (#381): refuse a release build
# that holds it, and a timing build that does not (which would mean this check looks for nothing).
# The second name is a key of the log's drag record (#346).
replay=
for name in PoodleEarth-trace name_frames; do
  if grep -q "$name" build-os9-floppy/PoodleEarth.bin; then found=yes; else found=no; fi
  case $replay in ''|"$found") replay=$found ;; *) replay=partly ;; esac
done
case ${GLOBE_TIMING_TITLE:-OFF} in
ON|on|1|TRUE|true|YES|yes) expected=yes ;;
*) expected=no ;;
esac
if [ "$replay" != "$expected" ]; then
  echo "build-os9.sh: trace replay and drag log in the application: $replay, expected $expected" >&2
  exit 1
fi
# Record which source and toolchain made this build, so packaging can refuse a stale or dirty one.
{
  echo "revision=${GLOBE_BUILD_COMMIT%% *}"
  if [ -z "$(git status --porcelain --untracked-files=no)" ]; then echo "tree=clean"; else echo "tree=dirty"; fi
  digest=$("$CONTAINER" image inspect --format '{{index .RepoDigests 0}}' "$IMAGE" 2>/dev/null || true)
  echo "retro68_image=${digest:-$IMAGE}"
} > build-os9-floppy/build-info.txt
