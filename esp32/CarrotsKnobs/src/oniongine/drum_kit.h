// GENERATED COPY of engine/drum_kit.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine drum kit: seven synthesized drums in one voice, no samples.
// Kick, snare, clap, rim, tom, closed hat and open hat. Hits overlap; a
// closed hat chokes the open one. Drawn from scratch in the style of the
// classic analog drum machines.
//
// Two ways in: Trigger() by drum, which the drum sequencer uses, or
// NoteOn() with a General MIDI drum note, so a keyboard or MIDI can play it.
#pragma once
#include <stdint.h>
#include "dsp.h"
#include "voice.h"

namespace oniongine {

enum Drum { KICK, SNARE, CLAP, RIM, TOM, CLOSED_HAT, OPEN_HAT, NUM_DRUMS };

// The General MIDI note each drum answers to (NoteOn also takes the GM
// alternates: 35 kick, 40 snare, 44 closed hat, and the toms 41 to 50).
extern const int8_t kDrumNote[NUM_DRUMS];
extern const char* const kDrumName[NUM_DRUMS];

class DrumKit : public Voice {
 public:
  enum Param {
    KICK_TUNE, KICK_DECAY, KICK_PUNCH,
    SNARE_TUNE, SNARE_SNAP, SNARE_DECAY,
    TOM_TUNE, TOM_DECAY,
    CLAP_DECAY,
    HAT_TONE, CH_DECAY, OH_DECAY,
    ACCENT,
    NUM_PARAMS
  };

  void Init(float sample_rate) override;
  int num_params() const override { return NUM_PARAMS; }
  const ParamInfo& param_info(int index) const override;
  void set_param(int index, float value) override;

  // A GM drum note. accent hits harder; slide is ignored. Notes that are
  // not a drum are ignored.
  void NoteOn(float note, bool accent, bool slide) override;
  void NoteOff() override {}   // drums are one-shots
  void Render(float* out, int n) override;

  // semitones moves the tom only (the GM toms use it).
  void Trigger(Drum drum, bool accent, float semitones = 0.0f);

  // Goes up by one on every hit, so a front end can blink a light and a
  // test can find the exact sample a hit started on.
  uint32_t hit_count() const { return hits_; }

 private:
  void UpdateFilters();   // only when a knob that moves a filter changes
  float HitLevel(bool accent) const;

  float sr_ = 48000.0f, inv_sr_ = 1.0f / 48000.0f;
  float param_[NUM_PARAMS] = {};
  bool filters_dirty_ = true;
  uint32_t hits_ = 0;
  Noise noise_;

  struct Kick {
    float phase, amp, amp_mult, penv, penv_mult, base_hz, depth;
    float grit, inv_level, click, click_mult;   // PUNCH: grit and the beater's click
  } kick_ = {};
  Svf kick_click_bp_;
  struct Snare {
    float phase1, phase2, body, body_mult, penv, penv_mult, base_hz;
    float noise, noise_mult, body_level, noise_level;
  } snare_ = {};
  Svf snare_hp_;
  struct Tom { float phase, amp, amp_mult, penv, penv_mult, base_hz, stick; } tom_ = {};
  float stick_mult_ = 0.0f;
  struct Rim { float phase1, phase2, amp, amp_mult; } rim_ = {};
  struct Clap { float env, env_mult, level, tail_mult; int bursts_left, until_burst; } clap_ = {};
  Svf clap_bp_;
  float burst_mult_ = 0.0f;
  int burst_gap_ = 0;

  // hats: one metal source, two envelopes
  float metal_phase_[6] = {};
  float metal_inc_[6] = {};
  float ch_ = 0.0f, ch_mult_ = 0.0f, oh_ = 0.0f, oh_mult_ = 0.0f, choke_mult_ = 0.0f;
  bool oh_choked_ = false;
  Svf hat_bp_, hat_hp_;
};

}  // namespace oniongine
