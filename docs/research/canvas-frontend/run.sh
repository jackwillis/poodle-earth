#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# run.sh BUILD OUT: replays two traces natively and as WebAssembly under Node, and compares them.
# BUILD is a finished host build (for the embedded data). Needs podman and the emscripten/emsdk image.
set -eu
here=$(realpath "$(dirname "$0")"); root=$(realpath "$here/../../.."); build=$(realpath "$1")
mkdir -p "$2"; out=$(realpath "$2"); image=${EMSDK_IMAGE:-docker.io/emscripten/emsdk:latest}
core=$(sed -n '/add_library(globe_core/,/refine_runner.cpp)/p' "$root/CMakeLists.txt" |
  grep -o 'src/[a-z0-9_/]*\.cpp')
mkdir -p "$out/data"
cp "$build"/embedded_atlas.cpp "$build"/embedded_elevation.cpp "$build"/embedded_countries.cpp \
  "$build"/embedded_landclasses.cpp "$out/data/"
flags="-std=c++20 -O2 -fno-exceptions -fno-rtti -Iinclude -Isrc/platform/common"
files="docs/research/canvas-frontend/replay.cpp $(echo $core) src/platform/common/elevation_packs.cpp
  src/platform/common/pixel_format.cpp"
cd "$root"
${CXX:-c++} $flags $files "$out"/data/*.cpp -o "$out/native"
podman run --rm --network none -v "$root":/src:ro -v "$out":/out:Z -w /src \
  --security-opt label=disable "$image" sh -ec "em++ $flags $(echo $files) /out/data/*.cpp \
  -sALLOW_MEMORY_GROWTH=1 -sNODERAWFS=1 -sENVIRONMENT=node -o /out/wasm.js
  node /out/wasm.js tests/data/trace1.txt >/out/wasm-1.txt
  node /out/wasm.js docs/research/canvas-frontend/session.txt >/out/wasm-2.txt"
"$out/native" tests/data/trace1.txt >"$out/native-1.txt"
"$out/native" docs/research/canvas-frontend/session.txt >"$out/native-2.txt"
python3 - "$out" <<'P'
import sys
bad = 0
for n in "12":
    a, b = (open(f"{sys.argv[1]}/{k}-{n}.txt").read().split("\n") for k in ("native", "wasm"))
    assert len(a) == len(b) > 10, "a run stopped early"
    worst = 0.0
    for x, y in zip(a, b):
        x, y = x.split(), y.split()
        for i, (p, q) in enumerate(zip(x, y)):
            if p == q:
                continue
            if x[i - 1] in ("fx", "fy", "r"):  # the camera, a double
                worst = max(worst, abs(float(p) - float(q)))
            else:
                bad += 1
                print("differs:", " ".join(x), "|", " ".join(y))
    print(f"trace {n}: {len(a) - 1} states; largest camera difference {worst:.2g}")
sys.exit(bad != 0 or worst > 1e-12)
P
