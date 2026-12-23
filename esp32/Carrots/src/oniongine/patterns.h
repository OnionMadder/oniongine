// GENERATED COPY of engine/patterns.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine pattern lines: the built-in set, and random lines made from a
// seed. A random line is stored as its seed alone, because the same seed
// gives the same line on every platform.
#pragma once
#include <stdint.h>
#include "sequencer.h"

namespace oniongine {

struct Line {
  const char* name;
  int8_t root;     // MIDI note the line was written in
  int8_t length;
  Step steps[16];
};

// The built-in lines: PICKLE's five presets (messopedals.com/virtual/pickle/),
// in the same order. Their steps must stay equal to PICKLE's app.js.
constexpr int kNumFactoryLines = 5;
const Line& factory_line(int index);

// Writes a random line of `length` steps from `seed` into out.
// Minor pentatonic over two octaves, root-heavy the way acid lines are.
void RandomLine(uint32_t seed, Step* out, int length);

}  // namespace oniongine
