// GENERATED COPY of engine/critter_choir.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine critter choir: three little creature voices in one, for the
// CARROTS groovebox. BIG sings low,
// MID in the middle, LIL high. Each critter says a short word on a note:
// one to four syllables of a buzzy voice through two moving vowel filters,
// each syllable starting with a chirp up or down to the note.
//
// CHORUS, each voice copying itself to harmonize:
// each critter gets a copy that sings the same word a touch behind it, with
// its own chirps and vowels, on a harmony the knob picks: off, unison, a
// 3rd, a 5th or an octave up. BARITONE drops every critter an octave and gives them bigger mouths.
//
// Written from scratch for Oniongine.
#pragma once
#include <stdint.h>
#include "voice.h"
#include "dsp.h"

namespace oniongine {

enum Critter { BIG, MID, LIL, NUM_CRITTERS };

enum ChoirParam {
  CH_TUNE,      // the key the choir sings in, two octaves of semitones
  CH_SIZE,      // how big the critters' mouths are: low and round to tiny
  CH_MOOD,      // dark vowels and falling chirps, to bright and rising
  CH_CHATTER,   // syllables in a word, one to four, and how fast they come
  CH_DECAY,     // how long the last syllable of a word hangs on
  CH_BIG,       // the three critters' levels
  CH_MID,
  CH_LIL,
  CH_CHORUS,    // five zones: off, unison, 3rd, 5th, octave
  CH_BARITONE,  // a switch: below 0.5 off, from 0.5 on
  NUM_CHOIR_PARAMS
};

enum ChorusMode { CHORUS_OFF, CHORUS_UNISON, CHORUS_THIRD, CHORUS_FIFTH, CHORUS_OCTAVE,
                  NUM_CHORUS_MODES };

class CritterChoir : public Voice {
 public:
  static constexpr int kNumDegrees = 8;   // the scale the critters sing
  static constexpr int kMaxSyllables = 4;

  void Init(float sample_rate) override;
  int num_params() const override { return NUM_CHOIR_PARAMS; }
  const ParamInfo& param_info(int index) const override;
  void set_param(int index, float value) override;
  float param(int index) const;

  // A Voice's note goes to MID, at that pitch (TUNE and BARITONE do not
  // move it; BARITONE still gives it the bigger mouth).
  void NoteOn(float note, bool accent, bool slide) override;
  void NoteOff() override {}
  void Render(float* out, int n) override;

  // A critter says a word on a degree of the scale (0..7: a minor
  // pentatonic over two octaves from the TUNE key). A new word cuts off
  // the critter's last one (and its copy's); the other two carry on.
  void Sing(Critter critter, int degree);
  void SingNote(Critter critter, float note);

  // The MIDI note a critter sings for a degree, TUNE, BARITONE and its
  // octave in.
  float note_for(Critter critter, int degree) const;
  ChorusMode chorus_mode() const;
  bool baritone() const { return params_[CH_BARITONE] >= 0.5f; }
  // Semitones from a critter's word note up to its copy's, for the chorus
  // mode now. The 3rd and 5th are taken in the natural minor key the
  // pentatonic sits in, so a 3rd is always a real 3rd (3 or 4 semitones).
  float harmony(Critter critter, float note) const;

  uint32_t word_count() const { return words_; }
  uint32_t syllable_count() const { return syllables_; }
  uint32_t copy_word_count() const { return copy_words_; }
  bool singing(Critter critter) const;
  bool copy_singing(Critter critter) const;
  // The note the copy sings (or will, once its delay is up).
  float copy_note(Critter critter) const;

 private:
  struct Mouth {
    bool active = false;
    int syllables_left = 0;   // after the one sounding now
    int32_t syllable = 0;     // samples left in the sounding syllable
    int32_t gap = 0;          // samples left in the gap before the next
    bool tail = false;        // the last syllable is ringing out
    float env = 0.0f;
    float phase = 0.0f;
    float vib = 0.0f;
    float pitch = 60.0f;      // sounding pitch, gliding to target
    float target = 60.0f;
    float word_note = 60.0f;
    float f1 = 500.0f, f2 = 1500.0f;     // formants now
    float f1_to = 500.0f, f2_to = 1500.0f;
    float hz = 261.0f;
    int ctrl = 0;
    Svf bp1, bp2;
    // The word's plan, written as each syllable starts, so the copy can
    // follow it: the syllable's step off the word's note and its length.
    int syl_index = 0;
    float plan_step[kMaxSyllables] = {};
    int32_t plan_len[kMaxSyllables] = {};
  };

  // A critter's copy: a mouth of its own, waiting out its delay first.
  struct Copy {
    Mouth m;
    int32_t wait = 0;         // samples until it starts its word
    int syllables = 0;        // in the word it is about to sing
    float note = 60.0f;
  };

  float key() const;
  void StartSyllable(Critter c);
  void StartCopyWord(Critter c);
  void StartCopySyllable(Critter c);
  void Vowel(Mouth& m, Critter c, Noise& rng);
  float RenderMouth(Mouth& m, Critter c, bool copy);
  float rand01(Noise& r) { return 0.5f + 0.5f * r.Next(); }
  float rand01() { return rand01(rng_); }

  float sr_ = 48000.0f;
  float params_[NUM_CHOIR_PARAMS] = {};
  Mouth mouths_[NUM_CRITTERS];
  Copy copies_[NUM_CRITTERS];
  Noise rng_;
  // The copies' own randomness and breath, so the critters themselves
  // sing exactly as they did before CHORUS, whatever it is set to.
  Noise copy_rng_;
  Noise copy_breath_;
  Noise breath_;
  uint32_t words_ = 0;
  uint32_t syllables_ = 0;
  uint32_t copy_words_ = 0;
  // per-sample coefficients, set in Init and by the knobs
  float attack_ = 0.0f, gap_release_ = 0.0f, tail_mult_ = 0.0f;
  float glide_ = 0.0f, formant_glide_ = 0.0f;
};

}  // namespace oniongine
