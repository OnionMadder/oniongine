// GENERATED COPY of engine/drum_patterns.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine built-in beats: the drum module's PATTERN knob picks one.
// BEETS (messopedals.com/virtual/beets/) gets them from here, so the page
// and the module play the same beats.
#pragma once
#include "drum_sequencer.h"

namespace oniongine {

constexpr int kNumFactoryBeats = 16;
constexpr int kBeatSteps = 32;   // two bars of 16ths

// The name of built-in beat i (0..kNumFactoryBeats-1).
const char* factory_beat_name(int index);

// Writes built-in beat i into out.
void FactoryBeat(int index, DrumPattern* out);

}  // namespace oniongine
