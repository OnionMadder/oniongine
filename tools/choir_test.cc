// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine native critter choir test (CARROTS): each critter alone and in
// tune, CHATTER's syllables, DECAY, MOOD and SIZE moving the vowels, the
// level knobs, every knob at its ends, the choir sequencer's timing (own
// tempo, swing, outside clock, cue on the one, RESET, editing the cued
// groove), the grooves and ROLL, BARITONE, CHORUS (its zones, harmonies,
// delay and pitch), and speed. Writes a WAV of the grooves and one of the
// chorus and baritone settings in turn.
//
//   g++ -O2 -std=c++17 -Wall -Wextra -Wdouble-promotion -Iengine engine/critter_choir.cc engine/choir_sequencer.cc tools/choir_test.cc -o choir_test
//   ./choir_test choir.wav chorus.wav
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <chrono>
#include <vector>
#include "critter_choir.h"
#include "choir_sequencer.h"

using namespace oniongine;

static const float kSr = 48000.0f;
static int failures = 0;
static const char* kName[NUM_CRITTERS] = {"BIG", "MID", "LIL"};

static void check(bool ok, const char* what) {
  printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
}

static void write_wav(const char* path, const std::vector<float>& s) {
  FILE* f = fopen(path, "wb");
  if (!f) { perror(path); exit(1); }
  const uint32_t n = s.size(), data = n * 2, rate = kSr;
  auto u32 = [&](uint32_t v) { fwrite(&v, 4, 1, f); };
  auto u16 = [&](uint16_t v) { fwrite(&v, 2, 1, f); };
  fwrite("RIFF", 1, 4, f); u32(36 + data); fwrite("WAVEfmt ", 1, 8, f);
  u32(16); u16(1); u16(1); u32(rate); u32(rate * 2); u16(2); u16(16);
  fwrite("data", 1, 4, f); u32(data);
  for (float x : s) {
    float c = x < -1 ? -1 : (x > 1 ? 1 : x);
    int16_t v = (int16_t)lrintf(c * 32767.0f);
    fwrite(&v, 2, 1, f);
  }
  fclose(f);
}

static std::vector<float> render(CritterChoir& k, float seconds) {
  std::vector<float> v((size_t)(seconds * kSr));
  for (size_t i = 0; i < v.size(); i += 32) {
    const int m = v.size() - i < 32 ? (int)(v.size() - i) : 32;
    k.Render(&v[i], m);
  }
  return v;
}

static float peak_of(const std::vector<float>& v, size_t a, size_t b) {
  float p = 0;
  for (size_t i = a; i < b && i < v.size(); ++i) p = fmaxf(p, fabsf(v[i]));
  return p;
}

static float rms_of(const std::vector<float>& v, size_t a, size_t b) {
  double s = 0;
  size_t n = 0;
  for (size_t i = a; i < b && i < v.size(); ++i, ++n) s += (double)v[i] * v[i];
  return n ? (float)sqrt(s / n) : 0.0f;
}

static bool all_finite(const std::vector<float>& v) {
  for (float x : v) if (!isfinite(x)) return false;
  return true;
}

// Fundamental by autocorrelation: the shortest lag within 8% of the best.
static float measure_hz(const std::vector<float>& v, size_t a, size_t b) {
  const int lo = (int)(kSr / 1200), hi = (int)(kSr / 40);
  std::vector<double> r(hi + 1, 0.0);
  double best = 0;
  for (int lag = lo; lag <= hi; ++lag) {
    double s = 0;
    for (size_t i = a; i + lag < b; ++i) s += (double)v[i] * v[i + lag];
    r[lag] = s;
    if (s > best) best = s;
  }
  for (int lag = lo + 1; lag < hi; ++lag)
    if (r[lag] >= 0.92 * best && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) {
      // parabolic peak for a fraction of a sample
      const double d = (r[lag - 1] - r[lag + 1]) / (2.0 * (r[lag - 1] - 2 * r[lag] + r[lag + 1]));
      return kSr / (float)(lag + d);
    }
  return 0.0f;
}

// Brightness: the share of energy above 1500 Hz (a 2-pole highpass). An
// "ee" puts its second vowel band (F2) up there and an "oo" does not, so
// this follows the vowel, not the pitch.
static float brightness(const std::vector<float>& v, size_t a, size_t b) {
  Svf hp;
  hp.Set(1500.0f, 0.707f, kSr);
  double hi = 0, all = 0;
  for (size_t i = 0; i < b && i < v.size(); ++i) {
    hp.Process(v[i]);
    if (i >= a) { hi += (double)hp.hp * hp.hp; all += (double)v[i] * v[i]; }
  }
  return all > 0 ? (float)(hi / all) : 0.0f;
}

// Seconds until the critter has finished its word.
static float word_seconds(CritterChoir& k, Critter c) {
  float x;
  long i = 0;
  while (k.singing(c) && i < (long)(10 * kSr)) { k.Render(&x, 1); ++i; }
  return i / kSr;
}

static void defaults(CritterChoir& k) { k.Init(kSr); }

// Plays a sequencer one sample at a time and lists the samples steps start on.
static std::vector<long> step_samples(ChoirSequencer& seq, CritterChoir& k, long samples,
                                      const std::vector<long>& clocks = {},
                                      const std::vector<long>& resets = {}) {
  std::vector<long> at;
  float x;
  size_t c = 0, r = 0;
  for (long i = 0; i < samples; ++i) {
    while (c < clocks.size() && clocks[c] == i) { seq.Clock(); ++c; }
    while (r < resets.size() && resets[r] == i) { seq.Reset(); ++r; }
    const uint32_t before = seq.step_count();
    seq.Process(k, &x, 1);
    if (seq.step_count() != before) at.push_back(i);
  }
  return at;
}

static void print_list(const char* name, const std::vector<long>& v) {
  printf("%s:", name);
  for (long x : v) printf(" %ld", x);
  printf("\n");
}

static bool same(const std::vector<long>& a, const std::vector<long>& b) { return a == b; }

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "oniongine_choir.wav";
  static CritterChoir k;
  static ChoirSequencer seq;
  char what[200];

  // 1. Each critter alone at the default knobs: finite, audible, inside
  // -1..1, and finished within 2 s.
  for (int c = 0; c < NUM_CRITTERS; ++c) {
    defaults(k);
    k.Sing((Critter)c, 0);
    std::vector<float> v = render(k, 2.0f);
    const float pk = peak_of(v, 0, v.size());
    const float r = rms_of(v, 0, (size_t)(0.2f * kSr));
    printf("%s peak %.3f, rms of first 200 ms %.3f\n", kName[c], pk, r);
    snprintf(what, sizeof what, "%s alone: finite, peak inside 0.1..1, done by 2 s", kName[c]);
    check(all_finite(v) && pk > 0.1f && pk <= 1.0f && !k.singing((Critter)c), what);
  }

  // 2. In tune: one long syllable, measured on the held tail after the
  // chirp has settled. TUNE default puts the key on A3 (57): BIG an octave
  // down, LIL an octave up; degree 3 is a fifth above.
  {
    const int degrees[2] = {0, 3};
    for (int c = 0; c < NUM_CRITTERS; ++c)
      for (int d : degrees) {
        defaults(k);
        k.set_param(CH_CHATTER, 0.0f);
        k.set_param(CH_DECAY, 1.0f);
        k.set_param(CH_MOOD, 0.5f);
        k.Sing((Critter)c, d);
        std::vector<float> v = render(k, 0.5f);
        const float want = note_to_hz(k.note_for((Critter)c, d));
        const float got = measure_hz(v, (size_t)(0.15f * kSr), (size_t)(0.35f * kSr));
        const float cents = 1200.0f * log2f(got / want);
        printf("%s degree %d: want %.2f Hz, got %.2f Hz (%+.1f cents)\n", kName[c], d, want, got, cents);
        snprintf(what, sizeof what, "%s degree %d within 20 cents", kName[c], d);
        check(fabsf(cents) < 20.0f, what);
      }
    defaults(k);
    // absolute, so a wrong octave table cannot hide behind note_for
    const bool octaves = note_to_hz(k.note_for(BIG, 0)) == 110.0f &&
                         note_to_hz(k.note_for(MID, 0)) == 220.0f &&
                         note_to_hz(k.note_for(LIL, 0)) == 440.0f;
    check(octaves, "default key: BIG 110 Hz, MID 220 Hz, LIL 440 Hz");
    k.set_param(CH_TUNE, 0.0f);
    const float lo = k.note_for(MID, 0);
    k.set_param(CH_TUNE, 1.0f);
    const float hi = k.note_for(MID, 0);
    k.set_param(CH_TUNE, 0.52f);
    const float mid = k.note_for(MID, 0);
    printf("TUNE ends: MID key %.1f .. %.1f, at 0.52 %.1f\n", lo, hi, mid);
    check(lo == 45.0f && hi == 69.0f && mid == floorf(mid), "TUNE covers two octaves in whole semitones");
  }

  // 3. CHATTER: one syllable at 0, three or four at 1, over many words.
  {
    int min1 = 99, max1 = 0, min4 = 99, max4 = 0;
    defaults(k);
    for (int w = 0; w < 40; ++w) {
      k.set_param(CH_CHATTER, 0.0f);
      uint32_t s0 = k.syllable_count();
      k.Sing(MID, 2);
      word_seconds(k, MID);
      int n = (int)(k.syllable_count() - s0);
      min1 = n < min1 ? n : min1; max1 = n > max1 ? n : max1;
      k.set_param(CH_CHATTER, 1.0f);
      s0 = k.syllable_count();
      k.Sing(MID, 2);
      word_seconds(k, MID);
      n = (int)(k.syllable_count() - s0);
      min4 = n < min4 ? n : min4; max4 = n > max4 ? n : max4;
    }
    printf("CHATTER 0: %d..%d syllables, CHATTER 1: %d..%d\n", min1, max1, min4, max4);
    check(min1 == 1 && max1 == 1, "CHATTER at 0 says one syllable");
    check(min4 == 3 && max4 == 4, "CHATTER at 1 says three or four");
  }

  // 4. DECAY: the word hangs on longer with the knob up.
  {
    defaults(k);
    k.set_param(CH_CHATTER, 0.0f);
    k.set_param(CH_DECAY, 0.0f);
    k.Sing(MID, 0);
    const float short_s = word_seconds(k, MID);
    k.set_param(CH_DECAY, 1.0f);
    k.Sing(MID, 0);
    const float long_s = word_seconds(k, MID);
    printf("DECAY: word %.3f s at 0, %.3f s at 1\n", short_s, long_s);
    check(short_s < 0.4f && long_s > 1.5f && long_s < 6.0f, "DECAY 0 is short, DECAY 1 hangs on");
  }

  // 5. MOOD and SIZE move the vowels: brighter (more crossings a second)
  // with the knob up, averaged over words so one vowel pick cannot decide.
  {
    float bright[2][2] = {};
    for (int knob = 0; knob < 2; ++knob)
      for (int end = 0; end < 2; ++end) {
        defaults(k);
        k.set_param(CH_CHATTER, 0.0f);
        k.set_param(knob ? CH_SIZE : CH_MOOD, (float)end);
        float sum = 0;
        for (int w = 0; w < 12; ++w) {
          k.Sing(MID, 0);
          std::vector<float> v = render(k, 0.2f);
          sum += brightness(v, (size_t)(0.03f * kSr), (size_t)(0.09f * kSr));
          word_seconds(k, MID);
        }
        bright[knob][end] = sum / 12;
      }
    printf("brightness: MOOD %.3f -> %.3f, SIZE %.3f -> %.3f\n", bright[0][0], bright[0][1],
           bright[1][0], bright[1][1]);
    check(bright[0][1] > 2.0f * bright[0][0], "MOOD up brightens the vowels");
    check(bright[1][1] > 2.0f * bright[1][0], "SIZE up makes smaller, brighter mouths");
  }

  // 6. The level knobs: a critter at 0 is silent, the others unaffected.
  for (int c = 0; c < NUM_CRITTERS; ++c) {
    defaults(k);
    k.set_param(CH_BIG + c, 0.0f);
    k.Sing((Critter)c, 0);
    std::vector<float> v = render(k, 0.3f);
    defaults(k);
    k.set_param(CH_BIG + c, 0.0f);
    k.Sing((Critter)((c + 1) % NUM_CRITTERS), 0);
    std::vector<float> w = render(k, 0.3f);
    snprintf(what, sizeof what, "%s level at 0 silences %s only", kName[c], kName[c]);
    check(peak_of(v, 0, v.size()) == 0.0f && peak_of(w, 0, w.size()) > 0.1f, what);
  }

  // 7. Every knob at 0, then at 1, all three critters singing over each
  // other again and again: bounded and finite, and quiet in the end.
  for (int end = 0; end < 2; ++end) {
    defaults(k);
    for (int p = 0; p < NUM_CHOIR_PARAMS; ++p) k.set_param(p, (float)end);
    std::vector<float> v;
    for (int r = 0; r < 12; ++r) {
      for (int c = 0; c < NUM_CRITTERS; ++c) k.Sing((Critter)c, (r * 3 + c) % 8);
      std::vector<float> part = render(k, 0.07f);
      v.insert(v.end(), part.begin(), part.end());
    }
    std::vector<float> tail = render(k, 8.0f);
    const float pk = fmaxf(peak_of(v, 0, v.size()), peak_of(tail, 0, tail.size()));
    const float late = peak_of(tail, (size_t)(7.0f * kSr), tail.size());
    printf("all knobs at %d: peak %.6f, last second %.6f\n", end, pk, late);
    snprintf(what, sizeof what, "all knobs at %d: finite, peak <= 1, silent after", end);
    check(all_finite(v) && all_finite(tail) && pk <= 1.0f && late == 0.0f, what);
  }

  // 8. The sequencer on its own tempo: 120 BPM is 6000 samples a 16th.
  ChoirGroove g;
  FactoryGroove(0, &g);
  {
    defaults(k);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.Cue(g);
    seq.Start();
    std::vector<long> at = step_samples(seq, k, 36001);
    print_list("own tempo steps", at);
    check(same(at, {0, 6000, 12000, 18000, 24000, 30000, 36000}), "steps every 6000 samples at 120 BPM");
  }

  // 9. Swing at full: pairs split 2:1 (8000 then 4000), still 12000 a pair.
  {
    defaults(k);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.set_swing(1.0f);
    seq.Cue(g);
    seq.Start();
    std::vector<long> at = step_samples(seq, k, 36001);
    print_list("full swing steps", at);
    check(same(at, {0, 8000, 12000, 20000, 24000, 32000, 36000}), "full swing splits each pair 2:1");
  }

  // 10. The words land on the steps the groove says, block size or not:
  // rendering in blocks of 1, 37 and 128 gives the same samples.
  {
    std::vector<float> outs[3];
    const int blocks[3] = {1, 37, 128};
    for (int b = 0; b < 3; ++b) {
      defaults(k);
      seq.Init(kSr);
      seq.set_bpm(132.0f);
      seq.set_swing(0.4f);
      seq.Cue(g);
      seq.Start();
      outs[b].resize((size_t)(3 * kSr));
      for (size_t i = 0; i < outs[b].size(); i += blocks[b]) {
        const int m = outs[b].size() - i < (size_t)blocks[b] ? (int)(outs[b].size() - i) : blocks[b];
        seq.Process(k, &outs[b][i], m);
      }
    }
    check(outs[0] == outs[1] && outs[0] == outs[2], "blocks of 1, 37 and 128 render the same samples");
    // words: BIG on 0, 8, 12 in groove 0, MID 2, 4, 8, 10, LIL 4, 6, 12, 14
    defaults(k);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.Cue(g);
    seq.Start();
    float x;
    std::vector<long> words;
    for (long i = 0; i < 16 * 6000; ++i) {
      const uint32_t before = k.word_count();
      seq.Process(k, &x, 1);
      for (uint32_t n = before; n < k.word_count(); ++n) words.push_back(i / 6000);
    }
    print_list("steps with words (one entry per word)", words);
    check(same(words, {0, 2, 4, 4, 6, 8, 8, 10, 12, 12, 14}), "groove 0 sings its 11 words on its steps");
  }

  // 10b. SWING on an outside clock: each odd 16th is
  // held back from its pulse by a third of the gap at full swing, which is
  // exactly where the own clock puts it at the same tempo.
  {
    auto fresh = [&](float swing) {
      defaults(k);
      seq.Init(kSr);
      seq.Cue(g);
      seq.set_swing(swing);
      seq.set_external_clock(true);
      seq.Start();
    };
    std::vector<long> own;
    {
      defaults(k);
      seq.Init(kSr);
      seq.Cue(g);
      seq.set_bpm(120.0f);
      seq.set_swing(1.0f);
      seq.Start();
      own = step_samples(seq, k, 40000);
    }
    fresh(1.0f);
    std::vector<long> at = step_samples(seq, k, 40000, {0, 6000, 12000, 18000, 24000, 30000, 36000});
    print_list("swung clock", at);
    check(at == own && at == std::vector<long>({0, 8000, 12000, 20000, 24000, 32000, 36000}),
          "full swing on an outside clock lands where the own clock's does");
    fresh(0.5f);
    check(step_samples(seq, k, 20000, {0, 6000, 12000, 18000}) == std::vector<long>({0, 7000, 12000, 19000}),
          "half swing on an outside clock: 7000 + 5000 samples");
    fresh(1.0f);
    at = step_samples(seq, k, 70000, {0, 6000, 12000, 60000, 66000});
    print_list("a clock that pauses", at);
    check(at == std::vector<long>({0, 8000, 12000, 62000, 66000}), "a pause in the clock does not stretch the swing");
    fresh(1.0f);
    at = step_samples(seq, k, 30000, {0, 6000, 12000, 18000, 19000, 20000});
    print_list("a clock that jumps ahead", at);
    // 19000 plays two: the held step and the pulse's own
    check(at == std::vector<long>({0, 8000, 12000, 19000, 20333}) && seq.step_count() == 6, "a clock that speeds up never loses a held step");
    // the same in blocks of 32, as the module runs, with the pulses between blocks
    std::vector<float> one(48000), blocks(48000);
    for (int pass = 0; pass < 2; ++pass) {
      fresh(0.7f);
      std::vector<float>& v = pass ? blocks : one;
      for (long i = 0; i < 48000; i += 32) {
        if (i % 6016 == 0) seq.Clock();
        if (pass) seq.Process(k, &v[i], 32);
        else for (int j = 0; j < 32; ++j) seq.Process(k, &v[i + j], 1);
      }
    }
    check(one == blocks, "swung outside clock: block size does not change a sample");
    // RESET while a step is held: that step still plays, then step 1
    fresh(1.0f);
    float x;
    std::vector<int> order;
    uint32_t seen = 0;
    for (long i = 0; i < 26000; ++i) {
      if (i % 6000 == 0) seq.Clock();
      if (i == 7000) seq.Reset();
      seq.Process(k, &x, 1);
      if (seq.step_count() != seen) {
        seen = seq.step_count();
        order.push_back(seq.current_step());
      }
    }
    check(order == std::vector<int>({0, 1, 0, 1, 2}), "RESET while SWING holds a step: that step, then step 1");
  }

  // 11. Outside clock: a step on each pulse, on the sample after it.
  {
    defaults(k);
    seq.Init(kSr);
    seq.set_external_clock(true);
    seq.Cue(g);
    seq.Start();
    std::vector<long> at = step_samples(seq, k, 30000, {100, 7000, 7001, 20000});
    print_list("outside clock steps", at);
    check(same(at, {100, 7000, 7001, 20000}), "a step on each outside pulse");
  }

  // 12. Cue lands on the one; RESET sends the next step back to step 1.
  {
    defaults(k);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.Cue(g);
    seq.Start();
    float x;
    for (long i = 0; i < 3 * 6000 + 10; ++i) seq.Process(k, &x, 1);   // in step 3
    ChoirGroove other;
    FactoryGroove(3, &other);
    seq.Cue(other);
    const bool waits = seq.cued() && seq.groove().hits[MID] == g.hits[MID];
    seq.set_next_hit(LIL, 1, true);                  // an edit to the cued one
    const bool edit_cued = (seq.next_groove().hits[LIL] >> 1) & 1;
    const bool playing_untouched = !((seq.groove().hits[LIL] >> 1) & 1);
    long switched = -1;
    for (long i = 3 * 6000 + 10; i < 20 * 6000; ++i) {
      seq.Process(k, &x, 1);
      if (switched < 0 && !seq.cued()) switched = i;
    }
    printf("cue switched at sample %ld (the one is at %d)\n", switched, 16 * 6000);
    check(waits && switched == 16 * 6000, "a cued groove waits for the one");
    check(edit_cued && playing_untouched && ((seq.groove().hits[LIL] >> 1) & 1),
          "an edit while cued lands in the cued groove");

    defaults(k);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.Cue(g);
    seq.Start();
    std::vector<long> at;
    std::vector<int> which;
    for (long i = 0; i < 9 * 6000; ++i) {
      if (i == 3 * 6000 + 500) seq.Reset();
      const uint32_t before = seq.step_count();
      seq.Process(k, &x, 1);
      if (seq.step_count() != before) which.push_back(seq.current_step());
    }
    printf("steps around a RESET:");
    for (int s : which) printf(" %d", s);
    printf("\n");
    check(which.size() >= 6 && which[3] == 3 && which[4] == 0 && which[5] == 1,
          "RESET: the next step is step 1, on time");
  }

  // 13. The grooves: all start with BIG on the one, every critter sings,
  // names are there and differ. ROLL: same seed, same groove.
  {
    bool ok = true;
    for (int i = 0; i < kNumFactoryGrooves; ++i) {
      ChoirGroove a;
      FactoryGroove(i, &a);
      int words = 0;
      for (int c = 0; c < NUM_CRITTERS; ++c) {
        if (!a.hits[c]) ok = false;
        words += __builtin_popcount(a.hits[c]);
        for (int s = 0; s < 16; ++s) if (a.degree[c][s] > 7) ok = false;
      }
      if (!(a.hits[BIG] & 1u) || a.length != 16 || !factory_groove_name(i)[0]) ok = false;
      for (int j = 0; j < i; ++j)
        if (!strcmp(factory_groove_name(i), factory_groove_name(j))) ok = false;
      printf("groove %d %-16s %2d words\n", i + 1, factory_groove_name(i), words);
    }
    check(ok, "8 grooves: BIG on the one, every critter sings, names differ");
    ChoirGroove a, b, c;
    RollGroove(1234, &a);
    RollGroove(1234, &b);
    RollGroove(99, &c);
    const bool same_seed = !memcmp(&a, &b, sizeof a);
    const bool diff_seed = memcmp(&a, &c, sizeof a) != 0;
    bool sane = true;
    for (uint32_t s = 1; s < 200; ++s) {
      ChoirGroove r;
      RollGroove(s * 2654435761u, &r);
      if (!(r.hits[BIG] & 1u) || r.degree[BIG][0] != 0) sane = false;
      for (int cc = 0; cc < NUM_CRITTERS; ++cc)
        for (int st = 0; st < 16; ++st) if (r.degree[cc][st] > 7) sane = false;
    }
    check(same_seed && diff_seed && sane, "ROLL: same seed same groove, BIG on the one, degrees in range");
  }

  // 15. BARITONE: the whole choir an octave down, in tune, with bigger
  // (darker) mouths; the switch flips at 0.5.
  {
    defaults(k);
    bool down = true;
    for (int c = 0; c < NUM_CRITTERS; ++c)
      for (int d = 0; d < 8; ++d) {
        k.set_param(CH_BARITONE, 0.0f);
        const float up = k.note_for((Critter)c, d);
        k.set_param(CH_BARITONE, 1.0f);
        if (k.note_for((Critter)c, d) != up - 12.0f) down = false;
      }
    check(down, "BARITONE: every critter, every degree, exactly an octave down");
    k.set_param(CH_BARITONE, 1.0f);
    const bool absolute = note_to_hz(k.note_for(BIG, 0)) == 55.0f &&
                          note_to_hz(k.note_for(MID, 0)) == 110.0f &&
                          note_to_hz(k.note_for(LIL, 0)) == 220.0f;
    check(absolute, "BARITONE default key: BIG 55 Hz, MID 110 Hz, LIL 220 Hz");
    k.set_param(CH_BARITONE, 0.49f);
    const bool off = !k.baritone();
    k.set_param(CH_BARITONE, 0.5f);
    check(off && k.baritone(), "BARITONE is off below 0.5 and on from 0.5");
    for (int c = 0; c < NUM_CRITTERS; ++c) {
      defaults(k);
      k.set_param(CH_BARITONE, 1.0f);
      k.set_param(CH_CHATTER, 0.0f);
      k.set_param(CH_DECAY, 1.0f);
      k.set_param(CH_MOOD, 0.5f);
      k.Sing((Critter)c, 3);
      std::vector<float> v = render(k, 0.5f);
      const float want = note_to_hz(k.note_for((Critter)c, 3));
      const float got = measure_hz(v, (size_t)(0.15f * kSr), (size_t)(0.35f * kSr));
      const float cents = 1200.0f * log2f(got / want);
      printf("BARITONE %s degree 3: want %.2f Hz, got %.2f Hz (%+.1f cents)\n", kName[c], want, got, cents);
      snprintf(what, sizeof what, "BARITONE %s sings in tune", kName[c]);
      check(fabsf(cents) < 20.0f, what);
    }
    // Bigger mouths: the vowel bands themselves drop. Measured with the
    // pitch held still (NoteOn, which BARITONE does not move), so this sees
    // the mouths and not the octave.
    float bright[2] = {};
    for (int on = 0; on < 2; ++on) {
      defaults(k);
      k.set_param(CH_CHATTER, 0.0f);
      k.set_param(CH_BARITONE, (float)on);
      float sum = 0;
      for (int w = 0; w < 12; ++w) {
        k.NoteOn(57.0f, false, false);
        std::vector<float> v = render(k, 0.2f);
        sum += brightness(v, (size_t)(0.03f * kSr), (size_t)(0.09f * kSr));
        word_seconds(k, MID);
      }
      bright[on] = sum / 12;
    }
    printf("BARITONE mouths, same note: brightness %.3f off, %.3f on\n", bright[0], bright[1]);
    check(bright[1] < 0.8f * bright[0], "BARITONE gives the critters bigger, darker mouths");
  }

  // 16. CHORUS: five zones, off at 0 and octave at 1.
  {
    defaults(k);
    const float at[7] = {0.0f, 0.1f, 0.3f, 0.5f, 0.7f, 0.9f, 1.0f};
    const int want[7] = {CHORUS_OFF, CHORUS_OFF, CHORUS_UNISON, CHORUS_THIRD, CHORUS_FIFTH,
                         CHORUS_OCTAVE, CHORUS_OCTAVE};
    bool ok = true;
    for (int i = 0; i < 7; ++i) {
      k.set_param(CH_CHORUS, at[i]);
      if (k.chorus_mode() != want[i]) ok = false;
    }
    check(ok, "CHORUS zones: off, unison, 3rd, 5th, octave");
  }

  // 17. The copies' harmonies, as notes: unison 10 cents up, the octave 12
  // semitones, the 5th always a true 5th on the scale's notes, the 3rd a
  // real 3rd in the minor key (minor on A, C... as the table says), for
  // every critter, degree and key, and with BARITONE.
  {
    // the 3rd above each degree of the pentatonic, in semitones (A minor:
    // A-C, C-E, D-F, E-G, G-B, and again an octave up)
    const float third[8] = {3, 4, 3, 3, 4, 3, 4, 3};
    const float tunes[3] = {0.0f, 0.5f, 0.83f};
    bool uni = true, thi = true, fif = true, oct = true, cut = true;
    for (int bari = 0; bari < 2; ++bari)
      for (float t : tunes)
        for (int c = 0; c < NUM_CRITTERS; ++c)
          for (int d = 0; d < 8; ++d) {
            defaults(k);
            k.set_param(CH_TUNE, t);
            k.set_param(CH_BARITONE, (float)bari);
            const float note = k.note_for((Critter)c, d);
            k.set_param(CH_CHORUS, 0.3f);
            k.Sing((Critter)c, d);
            if (fabsf(k.copy_note((Critter)c) - (note + 0.1f)) > 1e-4f) uni = false;
            k.set_param(CH_CHORUS, 0.5f);
            k.Sing((Critter)c, d);
            if (k.copy_note((Critter)c) != note + third[d]) thi = false;
            k.set_param(CH_CHORUS, 0.7f);
            k.Sing((Critter)c, d);
            if (k.copy_note((Critter)c) != note + 7.0f) fif = false;
            k.set_param(CH_CHORUS, 0.9f);
            k.Sing((Critter)c, d);
            if (k.copy_note((Critter)c) != note + 12.0f) oct = false;
            // CHORUS off: the next word has no copy
            k.set_param(CH_CHORUS, 0.0f);
            std::vector<float> v = render(k, 0.1f);
            k.Sing((Critter)c, d);
            const uint32_t before = k.copy_word_count();
            v = render(k, 0.1f);
            if (k.copy_word_count() != before) cut = false;
          }
    check(uni, "CHORUS unison: the copy sings the same note, 10 cents up");
    check(thi, "CHORUS 3rd: a real 3rd in the minor key, every degree, key and critter");
    check(fif, "CHORUS 5th: a true 5th above every note of the scale");
    check(oct, "CHORUS octave: 12 semitones up");
    check(cut, "CHORUS off: a word gets no copy");
  }

  // 18. The copy comes in a touch behind: the render with CHORUS on first
  // differs from the one with it off 25 to 40 ms into the word (the
  // critter itself is untouched), and it comes in on every word.
  {
    float first_ms[2] = {1e9f, 0.0f};
    for (int w = 0; w < 10; ++w) {
      std::vector<float> v[2];
      for (int on = 0; on < 2; ++on) {
        defaults(k);
        for (int skip = 0; skip < w; ++skip) {   // a different delay each run
          k.set_param(CH_CHORUS, 0.3f);
          k.Sing(LIL, 0);
          render(k, 1.0f);
        }
        k.set_param(CH_CHORUS, on ? 0.3f : 0.0f);
        k.Sing(MID, 2);
        v[on] = render(k, 0.3f);
      }
      size_t i = 0;
      while (i < v[0].size() && v[0][i] == v[1][i]) ++i;
      const float ms = i * 1000.0f / kSr;
      first_ms[0] = fminf(first_ms[0], ms);
      first_ms[1] = fmaxf(first_ms[1], ms);
    }
    printf("the copy comes in %.1f to %.1f ms behind\n", first_ms[0], first_ms[1]);
    check(first_ms[0] >= 24.9f && first_ms[1] <= 40.5f && first_ms[1] > first_ms[0],
          "the copy comes in 25 to 40 ms behind, not always the same");

    // a second word inside the delay: the first word's copy never starts
    defaults(k);
    k.set_param(CH_CHORUS, 0.7f);
    k.Sing(MID, 0);
    render(k, 0.01f);
    k.Sing(MID, 3);
    render(k, 0.1f);
    const uint32_t once = k.copy_word_count();
    word_seconds(k, MID);
    std::vector<float> rest = render(k, 2.0f);
    printf("two quick words: %u copy word(s)\n", once);
    check(once == 1 && !k.copy_singing(MID), "two words inside the delay: one copy, and it ends");
  }

  // 19. The copy sings its note: with the critter's level down low, where
  // the output is all but straight, the copy alone is the difference
  // between CHORUS on and off. At a 5th on MID's A3 that is E4, 329.6 Hz.
  {
    const float settings[3] = {0.3f, 0.7f, 0.9f};
    const float up[3] = {0.1f, 7.0f, 12.0f};
    const char* name[3] = {"unison", "5th", "octave"};
    for (int s = 0; s < 3; ++s) {
      std::vector<float> v[2];
      for (int on = 0; on < 2; ++on) {
        defaults(k);
        k.set_param(CH_CHATTER, 0.0f);
        k.set_param(CH_DECAY, 1.0f);
        k.set_param(CH_MOOD, 0.5f);
        k.set_param(CH_MID, 0.05f);
        k.set_param(CH_CHORUS, on ? settings[s] : 0.0f);
        k.Sing(MID, 0);
        v[on] = render(k, 0.5f);
      }
      std::vector<float> copy(v[0].size());
      for (size_t i = 0; i < copy.size(); ++i) copy[i] = v[1][i] - v[0][i];
      const float want = note_to_hz(57.0f + up[s]);
      const float got = measure_hz(copy, (size_t)(0.2f * kSr), (size_t)(0.4f * kSr));
      const float cents = 1200.0f * log2f(got / want);
      printf("copy at %s: want %.2f Hz, got %.2f Hz (%+.1f cents)\n", name[s], want, got, cents);
      snprintf(what, sizeof what, "the copy at %s sings in tune", name[s]);
      check(fabsf(cents) < 20.0f, what);
    }
  }

  // 14. Speed, and the WAV: every groove twice at 110 BPM.
  std::vector<float> wav;
  {
    defaults(k);
    seq.Init(kSr);
    seq.set_bpm(110.0f);
    seq.set_swing(0.3f);
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < kNumFactoryGrooves; ++i) {
      ChoirGroove a;
      FactoryGroove(i, &a);
      seq.Cue(a);
      if (!seq.playing()) seq.Start();
      const size_t bars = (size_t)(2 * 16 * kSr * 15.0f / 110.0f);
      size_t at = wav.size();
      wav.resize(at + bars);
      for (size_t j = 0; j < bars; j += 128) {
        const int m = bars - j < 128 ? (int)(bars - j) : 128;
        seq.Process(k, &wav[at + j], m);
      }
    }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const double audio = wav.size() / kSr;
    printf("rendered %.1f s of audio in %.3f s (%.0fx real time), peak %.3f, rms %.3f\n", audio, secs,
           audio / secs, peak_of(wav, 0, wav.size()), rms_of(wav, 0, wav.size()));
    check(all_finite(wav) && peak_of(wav, 0, wav.size()) <= 1.0f, "the grooves: finite and bounded");
  }
  write_wav(path, wav);

  // 20. Every CHORUS zone and BARITONE at full stretch: groove 1 for two
  // bars each, off, unison, 3rd, 5th, octave, then each again with
  // BARITONE on. Bounded, and fast enough with all six mouths singing.
  const char* path2 = argc > 2 ? argv[2] : "oniongine_chorus.wav";
  std::vector<float> wav2;
  {
    defaults(k);
    seq.Init(kSr);
    seq.set_bpm(110.0f);
    seq.set_swing(0.3f);
    seq.Cue(g);
    seq.Start();
    const float zones[5] = {0.0f, 0.3f, 0.5f, 0.7f, 0.9f};
    const size_t bars = (size_t)(2 * 16 * kSr * 15.0f / 110.0f);
    const auto t0 = std::chrono::steady_clock::now();
    for (int bari = 0; bari < 2; ++bari)
      for (float z : zones) {
        k.set_param(CH_BARITONE, (float)bari);
        k.set_param(CH_CHORUS, z);
        size_t at = wav2.size();
        wav2.resize(at + bars);
        for (size_t j = 0; j < bars; j += 128) {
          const int m = bars - j < 128 ? (int)(bars - j) : 128;
          seq.Process(k, &wav2[at + j], m);
        }
        printf("BARITONE %s, CHORUS %.1f: rms %.3f, peak %.3f\n", bari ? "on " : "off", z,
               rms_of(wav2, at, wav2.size()), peak_of(wav2, at, wav2.size()));
      }
    const double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("chorus and baritone: %.1f s of audio in %.3f s (%.0fx real time)\n", wav2.size() / kSr,
           secs, wav2.size() / kSr / secs);
    check(all_finite(wav2) && peak_of(wav2, 0, wav2.size()) <= 1.0f,
          "every CHORUS zone, BARITONE off and on: finite and bounded");
  }
  write_wav(path2, wav2);
  printf("wrote %s and %s\n%s: %d failure(s)\n", path, path2, failures ? "FAILED" : "ALL PASS", failures);
  return failures ? 1 : 0;
}
