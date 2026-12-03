#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (c) 2026 Jack Willis
# Run from the repository root. The mutable corpus and crashes stay in the output directory.
set -eu
out=${1:-build-fuzz}
seconds=${2:-30}
case "$seconds" in ''|*[!0-9]*|0) echo 'seconds must be a positive integer' >&2; exit 2;; esac
mkdir -p "$out/corpus" "$out/crashes"
cp tests/fuzz/trace-corpus/* "$out/corpus/"
"${CXX:-clang++}" -std=c++20 -g -O1 -fno-exceptions -fno-rtti \
  -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined \
  -fno-omit-frame-pointer -Iinclude tests/fuzz/trace.cpp src/core/trace.cpp -o "$out/fuzz-trace"
"$out/fuzz-trace" "$out/corpus" -max_total_time="$seconds" -timeout=2 \
  -max_len=1024 -rss_limit_mb=512 -artifact_prefix="$out/crashes/" -print_final_stats=1
