// GENERATED COPY of engine/drum_kit.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "drum_kit.h"

namespace oniongine {

const int8_t kDrumNote[NUM_DRUMS] = {36, 38, 39, 37, 45, 42, 46};
const char* const kDrumName[NUM_DRUMS] = {
    "KICK", "SNARE", "CLAP", "RIM", "TOM", "CLOSED HAT", "OPEN HAT"};

static const ParamInfo kParams[DrumKit::NUM_PARAMS] = {
    {"kick_tune", "KICK TUNE", 0.40f},     // 40 .. 120 Hz
    {"kick_decay", "KICK DECAY", 0.45f},   // 80 ms .. 1.5 s
    {"kick_punch", "KICK PUNCH", 0.50f},   // pitch drop, grit and click
    {"snare_tune", "SNARE TUNE", 0.50f},   // body 150 .. 400 Hz
    {"snare_snap", "SNARE SNAP", 0.50f},   // ringing drum at 0, bright rattle at 1
    {"snare_decay", "SNARE DECAY", 0.40f}, // body 60 .. 240 ms, rattle 50 .. 400 ms
    {"tom_tune", "TOM TUNE", 0.50f},       // 70 .. 280 Hz
    {"tom_decay", "TOM DECAY", 0.40f},     // 80 ms .. 900 ms
    {"clap_decay", "CLAP DECAY", 0.40f},   // tail 60 .. 680 ms
    {"hat_tone", "HAT TONE", 0.50f},       // dark and metal at 0, bright and hissy at 1
    {"ch_decay", "CH DECAY", 0.35f},       // closed hat 15 .. 150 ms
    {"oh_decay", "OH DECAY", 0.45f},       // open hat 120 ms .. 1.4 s
    {"accent", "ACCENT", 0.60f},           // how much harder an accent hits
};

// The hats' metal: six square waves at inharmonic ratios, the way the
// classic machines make a cymbal.
static const float kMetalHz[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540.0f, 800.0f};

// Below this an envelope is treated as finished and its drum stops costing time.
static const float kSilent = 1e-4f;

const ParamInfo& DrumKit::param_info(int index) const {
  return kParams[index < 0 ? 0 : (index >= NUM_PARAMS ? NUM_PARAMS - 1 : index)];
}

void DrumKit::Init(float sample_rate) {
  sr_ = sample_rate;
  inv_sr_ = 1.0f / sample_rate;
  for (int i = 0; i < NUM_PARAMS; ++i) param_[i] = kParams[i].default_value;
  hits_ = 0;
  noise_ = Noise();
  kick_ = Kick();
  snare_ = Snare();
  tom_ = Tom();
  rim_ = Rim();
  clap_ = Clap();
  for (float& p : metal_phase_) p = 0.0f;
  ch_ = oh_ = 0.0f;
  oh_choked_ = false;
  snare_hp_.Reset();
  clap_bp_.Reset();
  hat_bp_.Reset();
  hat_hp_.Reset();
  kick_click_bp_.Reset();

  snare_hp_.Set(1800.0f, 0.7f, sr_);
  kick_click_bp_.Set(3200.0f, 0.8f, sr_);
  clap_bp_.Set(1100.0f, 1.6f, sr_);
  stick_mult_ = decay_mult(0.003f, sr_);
  burst_mult_ = decay_mult(0.0035f, sr_);
  burst_gap_ = (int)(0.010f * sr_);
  choke_mult_ = decay_mult(0.003f, sr_);
  filters_dirty_ = true;
}

void DrumKit::set_param(int index, float value) {
  if (index < 0 || index >= NUM_PARAMS) return;
  param_[index] = clampf(value, 0.0f, 1.0f);
  if (index == HAT_TONE) filters_dirty_ = true;
}

void DrumKit::UpdateFilters() {
  // TONE moves the metal's pitch and the filters with it, a full octave
  // each way, so it is a clear change on a small speaker too
  const float scale = exp2f((param_[HAT_TONE] - 0.5f) * 2.0f);   // 0.5 .. 2
  for (int i = 0; i < 6; ++i) metal_inc_[i] = kMetalHz[i] * scale * inv_sr_;
  hat_bp_.Set(7000.0f * scale, 0.9f, sr_);
  hat_hp_.Set(4200.0f * scale, 0.7f, sr_);
  filters_dirty_ = false;
}

float DrumKit::HitLevel(bool accent) const {
  // Plain hits leave room above them, so an accent is heard as louder
  // rather than squashed by the output's clipper.
  return 0.6f * (accent ? 1.0f + 1.1f * param_[ACCENT] : 1.0f);
}

void DrumKit::Trigger(Drum drum, bool accent, float semitones) {
  const float level = HitLevel(accent);
  ++hits_;
  switch (drum) {
    case KICK:
      kick_.phase = 0.0f;
      kick_.amp = level;
      kick_.amp_mult = decay_mult(0.08f * exp2f(param_[KICK_DECAY] * 4.2f), sr_);
      kick_.penv = 1.0f;
      kick_.penv_mult = decay_mult(0.012f + 0.025f * param_[KICK_PUNCH], sr_);
      kick_.base_hz = 40.0f * exp2f(param_[KICK_TUNE] * 1.585f);
      kick_.depth = param_[KICK_PUNCH] * 7.0f + (accent ? param_[ACCENT] : 0.0f);
      // PUNCH also drives the body into the clipper, which gives the kick
      // overtones a laptop or phone can play, and adds the beater's click
      // (the grit eases off as the kick dies, so a long tail stays clean)
      kick_.grit = 3.5f * param_[KICK_PUNCH];
      kick_.inv_level = 1.0f / level;
      kick_.click = level * (0.15f + 0.85f * param_[KICK_PUNCH]);
      kick_.click_mult = decay_mult(0.004f, sr_);
      break;
    case SNARE:
      snare_.phase1 = snare_.phase2 = 0.0f;
      snare_.body = level;
      snare_.body_mult = decay_mult(0.06f * exp2f(param_[SNARE_DECAY] * 2.0f), sr_);
      snare_.penv = 1.0f;
      snare_.penv_mult = decay_mult(0.010f, sr_);
      snare_.base_hz = 150.0f * exp2f(param_[SNARE_TUNE] * 1.415f);
      snare_.noise = level;
      snare_.noise_mult = decay_mult(0.05f * exp2f(param_[SNARE_DECAY] * 3.0f), sr_);
      snare_.body_level = 1.5f * (1.0f - 0.8f * param_[SNARE_SNAP]);
      snare_.noise_level = 0.1f + 0.9f * param_[SNARE_SNAP];
      // SNAP also brightens the rattle
      snare_hp_.Set(900.0f * exp2f(param_[SNARE_SNAP] * 1.8f), 0.7f, sr_);
      break;
    case CLAP:
      clap_.env = 1.0f;
      clap_.env_mult = burst_mult_;
      clap_.level = level;
      clap_.tail_mult = decay_mult(0.06f * exp2f(param_[CLAP_DECAY] * 3.5f), sr_);
      clap_.bursts_left = 3;
      clap_.until_burst = burst_gap_;
      break;
    case RIM:
      rim_.phase1 = rim_.phase2 = 0.0f;
      rim_.amp = level;
      rim_.amp_mult = decay_mult(0.007f, sr_);
      break;
    case TOM:
      tom_.phase = 0.0f;
      tom_.amp = level;
      tom_.amp_mult = decay_mult(0.08f * exp2f(param_[TOM_DECAY] * 3.5f), sr_);
      tom_.penv = 1.0f;
      tom_.penv_mult = decay_mult(0.06f, sr_);
      tom_.base_hz = 70.0f * exp2f(param_[TOM_TUNE] * 2.0f + semitones * (1.0f / 12.0f));
      tom_.stick = level;
      break;
    case CLOSED_HAT:
      ch_ = level;
      ch_mult_ = decay_mult(0.015f * exp2f(param_[CH_DECAY] * 3.3f), sr_);
      oh_choked_ = true;   // a closed hat shuts the open one
      break;
    case OPEN_HAT:
      oh_ = level;
      oh_mult_ = decay_mult(0.12f * exp2f(param_[OH_DECAY] * 3.5f), sr_);
      oh_choked_ = false;
      break;
    default:
      --hits_;
      break;
  }
}

void DrumKit::NoteOn(float note, bool accent, bool /*slide*/) {
  const int n = (int)(note + 0.5f);
  switch (n) {
    case 35: case 36: Trigger(KICK, accent); break;
    case 37: Trigger(RIM, accent); break;
    case 38: case 40: Trigger(SNARE, accent); break;
    case 39: Trigger(CLAP, accent); break;
    case 42: case 44: Trigger(CLOSED_HAT, accent); break;
    case 46: Trigger(OPEN_HAT, accent); break;
    case 41: case 43: case 45: case 47: case 48: case 50:
      Trigger(TOM, accent, (float)(n - 45));
      break;
    default: break;
  }
}

// One step of a decay, ending at exactly 0. A part of a drum can fade long
// before the drum does (the tom's stick, the snare's body under its wires);
// left to shrink forever it reaches denormal floats, which a PC works out many
// times slower. 1e-15 is about 300 dB down, far below anything heard.
static const float kGone = 1e-15f;
static inline void fade(float& x, float mult) {
  x *= mult;
  if (x < kGone) x = 0.0f;
}

static inline void advance(float& phase, float inc) {
  phase += inc;
  if (phase >= 1.0f) phase -= 1.0f;
}

void DrumKit::Render(float* out, int n) {
  if (filters_dirty_) UpdateFilters();
  for (int i = 0; i < n; ++i) {
    const float white = noise_.Next();
    float sum = 0.0f;

    if (kick_.amp > kSilent) {
      const float hz = kick_.base_hz * (1.0f + kick_.depth * kick_.penv);
      const float s = sine01(kick_.phase) * kick_.amp;
      advance(kick_.phase, clampf(hz * inv_sr_, 0.0f, 0.45f));
      fade(kick_.penv, kick_.penv_mult);
      fade(kick_.amp, kick_.amp_mult);
      const float drive = 1.2f + kick_.grit * kick_.amp * kick_.inv_level;
      sum += soft_clip(drive * s) * 0.9f;
    }
    if (kick_.click > kSilent) {
      kick_click_bp_.Process(white);
      sum += kick_click_bp_.bp * kick_.click * 1.6f;
      fade(kick_.click, kick_.click_mult);
    }

    if (snare_.body > kSilent || snare_.noise > kSilent) {
      const float hz = snare_.base_hz * (1.0f + 0.3f * snare_.penv);
      const float body = (0.6f * sine01(snare_.phase1) + 0.4f * sine01(snare_.phase2)) * snare_.body;
      advance(snare_.phase1, hz * inv_sr_);
      advance(snare_.phase2, hz * 1.83f * inv_sr_);
      snare_hp_.Process(white);
      // the body is driven a little, so its pitch carries on small speakers
      sum += soft_clip(1.6f * body * snare_.body_level) * 0.8f +
             snare_hp_.hp * snare_.noise * snare_.noise_level;
      fade(snare_.penv, snare_.penv_mult);
      fade(snare_.body, snare_.body_mult);
      fade(snare_.noise, snare_.noise_mult);
    }

    if (tom_.amp > kSilent) {
      const float hz = tom_.base_hz * (1.0f + 0.35f * tom_.penv);
      sum += sine01(tom_.phase) * tom_.amp + white * tom_.stick * 0.3f;
      advance(tom_.phase, clampf(hz * inv_sr_, 0.0f, 0.45f));
      fade(tom_.penv, tom_.penv_mult);
      fade(tom_.amp, tom_.amp_mult);
      fade(tom_.stick, stick_mult_);
    }

    if (rim_.amp > kSilent) {
      const float r = (0.6f * sine01(rim_.phase1) + 0.5f * sine01(rim_.phase2)) * rim_.amp;
      advance(rim_.phase1, 455.0f * inv_sr_);
      advance(rim_.phase2, 1667.0f * inv_sr_);
      sum += soft_clip(2.5f * r) * 0.45f;
      fade(rim_.amp, rim_.amp_mult);
    }

    if (clap_.env > kSilent) {
      clap_bp_.Process(white);
      sum += clap_bp_.bp * clap_.env * clap_.level * 1.3f;
      fade(clap_.env, clap_.env_mult);
      if (clap_.until_burst > 0 && --clap_.until_burst == 0) {
        // a clap is a few hands a few milliseconds apart, then the room
        --clap_.bursts_left;
        if (clap_.bursts_left > 0) {
          clap_.env = 1.0f;
          clap_.until_burst = burst_gap_;
        } else {
          clap_.env = 0.8f;
          clap_.env_mult = clap_.tail_mult;
        }
      }
    }

    if (ch_ > kSilent || oh_ > kSilent) {
      float metal = 0.0f;
      for (int m = 0; m < 6; ++m) {
        float& p = metal_phase_[m];
        const float inc = metal_inc_[m];
        advance(p, inc);
        float half = p + 0.5f;
        if (half >= 1.0f) half -= 1.0f;
        metal += (p < 0.5f ? 1.0f : -1.0f) + poly_blep(p, inc) - poly_blep(half, inc);
      }
      // dark is mostly the metal, bright is mostly hiss
      const float hiss = 0.1f + 0.6f * param_[HAT_TONE];
      hat_bp_.Process(metal * (1.0f / 6.0f) + hiss * white);
      hat_hp_.Process(hat_bp_.bp);
      sum += hat_hp_.hp * (ch_ + oh_) * 1.6f;
      fade(ch_, ch_mult_);
      fade(oh_, oh_choked_ ? choke_mult_ : oh_mult_);
    } else {
      ch_ = oh_ = 0.0f;
    }

    // soft_clip can round a hair past 1; the 0.97 keeps the output inside
    out[i] = soft_clip(sum * 0.8f) * 0.97f;
  }
}

}  // namespace oniongine
