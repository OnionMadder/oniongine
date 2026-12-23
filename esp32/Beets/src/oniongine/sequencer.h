// GENERATED COPY of engine/sequencer.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine step sequencer: plays a pattern of steps into any Voice, at
// sample accuracy, from its own tempo or from an outside clock.
// It lives in the engine so the browser and the ESP32 run the same one.
#pragma once
#include <stdint.h>
#include "voice.h"

namespace oniongine {

struct Step {
  int8_t note = 0;      // semitones above the root
  bool accent = false;
  bool slide = false;   // glide into this step from the one before, no new envelope
  bool rest = false;    // no note on this step
};

class Sequencer {
 public:
  static constexpr int kMaxSteps = 32;

  void Init(float sample_rate);

  // --- the pattern ---
  void set_step(int index, const Step& step);
  const Step& step(int index) const;
  void set_length(int length);         // 1..kMaxSteps
  int length() const { return length_; }
  void set_root(float note) { root_ = note; }   // MIDI note the offsets are added to
  float root() const { return root_; }
  // Writes a new line from a seed: the same seed always gives the same line.
  void Randomize(uint32_t seed);
  // Loads a whole line. While playing it waits until the current line has
  // played its last step, so a change of pattern always lands on the one;
  // when stopped it loads at once. A second Cue before then replaces the
  // first.
  void Cue(const Step* steps, int length);
  bool cued() const { return has_cue_; }

  // --- timing ---
  void set_bpm(float bpm);              // 16th-note steps
  void set_gate_length(float fraction); // of a step, 0.05..0.95, default 0.5
  // External clock: each Clock() call starts the next step on the next sample
  // and the internal tempo is ignored. The gate length follows the time
  // between the last two pulses.
  void set_external_clock(bool on);
  void Clock();

  // --- transport ---
  void Start();                         // from step 1
  void Stop(Voice& voice);              // releases the note
  bool playing() const { return playing_; }
  // The step that is sounding (0-based), or -1 when stopped. step_count()
  // goes up by one every time a step starts, so a front end can tell a new
  // step from the same one.
  int current_step() const { return playing_ ? current_ : -1; }
  uint32_t step_count() const { return step_count_; }

  // Renders n samples of the voice into out, starting steps and ending gates
  // on their exact samples. Call it instead of voice.Render(); when stopped it
  // just renders the voice, so keys played straight into the voice still sound.
  void Process(Voice& voice, float* out, int n);

 private:
  void StartStep(Voice& voice);
  void ApplyCue();
  int step_samples() const;

  float sr_ = 48000.0f;
  Step steps_[kMaxSteps];
  int length_ = 16;
  float root_ = 45.0f;   // A2
  float bpm_ = 128.0f;
  float gate_ = 0.5f;

  bool playing_ = false;
  bool external_ = false;
  bool pending_clock_ = false;
  int next_ = 0;         // the step to start next
  int current_ = 0;
  uint32_t step_count_ = 0;
  int32_t until_step_ = 0;   // samples left in this step (internal clock)
  int32_t until_off_ = -1;   // samples until the gate falls, -1 none
  int32_t since_clock_ = 0;  // samples since the last outside pulse
  int32_t clock_period_ = 0; // samples between the last two outside pulses
  bool had_pulse_ = false;    // at least one outside pulse since switching to it

  Step cue_steps_[kMaxSteps];
  int cue_length_ = 16;
  bool has_cue_ = false;
};

}  // namespace oniongine
