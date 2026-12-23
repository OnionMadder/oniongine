#!/usr/bin/env bash
# Copyright (C) 2026 Onion Madder
# SPDX-License-Identifier: GPL-3.0-or-later
# Builds the engine for the browser, one WebAssembly file per module:
#   web/out/oniongine.wasm         the acid voice and its sequencer (PICKLE)
#   web/out/oniongine_drums.wasm   the drum kit and the drum sequencer
#   web/out/oniongine_carrots.wasm the critter choir and its sequencer (CARROTS)
# Run on Ubuntu (or WSL) with clang and the wasm32-wasi libraries: clang lld
# wasi-libc libc++-dev-wasm32 libclang-rt-dev-wasm32. Object files go to
# build/ (set OUT to move them).
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${OUT:-build}"
mkdir -p "$OUT" web/out

build() {   # build <name> <sources...>
  local name="$1"; shift
  clang++ --target=wasm32-wasi --sysroot=/usr \
    -isystem /usr/include/wasm32-wasi/c++/v1 -isystem /usr/include/wasm32-wasi \
    -O2 -fno-exceptions -fno-rtti -std=c++17 -Wall -Wextra \
    -Iengine -nostartfiles \
    -Wl,--no-entry -Wl,--strip-all -mexec-model=reactor \
    -Wl,--export=__wasm_call_ctors \
    "$@" -o "$OUT/$name.wasm"
  cp "$OUT/$name.wasm" "web/out/$name.wasm"
  ls -l "web/out/$name.wasm"
}

build oniongine engine/acid_voice.cc engine/sequencer.cc engine/patterns.cc web/oniongine_wasm.cc
build oniongine_drums engine/drum_kit.cc engine/drum_sequencer.cc engine/drum_patterns.cc web/drums_wasm.cc
build oniongine_carrots engine/critter_choir.cc engine/choir_sequencer.cc web/carrots_wasm.cc
