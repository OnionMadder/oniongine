// GENERATED COPY of engine/patterns.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "patterns.h"

namespace oniongine {

// {note, accent, slide, rest}
#define S(n, a, s, r) {n, a != 0, s != 0, r != 0}

static const Line kFactory[kNumFactoryLines] = {
    {"squelch", 45, 16,
     {S(0,1,0,0), S(0,0,0,0), S(12,0,1,0), S(0,0,0,0), S(3,1,0,0), S(0,0,0,1), S(0,0,1,0), S(7,0,0,0),
      S(0,0,0,0), S(10,1,1,0), S(12,0,0,0), S(0,0,0,1), S(5,0,0,0), S(3,1,0,0), S(15,0,1,0), S(12,0,0,0)}},
    {"rubber", 43, 16,
     {S(0,0,0,0), S(0,0,0,1), S(0,1,0,0), S(12,0,1,0), S(0,0,0,0), S(0,0,0,1), S(7,1,0,0), S(0,0,0,0),
      S(0,0,0,0), S(3,0,1,0), S(5,0,1,0), S(0,0,0,1), S(0,1,0,0), S(0,0,0,0), S(10,0,0,0), S(12,0,1,0)}},
    {"scream", 45, 16,
     {S(0,1,0,0), S(12,0,1,0), S(0,0,0,0), S(0,1,0,0), S(15,0,1,0), S(12,0,0,0), S(0,0,0,0), S(3,1,0,0),
      S(0,0,0,0), S(12,1,1,0), S(10,0,1,0), S(7,0,0,0), S(0,1,0,0), S(0,0,0,1), S(19,0,1,0), S(12,1,0,0)}},
    {"slow", 40, 16,
     {S(0,0,0,0), S(0,0,1,0), S(12,0,1,0), S(12,0,0,1), S(0,1,0,0), S(0,0,0,1), S(7,0,1,0), S(5,0,1,0),
      S(3,0,0,0), S(0,0,0,1), S(0,0,0,1), S(0,1,0,0), S(10,0,1,0), S(12,0,1,0), S(0,0,1,0), S(0,0,0,1)}},
    {"rumble", 33, 16,
     {S(0,1,0,0), S(0,0,0,0), S(0,0,0,0), S(12,0,0,0), S(0,1,0,0), S(0,0,0,0), S(3,0,1,0), S(0,0,0,0),
      S(0,1,0,0), S(0,0,0,0), S(7,0,0,0), S(0,0,0,0), S(0,1,0,0), S(10,0,1,0), S(12,0,1,0), S(0,0,0,0)}},
};

#undef S

const Line& factory_line(int index) {
  if (index < 0) index = 0;
  if (index >= kNumFactoryLines) index = kNumFactoryLines - 1;
  return kFactory[index];
}

void RandomLine(uint32_t seed, Step* out, int length) {
  // A small xorshift generator: the same on every platform, no library call.
  uint32_t x = seed ? seed : 0x9e3779b9u;
  auto next = [&x]() {
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return x;
  };
  static const int8_t kNotes[] = {0, 0, 0, 3, 5, 7, 10, 12, 12, 15, 17, 19};
  for (int i = 0; i < length; ++i) {
    Step s;
    s.note = kNotes[next() % sizeof(kNotes)];
    s.accent = next() % 100 < 28;
    s.slide = i > 0 && next() % 100 < 22;
    s.rest = i > 0 && next() % 100 < 14;
    out[i] = s;
  }
}

}  // namespace oniongine
