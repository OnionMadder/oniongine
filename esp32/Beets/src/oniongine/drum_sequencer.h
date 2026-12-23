// GENERATED COPY of engine/drum_sequencer.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine drum sequencer: a grid of steps, one row per drum plus an
// accent row, played into a DrumKit at sample accuracy from its own tempo
// or from an outside clock. In the engine so the browser and the ESP32
// play the same beats.
#pragma once
#include <stdint.h>
#include "clock_swing.h"
#include "drum_kit.h"

namespace oniongine {

// One beat. Bit s of hits[drum] is step s; bit s of accent accents every
// drum on step s, the way the classic machines' accent row works.
struct DrumPattern {
  uint32_t hits[NUM_DRUMS] = {};
  uint32_t accent = 0;
  int length = 16;
};

class DrumSequencer {
 public:
  static constexpr int kMaxSteps = 32;

  void Init(float sample_rate);

  // --- the pattern ---
  void set_hit(int drum, int step, bool on);
  bool hit(int drum, int step) const;
  void set_accent(int step, bool on);
  bool accent(int step) const;
  void set_length(int length);   // 1..kMaxSteps
  int length() const { return pattern_.length; }
  const DrumPattern& pattern() const { return pattern_; }
  // Loads a whole beat. While playing it waits until the current beat has
  // played its last step, so a change always lands on the one; when
  // stopped it loads at once. A second Cue before then replaces the first.
  void Cue(const DrumPattern& pattern);
  bool cued() const { return has_cue_; }
  // The beat that plays next: the cued one while it waits, else the one
  // playing. A page's step grid shows and edits this one, so an edit made
  // just after picking a new beat lands in that beat, not the old one.
  const DrumPattern& next_pattern() const { return has_cue_ ? cue_ : pattern_; }
  void set_next_hit(int drum, int step, bool on);
  void set_next_accent(int step, bool on);

  // --- timing ---
  void set_bpm(float bpm);   // 16th-note steps
  void set_swing(float amount); // 0..1: 0 straight, 1 a heavy shuffle, on either clock
  float swing() const { return swing_; }
  // Outside clock: each Clock() call plays the next step on the next sample,
  // one pulse per 16th, and the tempo is ignored. SWING holds every odd
  // step back from its pulse (clock_swing.h).
  void set_external_clock(bool on);
  void Clock();

  // --- transport ---
  void Start();   // from step 1
  void Stop();    // hits already sounding ring out
  // The RESET jack: the next step played is step 1 (on the next pulse with
  // an outside clock, at the next step's time on the own tempo).
  // A step SWING is still holding back plays first.
  void Reset() {
    if (held_.holding()) reset_waits_ = true;
    else next_ = 0;
  }
  bool playing() const { return playing_; }
  int current_step() const { return playing_ ? current_ : -1; }
  uint32_t step_count() const { return step_count_; }

  // Renders n samples of the kit into out, starting each step on its exact
  // sample. Call it instead of kit.Render(); when stopped it just renders
  // the kit, so pads played straight into the kit still sound.
  void Process(DrumKit& kit, float* out, int n);

 private:
  void StartStep(DrumKit& kit);
  int step_samples(int step) const;

  float sr_ = 48000.0f;
  DrumPattern pattern_;
  DrumPattern cue_;
  bool has_cue_ = false;
  float bpm_ = 120.0f;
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

}  // namespace oniongine
