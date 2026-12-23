// GENERATED COPY of engine/choir_sequencer.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine choir sequencer: a groove of steps for the critter choir, one
// row per critter, each step either a rest or a degree of the scale for
// that critter to sing. Played at sample accuracy from its own tempo (with
// swing) or from an outside clock. In the engine so the browser and the
// ESP32 play the same grooves. Shaped like DrumSequencer on purpose.
#pragma once
#include <stdint.h>
#include "clock_swing.h"
#include "critter_choir.h"

namespace oniongine {

struct ChoirGroove {
  static constexpr int kMaxSteps = 32;
  uint32_t hits[NUM_CRITTERS] = {};          // bit s: the critter sings on step s
  uint8_t degree[NUM_CRITTERS][kMaxSteps] = {};   // what it sings there, 0..7
  int length = 16;
};

class ChoirSequencer {
 public:
  static constexpr int kMaxSteps = ChoirGroove::kMaxSteps;

  void Init(float sample_rate);

  // --- the groove ---
  const ChoirGroove& groove() const { return groove_; }
  // Loads a whole groove: on the one while playing, at once when stopped.
  // A second Cue before then replaces the first.
  void Cue(const ChoirGroove& groove);
  bool cued() const { return has_cue_; }
  // The groove that plays next (the cued one while it waits). A page's
  // step grid shows and edits this one.
  const ChoirGroove& next_groove() const { return has_cue_ ? cue_ : groove_; }
  void set_next_hit(int critter, int step, bool on);

  // --- timing ---
  void set_bpm(float bpm);      // 16th-note steps
  void set_swing(float amount); // 0..1: 0 straight, 1 a heavy shuffle, on either clock
  void set_external_clock(bool on);
  void Clock();                 // one pulse per 16th, plays on the next sample
                                // (SWING holds the odd steps back: clock_swing.h)

  // --- transport ---
  void Start();
  void Stop();                  // words already sounding finish
  void Reset() {                // the RESET jack: step 1 comes next (after
    if (held_.holding()) reset_waits_ = true;   // a step SWING is holding)
    else next_ = 0;
  }
  bool playing() const { return playing_; }
  int current_step() const { return playing_ ? current_ : -1; }
  uint32_t step_count() const { return step_count_; }

  // Renders n samples of the choir into out, starting each step on its
  // exact sample. When stopped it just renders the choir, so a critter
  // played by hand still sings.
  void Process(CritterChoir& choir, float* out, int n);

 private:
  void StartStep(CritterChoir& choir);
  int step_samples(int step) const;

  float sr_ = 48000.0f;
  ChoirGroove groove_;
  ChoirGroove cue_;
  bool has_cue_ = false;
  float bpm_ = 110.0f;
  float swing_ = 0.0f;
  bool playing_ = false;
  bool external_ = false;
  bool pending_clock_ = false;
  ClockSwing held_;             // SWING on an outside clock
  bool reset_waits_ = false;    // a RESET that came while a step was held
  int next_ = 0;
  int current_ = 0;
  uint32_t step_count_ = 0;
  int32_t until_step_ = 0;
};

// The built-in grooves the PATTERN knob picks, and ROLL's random ones.
constexpr int kNumFactoryGrooves = 8;
void FactoryGroove(int index, ChoirGroove* out);
const char* factory_groove_name(int index);
// A new groove from a seed: the same seed always gives the same groove.
void RollGroove(uint32_t seed, ChoirGroove* out);

}  // namespace oniongine
