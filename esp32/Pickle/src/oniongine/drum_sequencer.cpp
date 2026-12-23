// GENERATED COPY of engine/drum_sequencer.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drum_sequencer.h"
#include "dsp.h"

namespace oniongine {

void DrumSequencer::Init(float sample_rate) {
  sr_ = sample_rate;
  pattern_ = DrumPattern();
  cue_ = DrumPattern();
  has_cue_ = false;
  bpm_ = 120.0f;
  swing_ = 0.0f;
  playing_ = external_ = pending_clock_ = false;
  next_ = current_ = 0;
  step_count_ = 0;
  until_step_ = 0;
  held_.Reset();
  reset_waits_ = false;
}

static bool valid_step(int step) { return step >= 0 && step < DrumSequencer::kMaxSteps; }

void DrumSequencer::set_hit(int drum, int step, bool on) {
  if (drum < 0 || drum >= NUM_DRUMS || !valid_step(step)) return;
  const uint32_t bit = 1u << step;
  if (on) pattern_.hits[drum] |= bit;
  else pattern_.hits[drum] &= ~bit;
}

bool DrumSequencer::hit(int drum, int step) const {
  if (drum < 0 || drum >= NUM_DRUMS || !valid_step(step)) return false;
  return (pattern_.hits[drum] >> step) & 1u;
}

void DrumSequencer::set_accent(int step, bool on) {
  if (!valid_step(step)) return;
  const uint32_t bit = 1u << step;
  if (on) pattern_.accent |= bit;
  else pattern_.accent &= ~bit;
}

bool DrumSequencer::accent(int step) const {
  return valid_step(step) && ((pattern_.accent >> step) & 1u);
}

static void set_bit(uint32_t& mask, int step, bool on) {
  const uint32_t bit = 1u << step;
  if (on) mask |= bit;
  else mask &= ~bit;
}

void DrumSequencer::set_next_hit(int drum, int step, bool on) {
  if (drum < 0 || drum >= NUM_DRUMS || !valid_step(step)) return;
  set_bit(has_cue_ ? cue_.hits[drum] : pattern_.hits[drum], step, on);
}

void DrumSequencer::set_next_accent(int step, bool on) {
  if (!valid_step(step)) return;
  set_bit(has_cue_ ? cue_.accent : pattern_.accent, step, on);
}

static int clamp_length(int length) {
  return length < 1 ? 1 : (length > DrumSequencer::kMaxSteps ? DrumSequencer::kMaxSteps : length);
}

void DrumSequencer::set_length(int length) {
  pattern_.length = clamp_length(length);
  if (next_ >= pattern_.length) next_ = 0;
}

void DrumSequencer::Cue(const DrumPattern& pattern) {
  cue_ = pattern;
  cue_.length = clamp_length(cue_.length);
  has_cue_ = true;
  if (!playing_) {
    pattern_ = cue_;
    has_cue_ = false;
  }
}

void DrumSequencer::set_bpm(float bpm) { bpm_ = clampf(bpm, 20.0f, 400.0f); }

void DrumSequencer::set_swing(float amount) { swing_ = clampf(amount, 0.0f, 1.0f); }

void DrumSequencer::set_external_clock(bool on) {
  external_ = on;
  pending_clock_ = false;
  held_.Reset();
  reset_waits_ = false;
}

void DrumSequencer::Clock() {
  if (external_) pending_clock_ = true;
}

void DrumSequencer::Start() {
  if (has_cue_) {
    pattern_ = cue_;
    has_cue_ = false;
  }
  playing_ = true;
  next_ = 0;
  until_step_ = 0;
  held_.Reset();
  reset_waits_ = false;
}

void DrumSequencer::Stop() { playing_ = false; }

// A 16th note. Swing lengthens each even 16th and shortens the odd one
// after it by the same amount, so every pair still takes two steps' time;
// at full swing the pair splits 2:1, a triplet shuffle (as CARROTS swings).
int DrumSequencer::step_samples(int step) const {
  const float base = sr_ * 15.0f / bpm_;
  const float shift = swing_ * (1.0f / 3.0f);
  return (int)(base * ((step & 1) ? 1.0f - shift : 1.0f + shift) + 0.5f);
}

void DrumSequencer::StartStep(DrumKit& kit) {
  if (has_cue_ && next_ == 0) {
    pattern_ = cue_;
    has_cue_ = false;
  }
  const uint32_t bit = 1u << next_;
  const bool acc = (pattern_.accent & bit) != 0;
  for (int d = 0; d < NUM_DRUMS; ++d)
    if (pattern_.hits[d] & bit) kit.Trigger((Drum)d, acc);
  until_step_ = external_ ? 0x7fffffff : step_samples(next_);
  current_ = next_;
  next_ = (next_ + 1) % pattern_.length;
  ++step_count_;
  if (reset_waits_) {
    reset_waits_ = false;
    next_ = 0;
  }
}

void DrumSequencer::Process(DrumKit& kit, float* out, int n) {
  int done = 0;
  while (done < n) {
    int run = n - done;
    const bool pulse = external_ && pending_clock_;
    pending_clock_ = false;
    if (playing_ && external_) {
      if (pulse) {
        // the clock sped up and caught a held step: it plays now, not never
        if (held_.holding()) {
          held_.Release();
          StartStep(kit);
        }
        const int32_t late = held_.Pulse(next_ & 1, swing_);
        if (late > 0) held_.Hold(late);
        else StartStep(kit);
      } else if (held_.late() == 0) {
        held_.Release();
        StartStep(kit);
      }
      if (held_.late() > 0 && held_.late() < run) run = held_.late();
    } else if (playing_) {
      if (until_step_ <= 0) StartStep(kit);
      if (until_step_ < run) run = until_step_;
    }
    kit.Render(out + done, run);
    done += run;
    if (external_) held_.Pass(run);
    else if (playing_) until_step_ -= run;
  }
}

}  // namespace oniongine
