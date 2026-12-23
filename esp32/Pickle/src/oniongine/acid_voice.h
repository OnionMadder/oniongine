// GENERATED COPY of engine/acid_voice.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine acid voice: one oscillator (saw blending to square) into a
// resonant four-pole lowpass, with a decaying filter envelope, accent and
// slide. The style of a classic acid bass line, drawn from scratch.
#pragma once
#include "voice.h"

namespace oniongine {

class AcidVoice : public Voice {
 public:
  enum Param { TUNE, CUTOFF, RESONANCE, ENV_MOD, DECAY, ACCENT, WAVE, NUM_PARAMS };

  void Init(float sample_rate) override;
  int num_params() const override { return NUM_PARAMS; }
  const ParamInfo& param_info(int index) const override;
  void set_param(int index, float value) override;
  void NoteOn(float note, bool accent, bool slide) override;
  void NoteOff() override;
  void Render(float* out, int n) override;

 private:
  void UpdateControls();  // runs every kControlEvery samples

  static constexpr int kControlEvery = 4;

  float sr_ = 48000.0f;
  float inv_sr_ = 1.0f / 48000.0f;
  float param_[NUM_PARAMS] = {};

  // knobs, smoothed so a turn never clicks
  float cutoff_s_ = 0.0f, res_s_ = 0.0f, env_s_ = 0.0f, wave_s_ = 0.0f;
  float knob_coef_ = 0.0f;

  // pitch
  float note_ = 60.0f, note_target_ = 60.0f;
  bool sliding_ = false;
  float slide_coef_ = 0.0f;
  float phase_ = 0.0f, inc_ = 0.0f;

  // gate, accent and envelopes
  bool gate_ = false;
  float accent_amt_ = 0.0f;  // this note's accent, 0 or the ACCENT knob
  float fenv_ = 0.0f, fenv_mult_ = 1.0f;
  float hold_ = 0.0f, hold_mult_ = 1.0f;
  float amp_ = 0.0f, amp_att_ = 0.0f, amp_rel_ = 0.0f;
  float sweep_ = 0.0f, sweep_up_ = 0.0f, sweep_down_ = 0.0f;

  // filter: four zero-delay one-pole stages with global feedback
  float s_[4] = {};
  float G_ = 0.0f, k_ = 0.0f;
  int ctrl_count_ = 0;

  // output DC blocker
  float dc_x_ = 0.0f, dc_y_ = 0.0f, dc_r_ = 0.999f;
};

}  // namespace oniongine
