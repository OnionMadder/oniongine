// GENERATED COPY of engine/drum_patterns.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drum_patterns.h"

namespace oniongine {

namespace {

// One beat as drawn: x is a hit. Rows in the Drum enum's order, then the
// accent row, two bars of 16 steps with a space between them. Bar 2 ends in
// a fill.
struct BeatDrawing {
  const char* name;
  const char* rows[NUM_DRUMS + 1];
};

const BeatDrawing kBeats[kNumFactoryBeats] = {
    {"four on the floor", {
        "x...x...x...x... x...x...x...x...",   // kick
        "................ ............x.xx",   // snare
        "....x.......x... ....x.......x...",   // clap
        "................ ................",   // rim
        "................ ................",   // tom
        "x...x...x...x... x...x...x...x...",   // closed hat
        "..x...x...x...x. ..x...x...x.....",   // open hat
        "x...x...x...x... x...x...x...x.xx",   // accent
    }},
    {"boom bap", {
        "x......x..x..... x......x..x.x...",   // kick
        "....x.......x... ....x.......x...",   // snare
        "................ ................",   // clap
        "...............x ..........x....x",   // rim
        "................ .............xx.",   // tom
        "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x...",   // closed hat
        "................ ..............x.",   // open hat
        "....x.......x... ....x.......x...",   // accent
    }},
    {"electro", {
        "x.....x...x..... x.....x...x...x.",   // kick
        "....x.......x... ....x.......x...",   // snare
        "....x.......x... ....x.......x.xx",   // clap
        "..x.....x..x.... ..x.....x..x....",   // rim
        "................ ..........x...x.",   // tom
        "xxxxxxxxxxxxxxxx xxxxxxxxxxxx....",   // closed hat
        "................ ............x...",   // open hat
        "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.xx",   // accent
    }},
    {"breakbeat", {
        "x.x.......x.x... x.x.......x.....",   // kick
        "....x..x.x..x... ....x..x.x..xxxx",   // snare
        "................ ................",   // clap
        "................ ................",   // rim
        "................ ................",   // tom
        "x.x.x.x.x.x.x.x. x.x.x.x.x.x.....",   // closed hat
        "..............x. ................",   // open hat
        "....x.......x... ....x.......x..x",   // accent
    }},
    {"half time", {
        "x.....x......... x.....x...x.....",   // kick
        "........x....... ........x.......",   // snare
        "................ ................",   // clap
        "...x.........x.. ...x.........x..",   // rim
        "................ ............xxxx",   // tom
        "x.x.x.x.x.x.x.x. x.x.x.x.x.x.....",   // closed hat
        "..............x. ................",   // open hat
        "........x....... ........x...x..x",   // accent
    }},
    {"tom roll", {
        "x.......x....... x.......x.......",   // kick
        "................ ................",   // snare
        "................ ............x...",   // clap
        "x..x..x...x..x.. x..x..x...x..x..",   // rim
        "..x..x.x..x.xxxx ..x..x.x..xxxxxx",   // tom
        "....x.......x... ....x.......x...",   // closed hat
        "................ ................",   // open hat
        "x.......x.....x. x.......x...xxxx",   // accent
    }},
    {"rim clave", {
        "x.......x....... x.......x....x..",   // kick
        "................ ................",   // snare
        "................ ..............x.",   // clap
        "x..x..x...x.x... x..x..x...x.x...",   // rim
        "................ ..........x..x..",   // tom
        "xxxxxxxxxxxxxxxx xxxxxxxxxxxxxx..",   // closed hat
        "................ ..............x.",   // open hat
        "x..x..x...x.x... x..x..x...x.x...",   // accent
    }},
    {"disco", {
        "x...x...x...x... x...x...x...x...",   // kick
        "....x.......x... ....x.......x.xx",   // snare
        "....x.......x... ....x.......x...",   // clap
        "................ ................",   // rim
        "................ ................",   // tom
        "xx.xxx.xxx.xxx.x xx.xxx.xxx.xx...",   // closed hat
        "..x...x...x...x. ..x...x...x...x.",   // open hat
        "....x.......x... ....x.......x.xx",   // accent
    }},
    {"trap", {
        "x......x..x..... x.....x...x..x..",   // kick
        "........x....... ........x.......",   // snare
        "........x....... ........x.......",   // clap
        "................ ................",   // rim
        "................ .............xxx",   // tom
        "x.x.x.x.xxxxx.x. x.x.x.x.x.x.....",   // closed hat
        "...............x ................",   // open hat
        "........x....... ........x....x.x",   // accent
    }},
    {"dembow", {
        "x...x...x...x... x...x...x...x...",   // kick
        "...x..x....x..x. ...x..x....x.x.x",   // snare
        "................ ................",   // clap
        "..x.......x..... ..x.......x.....",   // rim
        "................ ................",   // tom
        "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x.",   // closed hat
        "................ ................",   // open hat
        "x...x...x...x... x...x...x...x..x",   // accent
    }},
    {"drum and bass", {
        "x.........x..... x.........x.....",   // kick
        "....x.......x... ....x.......x.xx",   // snare
        "................ ................",   // clap
        "...........x.... ...........x....",   // rim
        "................ ................",   // tom
        "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x.",   // closed hat
        "..............x. ................",   // open hat
        "....x.......x... ....x.......x...",   // accent
    }},
    {"funk", {
        "x.x.......x..x.. x.x.......x.....",   // kick
        "....x..x.x..x..x ....x..x.x..x.xx",   // snare
        "................ ................",   // clap
        "................ ................",   // rim
        "................ ................",   // tom
        "xxxxxxxxxxxxxxxx xxxxxxxxxxxxxx..",   // closed hat
        "................ ..............x.",   // open hat
        "....x.......x... ....x.......x...",   // accent
    }},
    {"afrobeat", {
        "x.....x...x..... x.....x...x.....",   // kick
        "....x.......x... ....x.......x...",   // snare
        "................ ................",   // clap
        "..x..x....x..x.. ..x..x....x..x..",   // rim
        "...........x..x. ...........x.xxx",   // tom
        "x.xxx.xxx.xxx.xx x.xxx.xxx.xxx.xx",   // closed hat
        "................ ................",   // open hat
        "x.....x...x..... x.....x...x...xx",   // accent
    }},
    {"new jack", {
        "x..x..x...x..... x..x..x...x..x..",   // kick
        "....x.......x... ....x.......x...",   // snare
        "....x.......x... ....x.......x...",   // clap
        "................ ................",   // rim
        "................ ................",   // tom
        "x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x.",   // closed hat
        "................ ..............x.",   // open hat
        "x...x.......x... x...x.......x...",   // accent
    }},
    {"motorik", {
        "x...x.x.x...x.x. x...x.x.x...x.x.",   // kick
        "....x.......x... ....x.......x...",   // snare
        "................ ................",   // clap
        "................ ................",   // rim
        "................ ............xxxx",   // tom
        "xxxxxxxxxxxxxxxx xxxxxxxxxxxx....",   // closed hat
        "................ ................",   // open hat
        "x...x...x...x... x...x...x...xxxx",   // accent
    }},
    {"shuffle", {
        "x.....x.x....... x.....x.x....x..",   // kick
        "....x.......x... ....x.......x...",   // snare
        "................ ................",   // clap
        "................ ................",   // rim
        "................ ..........x.x.xx",   // tom
        "x.x.x.x.x.x.x.x. x.x.x.x.x.......",   // closed hat
        "................ ................",   // open hat
        "....x.......x... ....x.......x...",   // accent
    }},
};

uint32_t row_mask(const char* row) {
  uint32_t m = 0;
  int s = 0;
  for (const char* c = row; *c && s < kBeatSteps; ++c) {
    if (*c == ' ') continue;   // between the bars
    if (*c == 'x') m |= 1u << s;
    ++s;
  }
  return m;
}

}  // namespace

const char* factory_beat_name(int index) {
  if (index < 0 || index >= kNumFactoryBeats) return "";
  return kBeats[index].name;
}

void FactoryBeat(int index, DrumPattern* out) {
  if (index < 0) index = 0;
  if (index >= kNumFactoryBeats) index = kNumFactoryBeats - 1;
  const BeatDrawing& b = kBeats[index];
  for (int d = 0; d < NUM_DRUMS; ++d) out->hits[d] = row_mask(b.rows[d]);
  out->accent = row_mask(b.rows[NUM_DRUMS]);
  out->length = kBeatSteps;
}

}  // namespace oniongine
