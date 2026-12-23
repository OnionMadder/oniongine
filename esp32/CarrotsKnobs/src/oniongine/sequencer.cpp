// GENERATED COPY of engine/sequencer.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "sequencer.h"
#include "dsp.h"
#include "patterns.h"

namespace oniongine {

static const Step kEmpty;

void Sequencer::Init(float sample_rate) {
  sr_ = sample_rate;
  for (Step& s : steps_) s = Step();
  length_ = 16;
  root_ = 45.0f;
  bpm_ = 128.0f;
  gate_ = 0.5f;
  playing_ = external_ = pending_clock_ = false;
  next_ = current_ = 0;
  step_count_ = 0;
  until_step_ = 0;
  until_off_ = -1;
  since_clock_ = clock_period_ = 0;
  had_pulse_ = false;
  has_cue_ = false;
}

void Sequencer::set_step(int index, const Step& step) {
  if (index >= 0 && index < kMaxSteps) steps_[index] = step;
}

const Step& Sequencer::step(int index) const {
  return (index >= 0 && index < kMaxSteps) ? steps_[index] : kEmpty;
}

void Sequencer::set_length(int length) {
  length_ = length < 1 ? 1 : (length > kMaxSteps ? kMaxSteps : length);
  if (next_ >= length_) next_ = 0;
}

void Sequencer::set_bpm(float bpm) { bpm_ = clampf(bpm, 20.0f, 400.0f); }

void Sequencer::set_gate_length(float fraction) {
  gate_ = clampf(fraction, 0.05f, 0.95f);
}

void Sequencer::set_external_clock(bool on) {
  external_ = on;
  pending_clock_ = false;
  had_pulse_ = false;
  since_clock_ = clock_period_ = 0;
}

void Sequencer::Clock() {
  if (external_) pending_clock_ = true;
}

void Sequencer::Cue(const Step* steps, int length) {
  length = length < 1 ? 1 : (length > kMaxSteps ? kMaxSteps : length);
  for (int i = 0; i < length; ++i) cue_steps_[i] = steps[i];
  cue_length_ = length;
  has_cue_ = true;
  if (!playing_) ApplyCue();
}

void Sequencer::ApplyCue() {
  for (int i = 0; i < cue_length_; ++i) steps_[i] = cue_steps_[i];
  length_ = cue_length_;
  has_cue_ = false;
}

void Sequencer::Start() {
  if (has_cue_) ApplyCue();
  playing_ = true;
  next_ = 0;
  until_step_ = 0;
  until_off_ = -1;
}

void Sequencer::Stop(Voice& voice) {
  playing_ = false;
  until_off_ = -1;
  voice.NoteOff();
}

int Sequencer::step_samples() const {
  // a 16th note: a quarter of a beat
  return (int)(sr_ * 15.0f / bpm_ + 0.5f);
}

void Sequencer::StartStep(Voice& voice) {
  if (has_cue_ && next_ == 0) ApplyCue();
  const Step& st = steps_[next_];
  // the step after this one: the cued line's first, if this is the last
  const int after_index = (next_ + 1) % length_;
  const Step& after = (has_cue_ && after_index == 0) ? cue_steps_[0] : steps_[after_index];
  const int len = external_ ? clock_period_ : step_samples();
  if (!st.rest) voice.NoteOn(root_ + st.note, st.accent, st.slide);
  // The gate stays up into the next step when that step slides, so the
  // voice glides instead of starting a new note. Before the outside clock
  // has given two pulses there is no period to measure, so the gate stays
  // up until the next pulse.
  if (st.rest || (after.slide && !after.rest) || len <= 0) until_off_ = -1;
  else until_off_ = (int32_t)(len * gate_ + 0.5f);
  if (until_off_ == 0) until_off_ = 1;
  until_step_ = external_ ? 0x7fffffff : len;
  current_ = next_;
  next_ = (next_ + 1) % length_;
  ++step_count_;
}

void Sequencer::Process(Voice& voice, float* out, int n) {
  int done = 0;
  while (done < n) {
    int run = n - done;
    bool pulse = false;
    if (external_ && pending_clock_) {
      // time every outside pulse, playing or not, so the first step after
      // Start already knows the period
      pending_clock_ = false;
      pulse = true;
      if (had_pulse_) clock_period_ = since_clock_;
      had_pulse_ = true;
      since_clock_ = 0;
    }
    if (playing_) {
      if (external_ ? pulse : until_step_ <= 0) StartStep(voice);
      if (until_off_ == 0) {
        voice.NoteOff();
        until_off_ = -1;
      }
      if (!external_ && until_step_ < run) run = until_step_;
      if (until_off_ > 0 && until_off_ < run) run = until_off_;
    }
    voice.Render(out + done, run);
    done += run;
    if (playing_) {
      if (!external_) until_step_ -= run;
      if (until_off_ > 0) until_off_ -= run;
    }
    if (external_) since_clock_ += run;
  }
}

void Sequencer::Randomize(uint32_t seed) { RandomLine(seed, steps_, length_); }

}  // namespace oniongine
