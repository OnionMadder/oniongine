// GENERATED COPY of engine/critter_choir.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "critter_choir.h"

namespace oniongine {

static const ParamInfo kParams[NUM_CHOIR_PARAMS] = {
  {"tune", "TUNE", 0.5f},
  {"size", "SIZE", 0.5f},
  {"mood", "MOOD", 0.6f},
  {"chatter", "CHATTER", 0.45f},
  {"decay", "DECAY", 0.35f},
  {"big", "BIG", 0.8f},
  {"mid", "MID", 0.8f},
  {"lil", "LIL", 0.7f},
  {"chorus", "CHORUS", 0.0f},
  {"baritone", "BARITONE", 0.0f},
};

// Minor pentatonic over two octaves, in semitones from the key.
static const float kScale[CritterChoir::kNumDegrees] = {0, 3, 5, 7, 10, 12, 15, 17};
// The natural minor key that pentatonic sits in, for the copies' 3rds and
// 5ths: a 3rd is two steps up it, a 5th four.
static const float kMinor[7] = {0, 2, 3, 5, 7, 8, 10};
// Each critter's octave from the key, and how small its mouth is.
static const float kOctave[NUM_CRITTERS] = {-12.0f, 0.0f, 12.0f};
static const float kMouth[NUM_CRITTERS] = {1.0f, 1.4f, 1.9f};
// BARITONE's bigger mouths. Less than the octave's halving on purpose: a
// deeper singer's vowels drop far less than their pitch does.
static const float kBaritoneMouth = 0.8f;
// Five vowels, dark to bright: oo, oh, ah, eh, ee (F1, F2 in Hz for a
// grown-up mouth; SIZE and the critter shrink it).
static const float kVowelF1[5] = {320.0f, 500.0f, 760.0f, 520.0f, 300.0f};
static const float kVowelF2[5] = {800.0f, 900.0f, 1250.0f, 1850.0f, 2350.0f};
static const int kCtrlEvery = 16;   // samples between pitch and filter updates
static const float kFormantQ = 5.0f;
// The copy: how far behind it sings, how loud, and unison's detune.
static const float kCopyDelay = 0.025f;        // seconds, plus up to...
static const float kCopyDelaySpread = 0.015f;  // ...this much more, each word
static const float kCopyLevel = 0.7f;
static const float kUnisonDetune = 0.1f;       // semitones (10 cents)

void CritterChoir::Init(float sample_rate) {
  sr_ = sample_rate;
  for (int i = 0; i < NUM_CHOIR_PARAMS; ++i) params_[i] = kParams[i].default_value;
  for (int c = 0; c < NUM_CRITTERS; ++c) {
    mouths_[c] = Mouth();
    copies_[c] = Copy();
  }
  rng_ = Noise();
  breath_ = Noise();
  breath_.state = 0x2545f491u;
  copy_rng_ = Noise();
  copy_rng_.state = 0x6c8e9cf5u;
  copy_breath_ = Noise();
  copy_breath_.state = 0x3b9aca07u;
  words_ = 0;
  syllables_ = 0;
  copy_words_ = 0;
  attack_ = one_pole_coef(0.003f, sr_);
  gap_release_ = one_pole_coef(0.006f, sr_);
  glide_ = one_pole_coef(0.025f, sr_ / kCtrlEvery);
  formant_glide_ = one_pole_coef(0.03f, sr_ / kCtrlEvery);
  set_param(CH_DECAY, params_[CH_DECAY]);
}

const ParamInfo& CritterChoir::param_info(int index) const {
  return kParams[index < 0 ? 0 : (index >= NUM_CHOIR_PARAMS ? NUM_CHOIR_PARAMS - 1 : index)];
}

float CritterChoir::param(int index) const {
  return (index >= 0 && index < NUM_CHOIR_PARAMS) ? params_[index] : 0.0f;
}

void CritterChoir::set_param(int index, float value) {
  if (index < 0 || index >= NUM_CHOIR_PARAMS) return;
  params_[index] = clampf(value, 0.0f, 1.0f);
  if (index == CH_DECAY) {
    // 30 ms to 600 ms, even steps to the ear
    const float seconds = 0.03f * exp2f(params_[CH_DECAY] * 4.32f);
    tail_mult_ = decay_mult(seconds, sr_);
  }
}

float CritterChoir::key() const {
  return 45.0f + floorf(params_[CH_TUNE] * 24.0f + 0.5f);   // A2..A4
}

float CritterChoir::note_for(Critter critter, int degree) const {
  if (degree < 0) degree = 0;
  if (degree >= kNumDegrees) degree = kNumDegrees - 1;
  const float note = key() + kOctave[critter] + kScale[degree];
  return baritone() ? note - 12.0f : note;
}

ChorusMode CritterChoir::chorus_mode() const {
  int z = (int)(params_[CH_CHORUS] * (float)NUM_CHORUS_MODES);
  if (z >= NUM_CHORUS_MODES) z = NUM_CHORUS_MODES - 1;
  return (ChorusMode)z;
}

float CritterChoir::harmony(Critter, float note) const {
  const ChorusMode mode = chorus_mode();
  if (mode == CHORUS_OCTAVE) return 12.0f;
  if (mode != CHORUS_THIRD && mode != CHORUS_FIFTH) return 0.0f;
  // where the note sits in the minor key (a note between two of its steps,
  // from a hand-played V/OCT, counts from the step below)
  const float rel = note - key();
  const float pc = rel - 12.0f * floorf(rel / 12.0f);
  int at = 0;
  for (int i = 1; i < 7; ++i)
    if (kMinor[i] <= pc + 0.001f) at = i;
  const int up = at + (mode == CHORUS_THIRD ? 2 : 4);
  return kMinor[up % 7] + 12.0f * (float)(up / 7) - kMinor[at];
}

bool CritterChoir::singing(Critter critter) const {
  return mouths_[critter].active;
}

bool CritterChoir::copy_singing(Critter critter) const {
  const Copy& cp = copies_[critter];
  return cp.m.active || cp.wait > 0;
}

float CritterChoir::copy_note(Critter critter) const { return copies_[critter].note; }

void CritterChoir::Sing(Critter critter, int degree) {
  if (critter < 0 || critter >= NUM_CRITTERS) return;
  SingNote(critter, note_for(critter, degree));
}

void CritterChoir::NoteOn(float note, bool, bool) { SingNote(MID, note); }

void CritterChoir::SingNote(Critter critter, float note) {
  if (critter < 0 || critter >= NUM_CRITTERS) return;
  Mouth& m = mouths_[critter];
  // CHATTER: one to four syllables, sometimes one fewer
  int n = 1 + (int)(params_[CH_CHATTER] * 3.99f);
  if (n > 1 && rand01() < 0.3f) --n;
  m.word_note = note;
  m.syllables_left = n - 1;
  m.syl_index = 0;
  if (!m.active) {
    m.pitch = note;
    m.phase = 0.0f;
    m.bp1.Reset();
    m.bp2.Reset();
  }
  m.active = true;
  ++words_;
  StartSyllable(critter);

  // The copy finishes the word it is on and sings this one a touch behind.
  Copy& cp = copies_[critter];
  if (cp.m.active) cp.m.syllables_left = 0;
  const ChorusMode mode = chorus_mode();
  if (mode == CHORUS_OFF) {
    cp.wait = 0;
    return;
  }
  cp.syllables = n;
  cp.note = note + harmony(critter, note) + (mode == CHORUS_UNISON ? kUnisonDetune : 0.0f);
  cp.wait = (int32_t)((kCopyDelay + kCopyDelaySpread * rand01(copy_rng_)) * sr_);
  if (cp.wait < 1) cp.wait = 1;
}

// A syllable's vowel and the chirp into its note, near the MOOD.
void CritterChoir::Vowel(Mouth& m, Critter c, Noise& rng) {
  const float mood = params_[CH_MOOD];
  // a chirp into the note: from below when bright, from above when dark
  const float chirp = (0.5f - mood) * 14.0f + (rand01(rng) - 0.5f) * 4.0f;
  m.pitch = m.target + chirp;
  // a vowel near the mood, never quite the same twice
  int v = (int)floorf(mood * 4.0f + (rand01(rng) - 0.5f) * 3.0f + 0.5f);
  v = v < 0 ? 0 : (v > 4 ? 4 : v);
  float mouth = kMouth[c] * (0.75f + params_[CH_SIZE] * 0.85f);
  if (baritone()) mouth *= kBaritoneMouth;
  m.f1_to = kVowelF1[v] * mouth;
  m.f2_to = kVowelF2[v] * mouth;
  if (m.env < 0.05f) {   // a fresh word starts on its vowel, not a glide
    m.f1 = m.f1_to;
    m.f2 = m.f2_to;
  }
}

void CritterChoir::StartSyllable(Critter c) {
  Mouth& m = mouths_[c];
  const float chatter = params_[CH_CHATTER];
  // the last syllable lands on the word's note; the others wander a little
  float step = 0.0f;
  if (m.syllables_left > 0) {
    const float r = rand01();
    step = r < 0.4f ? 0.0f : (r < 0.7f ? 2.0f : (r < 0.9f ? -3.0f : 5.0f));
  }
  m.target = m.word_note + step;
  Vowel(m, c, rng_);
  const float seconds = 0.11f - chatter * 0.06f;
  m.syllable = (int32_t)(seconds * (0.85f + 0.3f * rand01()) * sr_);
  if (m.syl_index < kMaxSyllables) {
    m.plan_step[m.syl_index] = step;
    m.plan_len[m.syl_index] = m.syllable;
  }
  ++m.syl_index;
  m.gap = 0;
  m.tail = false;
  m.ctrl = 0;
  ++syllables_;
}

void CritterChoir::StartCopyWord(Critter c) {
  Copy& cp = copies_[c];
  Mouth& m = cp.m;
  m.word_note = cp.note;
  m.syllables_left = cp.syllables - 1;
  m.syl_index = 0;
  if (!m.active) {
    m.pitch = cp.note;
    m.phase = 0.37f;   // not in step with the critter it copies
    m.bp1.Reset();
    m.bp2.Reset();
  }
  m.active = true;
  ++copy_words_;
  StartCopySyllable(c);
}

// The copy's syllable follows the critter's plan (the same step off the
// word's note and the same length), with a chirp and a vowel of its own.
void CritterChoir::StartCopySyllable(Critter c) {
  Mouth& m = copies_[c].m;
  const Mouth& lead = mouths_[c];
  const int i = m.syl_index;
  const bool planned = i < lead.syl_index && i < kMaxSyllables;
  const float step = planned ? lead.plan_step[i] : 0.0f;
  m.target = m.word_note + step;
  Vowel(m, c, copy_rng_);
  m.syllable = planned ? lead.plan_len[i]
                       : (int32_t)((0.11f - params_[CH_CHATTER] * 0.06f) * sr_);
  ++m.syl_index;
  m.gap = 0;
  m.tail = false;
  m.ctrl = 0;
}

float CritterChoir::RenderMouth(Mouth& m, Critter c, bool copy) {
  if (!m.active) return 0.0f;

  // the word's shape: syllables, gaps between them, the last one's tail
  if (m.syllable > 0) {
    m.env += (1.0f - m.env) * attack_;
    if (--m.syllable == 0) {
      if (m.syllables_left > 0) {
        m.gap = (int32_t)((0.03f - params_[CH_CHATTER] * 0.015f) * sr_);
      } else {
        m.tail = true;
      }
    }
  } else if (m.gap > 0) {
    m.env -= m.env * gap_release_;
    if (--m.gap == 0) {
      if (m.syllables_left > 0) {
        --m.syllables_left;
        if (copy) StartCopySyllable(c); else StartSyllable(c);
      } else {
        m.tail = true;   // a copy told to finish while between syllables
      }
    }
  } else {
    m.env *= tail_mult_;
    if (m.env < 0.0005f) {
      m.active = false;
      m.env = 0.0f;
      return 0.0f;
    }
  }

  // pitch and vowel move at control rate
  if (m.ctrl-- <= 0) {
    m.ctrl = kCtrlEvery - 1;
    m.pitch += (m.target - m.pitch) * glide_;
    m.f1 += (m.f1_to - m.f1) * formant_glide_;
    m.f2 += (m.f2_to - m.f2) * formant_glide_;
    // a copy's vibrato runs a little faster, so the two never lock
    m.vib += (5.5f + 1.5f * c) * (copy ? 1.13f : 1.0f) * kCtrlEvery / sr_;
    if (m.vib >= 1.0f) m.vib -= 1.0f;
    m.hz = note_to_hz(m.pitch + 0.15f * sine01(m.vib));
    m.bp1.Set(m.f1, kFormantQ, sr_);
    m.bp2.Set(m.f2, kFormantQ, sr_);
  }

  // a buzzy band-limited saw with a little breath, through two vowels
  const float dt = m.hz / sr_;
  m.phase += dt;
  if (m.phase >= 1.0f) m.phase -= 1.0f;
  float src = 2.0f * m.phase - 1.0f - poly_blep(m.phase, dt);
  src += 0.08f * (copy ? copy_breath_.Next() : breath_.Next());
  m.bp1.Process(src);
  m.bp2.Process(src);
  const float k = 1.0f / kFormantQ;   // brings each band's peak back to 1
  // The saw's harmonics fall off going up, so a high second band ("ee")
  // would catch only a faint one and every vowel would sound alike. Its
  // gain rises with its frequency to put that back, the way a real voice's
  // "ee" rings out.
  const float g2 = 0.7f * clampf(m.f2 * (1.0f / 1000.0f), 0.6f, 4.0f);
  return (m.bp1.bp * k + g2 * m.bp2.bp * k) * m.env;
}

void CritterChoir::Render(float* out, int n) {
  const float lv[NUM_CRITTERS] = {params_[CH_BIG], params_[CH_MID], params_[CH_LIL]};
  for (int i = 0; i < n; ++i) {
    float sum = 0.0f;
    for (int c = 0; c < NUM_CRITTERS; ++c) {
      Copy& cp = copies_[c];
      if (cp.wait > 0 && --cp.wait == 0) StartCopyWord((Critter)c);
      float s = RenderMouth(mouths_[c], (Critter)c, false);
      if (cp.m.active) s += kCopyLevel * RenderMouth(cp.m, (Critter)c, true);
      sum += lv[c] * s;
    }
    out[i] = soft_clip(sum * 1.6f) * 0.97f;
  }
}

}  // namespace oniongine
