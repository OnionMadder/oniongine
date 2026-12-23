// GENERATED COPY of engine/acid_voice.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "acid_voice.h"
#include "dsp.h"

namespace oniongine {

static const ParamInfo kParams[AcidVoice::NUM_PARAMS] = {
    {"tune", "TUNE", 0.5f},          // +-12 semitones, center is in tune
    {"cutoff", "CUTOFF", 0.30f},     // 30 Hz .. 15 kHz, exponential
    {"resonance", "RESO", 0.65f},    // to self-oscillation at the top
    {"env_mod", "ENV MOD", 0.55f},   // 0 .. 5 octaves of filter sweep
    {"decay", "DECAY", 0.35f},       // filter envelope, 80 ms .. 2.5 s
    {"accent", "ACCENT", 0.7f},      // how hard an accented note hits
    {"wave", "WAVE", 0.0f},          // saw at 0, square at 1, blends between
};

const ParamInfo& AcidVoice::param_info(int index) const {
  return kParams[index < 0 ? 0 : (index >= NUM_PARAMS ? NUM_PARAMS - 1 : index)];
}

void AcidVoice::Init(float sample_rate) {
  sr_ = sample_rate;
  inv_sr_ = 1.0f / sample_rate;
  for (int i = 0; i < NUM_PARAMS; ++i) param_[i] = kParams[i].default_value;
  cutoff_s_ = param_[CUTOFF];
  res_s_ = param_[RESONANCE];
  env_s_ = param_[ENV_MOD];
  wave_s_ = param_[WAVE];

  const float ctrl_rate = sample_rate / kControlEvery;
  knob_coef_ = one_pole_coef(0.010f, ctrl_rate);
  slide_coef_ = one_pole_coef(0.045f, ctrl_rate);

  amp_att_ = one_pole_coef(0.002f, sample_rate);
  amp_rel_ = one_pole_coef(0.006f, sample_rate);
  hold_mult_ = decay_mult(1.6f, sample_rate);
  sweep_up_ = one_pole_coef(0.015f, sample_rate);
  sweep_down_ = one_pole_coef(0.250f, sample_rate);
  dc_r_ = 1.0f - 2.0f * kPi * 12.0f / sample_rate;  // about 12 Hz

  for (float& s : s_) s = 0.0f;
  phase_ = 0.0f;
  gate_ = false;
  fenv_ = hold_ = amp_ = sweep_ = 0.0f;
  dc_x_ = dc_y_ = 0.0f;
  ctrl_count_ = 0;
}

void AcidVoice::set_param(int index, float value) {
  if (index < 0 || index >= NUM_PARAMS) return;
  param_[index] = clampf(value, 0.0f, 1.0f);
}

void AcidVoice::NoteOn(float note, bool accent, bool slide) {
  note_target_ = note;
  if (slide && gate_) {
    // legato: glide to the new pitch, no new envelope
    sliding_ = true;
    return;
  }
  sliding_ = false;
  note_ = note;
  accent_amt_ = accent ? param_[ACCENT] : 0.0f;
  fenv_ = 1.0f;
  hold_ = 1.0f;
  gate_ = true;
  ctrl_count_ = 0;  // pick up the new pitch and cutoff on this sample
}

void AcidVoice::NoteOff() { gate_ = false; }

void AcidVoice::UpdateControls() {
  cutoff_s_ += (param_[CUTOFF] - cutoff_s_) * knob_coef_;
  res_s_ += (param_[RESONANCE] - res_s_) * knob_coef_;
  env_s_ += (param_[ENV_MOD] - env_s_) * knob_coef_;
  wave_s_ += (param_[WAVE] - wave_s_) * knob_coef_;

  if (sliding_) note_ += (note_target_ - note_) * slide_coef_;
  else note_ = note_target_;

  const float pitch = note_ + (param_[TUNE] - 0.5f) * 24.0f;
  inc_ = clampf(note_to_hz(pitch) * inv_sr_, 0.0f, 0.45f);

  // An accented note takes the shortest decay, whatever the knob says.
  const float decay_s = accent_amt_ > 0.0f
                            ? 0.2f
                            : 0.08f * exp2f(param_[DECAY] * 5.0f);
  fenv_mult_ = decay_mult(decay_s, sr_);

  const float octaves = cutoff_s_ * 9.0f
                      + fenv_ * (env_s_ * 5.0f + accent_amt_ * 1.5f)
                      + sweep_ * 2.5f;
  const float fc = clampf(30.0f * exp2f(octaves), 20.0f, 0.42f * sr_);
  const float g = tanf(kPi * fc * inv_sr_);
  G_ = g / (1.0f + g);
  k_ = 4.15f * res_s_;
}

void AcidVoice::Render(float* out, int n) {
  for (int i = 0; i < n; ++i) {
    if (ctrl_count_ <= 0) {
      UpdateControls();
      ctrl_count_ = kControlEvery;
    }
    --ctrl_count_;

    // envelopes
    fenv_ *= fenv_mult_;
    hold_ *= hold_mult_;
    const float amp_target = gate_ ? hold_ : 0.0f;
    amp_ += (amp_target - amp_) * (gate_ ? amp_att_ : amp_rel_);
    const float sweep_target = accent_amt_ * fenv_;
    sweep_ += (sweep_target - sweep_) *
              (sweep_target > sweep_ ? sweep_up_ : sweep_down_);

    // oscillator: band-limited saw and square, blended by WAVE
    phase_ += inc_;
    if (phase_ >= 1.0f) phase_ -= 1.0f;
    const float saw = 2.0f * phase_ - 1.0f - poly_blep(phase_, inc_);
    float half = phase_ + 0.5f;
    if (half >= 1.0f) half -= 1.0f;
    const float sq = (phase_ < 0.5f ? 1.0f : -1.0f) + poly_blep(phase_, inc_)
                   - poly_blep(half, inc_);
    const float x = saw + (sq - saw) * wave_s_;

    // ladder: solve the feedback loop for this sample, then saturate it
    const float G = G_, b = 1.0f - G;
    const float S = G * G * G * s_[0] * b + G * G * s_[1] * b
                  + G * s_[2] * b + s_[3] * b;
    float u = (x - k_ * S) / (1.0f + k_ * G * G * G * G);
    u = soft_clip(u);
    float y = u;
    for (int st = 0; st < 4; ++st) {
      const float v = (y - s_[st]) * G;
      const float o = v + s_[st];
      s_[st] = o + v;
      y = o;
    }
    // resonance thins the low end; give some of it back
    y *= 1.0f + k_ * 0.3f;

    float a = y * amp_ * (0.75f + 0.45f * accent_amt_ + 0.25f * sweep_);

    // block DC, then a gentle final clip
    const float d = a - dc_x_ + dc_r_ * dc_y_;
    dc_x_ = a;
    dc_y_ = d;
    out[i] = soft_clip(d * 1.1f) * 0.85f;
  }
}

}  // namespace oniongine
