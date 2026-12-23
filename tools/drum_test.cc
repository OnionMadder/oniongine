// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine native drum test: every drum alone, the knobs at their ends,
// tuning, the hat choke, accent, the drum sequencer's timing (own tempo,
// outside clock, cue on the one), and speed. Writes a WAV of a beat.
//
//   g++ -O2 -std=c++17 -Iengine engine/drum_kit.cc engine/drum_sequencer.cc engine/drum_patterns.cc tools/drum_test.cc -o drum_test
//   ./drum_test drums.wav
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <chrono>
#include <vector>
#if defined(__SSE__)
#include <xmmintrin.h>
#endif
#include "drum_kit.h"
#include "drum_sequencer.h"
#include "drum_patterns.h"

using namespace oniongine;

static const float kSr = 48000.0f;
static int failures = 0;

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

static std::vector<float> render(DrumKit& k, float seconds) {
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
  for (size_t i = a; i < b && i < v.size(); ++i, ++n) s += v[i] * v[i];
  return n ? (float)sqrt(s / n) : 0.0f;
}

static bool all_finite(const std::vector<float>& v) {
  for (float x : v) if (!isfinite(x)) return false;
  return true;
}

// Frequency from upward zero crossings between samples a and b.
static float measure_hz(const std::vector<float>& v, size_t a, size_t b) {
  int crossings = 0, first = -1, last = -1;
  for (size_t i = a; i + 1 < b && i + 1 < v.size(); ++i)
    if (v[i] <= 0 && v[i + 1] > 0) {
      if (first < 0) first = (int)i;
      last = (int)i;
      ++crossings;
    }
  return crossings < 2 ? 0.0f : (crossings - 1) * kSr / (float)(last - first);
}

// Plays a sequencer one sample at a time and lists the samples hits start on.
static std::vector<long> hit_samples(DrumSequencer& seq, DrumKit& kit, long samples,
                                     const std::vector<long>& clocks = {}) {
  std::vector<long> at;
  float x;
  size_t c = 0;
  for (long i = 0; i < samples; ++i) {
    while (c < clocks.size() && clocks[c] == i) { seq.Clock(); ++c; }
    const uint32_t before = kit.hit_count();
    seq.Process(kit, &x, 1);
    if (kit.hit_count() != before) at.push_back(i);
  }
  return at;
}

static void print_list(const char* name, const std::vector<long>& v) {
  printf("%s:", name);
  for (long x : v) printf(" %ld", x);
  printf("\n");
}

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "oniongine_drums.wav";
  static DrumKit kit;
  std::vector<float> wav;
  char what[160];

  // 1. Every drum alone, plain and accented: finite, audible, inside
  // -1..1, and silent within 3 s at the default knobs.
  for (int d = 0; d < NUM_DRUMS; ++d) {
    for (int acc = 0; acc < 2; ++acc) {
      kit.Init(kSr);
      kit.Trigger((Drum)d, acc);
      std::vector<float> v = render(kit, 3.0f);
      const float pk = peak_of(v, 0, v.size());
      const float tail = peak_of(v, (size_t)(2.5f * kSr), v.size());
      printf("%-10s %s peak %.3f, rms of first 100 ms %.3f, tail %.6f\n", kDrumName[d],
             acc ? "accented" : "plain   ", pk, rms_of(v, 0, (size_t)(0.1f * kSr)), tail);
      snprintf(what, sizeof what, "%s%s: finite, peak inside 0.1..1, silent by 2.5 s",
               kDrumName[d], acc ? " accented" : "");
      check(all_finite(v) && pk > 0.1f && pk <= 1.0f && tail < 1e-3f, what);
      if (!acc) wav.insert(wav.end(), v.begin(), v.begin() + (size_t)(0.7f * kSr));
    }
  }

  // 2. Every knob at 0, then at 1, everything hit at once and again before
  // it has died away: bounded and finite. Longest decays must still end.
  for (int end = 0; end < 2; ++end) {
    kit.Init(kSr);
    for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) kit.set_param(p, (float)end);
    std::vector<float> v;
    for (int r = 0; r < 4; ++r) {
      for (int d = 0; d < NUM_DRUMS; ++d) kit.Trigger((Drum)d, r & 1);
      std::vector<float> part = render(kit, 0.1f);
      v.insert(v.end(), part.begin(), part.end());
    }
    std::vector<float> tail = render(kit, 12.0f);
    const float pk = peak_of(v, 0, v.size());
    const float late = peak_of(tail, (size_t)(11.0f * kSr), tail.size());
    printf("all knobs at %d: peak %.9f, peak 11 s on %.6f\n", end, (double)pk, (double)late);
    snprintf(what, sizeof what, "all knobs at %d, every drum at once: finite, inside -1..1, silent by 11 s", end);
    check(all_finite(v) && all_finite(tail) && pk <= 1.0f && pk > 0.1f && late < 1e-3f, what);
  }

  // 3. Kick tuning at both ends and the default, once the punch has settled.
  // 40 Hz at 0, 120 at 1 (high enough to carry on small speakers)
  const struct { float knob, hz; } kKick[] = {{0.0f, 40.0f}, {0.4f, 62.08f}, {1.0f, 120.0f}};
  for (const auto& t : kKick) {
    kit.Init(kSr);
    kit.set_param(DrumKit::KICK_TUNE, t.knob);
    kit.set_param(DrumKit::KICK_DECAY, 1.0f);
    kit.Trigger(KICK, false);
    std::vector<float> v = render(kit, 1.0f);
    const float hz = measure_hz(v, (size_t)(0.3f * kSr), v.size());
    printf("kick at TUNE %.1f measures %.2f Hz (want %.2f)\n", t.knob, hz, t.hz);
    snprintf(what, sizeof what, "kick at TUNE %.1f is %.1f Hz within 1%%", t.knob, t.hz);
    check(fabsf(hz - t.hz) < t.hz * 0.01f, what);
  }

  // 4. The GM toms: note 50 sits 5 semitones over note 45, note 41 4 under.
  float tom_hz[3];
  const int kToms[3] = {41, 45, 50};
  for (int i = 0; i < 3; ++i) {
    kit.Init(kSr);
    kit.set_param(DrumKit::TOM_DECAY, 1.0f);
    kit.NoteOn((float)kToms[i], false, false);
    std::vector<float> v = render(kit, 1.0f);
    tom_hz[i] = measure_hz(v, (size_t)(0.5f * kSr), v.size());
    printf("tom note %d measures %.2f Hz\n", kToms[i], tom_hz[i]);
  }
  check(fabsf(tom_hz[1] - 140.0f) < 1.4f, "tom note 45 at the default TUNE is 140 Hz within 1%");
  check(fabsf(tom_hz[2] / tom_hz[1] - powf(2.0f, 5.0f / 12.0f)) < 0.01f, "tom note 50 is 5 semitones over 45");
  check(fabsf(tom_hz[1] / tom_hz[0] - powf(2.0f, 4.0f / 12.0f)) < 0.01f, "tom note 41 is 4 semitones under 45");

  // 5. A closed hat chokes a ringing open hat.
  float open_rms, choked_rms;
  {
    kit.Init(kSr);
    kit.set_param(DrumKit::OH_DECAY, 1.0f);
    kit.Trigger(OPEN_HAT, false);
    std::vector<float> v = render(kit, 0.5f);
    open_rms = rms_of(v, (size_t)(0.3f * kSr), (size_t)(0.4f * kSr));
    kit.Init(kSr);
    kit.set_param(DrumKit::OH_DECAY, 1.0f);
    kit.Trigger(OPEN_HAT, false);
    std::vector<float> a = render(kit, 0.1f);
    kit.Trigger(CLOSED_HAT, false);
    std::vector<float> b = render(kit, 0.4f);
    a.insert(a.end(), b.begin(), b.end());
    choked_rms = rms_of(a, (size_t)(0.3f * kSr), (size_t)(0.4f * kSr));
    printf("open hat 300-400 ms: rms %.5f alone, %.5f after a closed hat at 100 ms\n", open_rms, choked_rms);
  }
  check(open_rms > 0.01f, "the open hat rings at 300 ms on its own");
  check(choked_rms < open_rms * 0.05f, "a closed hat chokes the open hat");

  // 6. Accent hits harder (the snare, which has no clipper of its own).
  {
    kit.Init(kSr);
    kit.Trigger(SNARE, false);
    std::vector<float> plain = render(kit, 0.2f);
    kit.Init(kSr);
    kit.Trigger(SNARE, true);
    std::vector<float> acc = render(kit, 0.2f);
    const float ratio = rms_of(acc, 0, acc.size()) / rms_of(plain, 0, plain.size());
    printf("accented snare is %.2fx the plain one (ACCENT %.2f)\n", ratio, kit.param_info(DrumKit::ACCENT).default_value);
    check(ratio > 1.4f && ratio < 1.9f, "an accented snare is 1.4x to 1.9x as loud");
  }

  // 7. Sequencer, own tempo: 120 BPM at 48 kHz is 6000 samples a step.
  // Kick on 1 and 5, snare on 3, 8 steps long.
  static DrumSequencer seq;
  {
    kit.Init(kSr);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.set_length(8);
    seq.set_hit(KICK, 0, true);
    seq.set_hit(KICK, 4, true);
    seq.set_hit(SNARE, 2, true);
    seq.Start();
    std::vector<long> got = hit_samples(seq, kit, 80000);
    print_list("hits at", got);
    const std::vector<long> want = {0, 12000, 24000, 48000, 60000, 72000};
    check(got == want, "own tempo: every hit on its exact sample, and the beat loops after 8 steps");
  }

  // 8. The same beat rendered in blocks of 37 is sample for sample the
  // same as one sample at a time.
  {
    std::vector<float> one(30000), blocks(30000);
    for (int pass = 0; pass < 2; ++pass) {
      kit.Init(kSr);
      seq.Init(kSr);
      seq.set_bpm(133.0f);
      for (int s = 0; s < 16; ++s) {
        seq.set_hit(CLOSED_HAT, s, true);
        if (s % 4 == 0) seq.set_hit(KICK, s, true);
      }
      seq.set_accent(4, true);
      seq.Start();
      std::vector<float>& v = pass ? blocks : one;
      const int bs = pass ? 37 : 1;
      for (size_t i = 0; i < v.size(); i += bs) {
        const int m = v.size() - i < (size_t)bs ? (int)(v.size() - i) : bs;
        seq.Process(kit, &v[i], m);
      }
    }
    float diff = 0;
    for (size_t i = 0; i < one.size(); ++i) diff = fmaxf(diff, fabsf(one[i] - blocks[i]));
    printf("blocks of 37 against one sample at a time: max difference %g\n", diff);
    check(diff == 0.0f, "block size does not change a single sample");
  }

  // 8b. Swing: at full swing, 120 BPM, each pair of 16ths splits 8000 +
  // 4000 samples (2:1); at half swing 7000 + 5000. The pair always takes
  // two straight steps' time, so the bar does not drift.
  for (int half = 0; half < 2; ++half) {
    kit.Init(kSr);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.set_swing(half ? 0.5f : 1.0f);
    seq.set_length(4);
    for (int s = 0; s < 4; ++s) seq.set_hit(RIM, s, true);
    seq.Start();
    std::vector<long> got = hit_samples(seq, kit, 30000);
    print_list(half ? "half swing, hits at" : "full swing, hits at", got);
    const std::vector<long> want = half ? std::vector<long>{0, 7000, 12000, 19000, 24000}
                                        : std::vector<long>{0, 8000, 12000, 20000, 24000};
    check(got == want, half ? "half swing: pairs split 7000 + 5000 samples"
                            : "full swing: pairs split 8000 + 4000 samples (2:1)");
  }
  // 8c. SWING on an outside clock: each odd 16th is
  // held back from its pulse by a third of the gap at full swing, which is
  // exactly where the own clock puts it at the same tempo.
  {
    auto fresh = [&](float swing) {
      kit.Init(kSr);
      seq.Init(kSr);
      for (int s = 0; s < 16; ++s) seq.set_hit(RIM, s, true);
      seq.set_swing(swing);
      seq.set_external_clock(true);
      seq.Start();
    };
    std::vector<long> own;
    {
      kit.Init(kSr);
      seq.Init(kSr);
      for (int s = 0; s < 16; ++s) seq.set_hit(RIM, s, true);
      seq.set_bpm(120.0f);
      seq.set_swing(1.0f);
      seq.Start();
      own = hit_samples(seq, kit, 40000);
    }
    fresh(1.0f);
    std::vector<long> at = hit_samples(seq, kit, 40000, {0, 6000, 12000, 18000, 24000, 30000, 36000});
    print_list("swung clock", at);
    check(at == own && at == std::vector<long>({0, 8000, 12000, 20000, 24000, 32000, 36000}),
          "full swing on an outside clock lands where the own clock's does");
    fresh(0.5f);
    check(hit_samples(seq, kit, 20000, {0, 6000, 12000, 18000}) == std::vector<long>({0, 7000, 12000, 19000}),
          "half swing on an outside clock: 7000 + 5000 samples");
    fresh(1.0f);
    at = hit_samples(seq, kit, 70000, {0, 6000, 12000, 60000, 66000});
    print_list("a clock that pauses", at);
    check(at == std::vector<long>({0, 8000, 12000, 62000, 66000}), "a pause in the clock does not stretch the swing");
    fresh(1.0f);
    at = hit_samples(seq, kit, 30000, {0, 6000, 12000, 18000, 19000, 20000});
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
        if (pass) seq.Process(kit, &v[i], 32);
        else for (int j = 0; j < 32; ++j) seq.Process(kit, &v[i + j], 1);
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
      seq.Process(kit, &x, 1);
      if (seq.step_count() != seen) {
        seen = seq.step_count();
        order.push_back(seq.current_step());
      }
    }
    check(order == std::vector<int>({0, 1, 0, 1, 2}), "RESET while SWING holds a step: that step, then step 1");
  }

  // 9. Outside clock: each pulse plays a step on the very next sample.
  {
    kit.Init(kSr);
    seq.Init(kSr);
    for (int s = 0; s < 16; ++s) seq.set_hit(RIM, s, true);
    seq.set_external_clock(true);
    seq.Start();
    const std::vector<long> clocks = {100, 5000, 5001, 9000, 30000};
    std::vector<long> got = hit_samples(seq, kit, 40000, clocks);
    print_list("hits at", got);
    check(got == clocks, "outside clock: a hit on the sample of every pulse, none between");
  }

  // 10. Cue lands on the one: beat A (kick on 1, 4 steps) is playing; beat B
  // (hits on 1 and 3) is cued during step 2 and must wait for step 1.
  {
    kit.Init(kSr);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.set_length(4);
    seq.set_hit(KICK, 0, true);
    seq.Start();
    std::vector<long> got = hit_samples(seq, kit, 7000);
    DrumPattern b;
    b.length = 4;
    b.hits[SNARE] = (1u << 0) | (1u << 2);
    seq.Cue(b);
    std::vector<long> rest = hit_samples(seq, kit, 33000);
    for (long x : rest) got.push_back(x + 7000);
    print_list("hits at", got);
    const std::vector<long> want = {0, 24000, 36000};
    check(got == want, "a cued beat waits for the one");
  }

  // 10b. RESET: the next step played is step 1. Kick on 1 only, 8 steps;
  // reset during step 3 (sample 13000), so step 1 plays again at 18000.
  {
    kit.Init(kSr);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.set_length(8);
    seq.set_hit(KICK, 0, true);
    seq.set_hit(SNARE, 4, true);
    seq.Start();
    std::vector<long> got = hit_samples(seq, kit, 13000);
    seq.Reset();
    std::vector<long> rest = hit_samples(seq, kit, 30000);
    for (long x : rest) got.push_back(x + 13000);
    print_list("hits at", got);
    const std::vector<long> want = {0, 18000, 42000};
    check(got == want, "RESET: the next step is step 1, and the beat carries on from there");
  }

  // 10c. An edit after a cue goes into the cued beat, not the playing one.
  {
    kit.Init(kSr);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.set_length(4);
    seq.set_hit(KICK, 0, true);
    seq.Start();
    std::vector<long> got = hit_samples(seq, kit, 7000);
    DrumPattern b;
    b.length = 4;
    seq.Cue(b);                      // an empty beat waits
    seq.set_next_hit(RIM, 1, true);  // edit it while it waits
    std::vector<long> rest = hit_samples(seq, kit, 33000);
    for (long x : rest) got.push_back(x + 7000);
    print_list("hits at", got);
    const std::vector<long> want = {0, 30000};   // the old beat untouched, the cued one's rim on step 2
    check(got == want && seq.hit(RIM, 1) && !seq.hit(KICK, 0), "an edit while a beat is cued changes the cued beat only");
  }

  // 10d. The built-in beats: each has a name, two bars (32 steps), a kick
  // on the one, a second bar that differs from the first (its fill), and
  // plays bounded and audible. Every drum is in at least five beats, so
  // every knob matters on more than one.
  int beats_with[NUM_DRUMS] = {};
  check(kNumFactoryBeats == 16, "16 built-in beats");
  for (int i = 0; i < kNumFactoryBeats; ++i) {
    DrumPattern p;
    p.length = 0;
    FactoryBeat(i, &p);
    int hits = 0;
    for (int d = 0; d < NUM_DRUMS; ++d) hits += __builtin_popcount(p.hits[d]);
    kit.Init(kSr);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    seq.Cue(p);
    seq.Start();
    std::vector<float> v((size_t)(4.0f * kSr));
    for (size_t k = 0; k < v.size(); k += 64) seq.Process(kit, &v[k], 64);
    const float pk = peak_of(v, 0, v.size());
    printf("beat %d, %s: %d hits, peak %.3f, rms %.3f\n", i + 1, factory_beat_name(i), hits,
           (double)pk, (double)rms_of(v, 0, v.size()));
    bool fill = (p.accent & 0xffffu) != (p.accent >> 16);
    for (int d = 0; d < NUM_DRUMS; ++d) {
      if ((p.hits[d] & 0xffffu) != (p.hits[d] >> 16)) fill = true;
      if (p.hits[d]) ++beats_with[d];
    }
    snprintf(what, sizeof what, "built-in beat %d (%s): 32 steps, kick on the one, a fill, bounded and audible",
             i + 1, factory_beat_name(i));
    check(factory_beat_name(i)[0] && p.length == 32 && (p.hits[KICK] & 1u) && hits >= 16 && fill &&
          all_finite(v) && pk <= 1.0f && pk > 0.3f, what);
  }
  for (int d = 0; d < NUM_DRUMS; ++d) {
    printf("%s is in %d beats\n", kDrumName[d], beats_with[d]);
    snprintf(what, sizeof what, "%s is in at least 5 built-in beats", kDrumName[d]);
    check(beats_with[d] >= 5, what);
  }

  // 11. A beat for the ears: 4 bars at 120 with accents and a tom fill.
  {
    kit.Init(kSr);
    seq.Init(kSr);
    seq.set_bpm(120.0f);
    const char* rows[NUM_DRUMS + 1] = {
        "x...x...x...x.x.",   // kick
        "....x.......x...",   // snare
        "............x...",   // clap
        "..x.......x.....",   // rim
        "..............xx",   // tom
        "x.x.x.x.x.x.x...",   // closed hat
        "..............x.",   // open hat, choked by the closed hat on the next 1
        "x...x.......x...",   // accent
    };
    for (int d = 0; d < NUM_DRUMS; ++d)
      for (int s = 0; s < 16; ++s) seq.set_hit(d, s, rows[d][s] == 'x');
    for (int s = 0; s < 16; ++s) seq.set_accent(s, rows[NUM_DRUMS][s] == 'x');
    seq.Start();
    std::vector<float> v((size_t)(8.0f * kSr));
    for (size_t i = 0; i < v.size(); i += 64) seq.Process(kit, &v[i], 64);
    const float pk = peak_of(v, 0, v.size());
    printf("beat: peak %.3f, rms %.3f\n", pk, rms_of(v, 0, v.size()));
    check(all_finite(v) && pk <= 1.0f && pk > 0.3f, "the beat is loud, finite and inside -1..1");
    wav.insert(wav.end(), v.begin(), v.end());
  }

  // 12. Speed with every drum ringing at once.
  {
    kit.Init(kSr);
    for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) kit.set_param(p, 1.0f);
    float buf[32];
    const int reps = 50;
    auto t0 = std::chrono::steady_clock::now();
    for (int r = 0; r < reps; ++r) {
      for (int d = 0; d < NUM_DRUMS; ++d) if (d != CLOSED_HAT) kit.Trigger((Drum)d, false);
      for (int k = 0; k < (int)kSr / 32; ++k) kit.Render(buf, 32);
    }
    auto t1 = std::chrono::steady_clock::now();
    const double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / (reps * kSr);
    printf("%.1f ns per sample with every drum ringing, on this machine\n", ns);
  }

  // 13. No denormal floats. A fading part left to shrink forever
  // reaches them, and a PC then runs the beat several times slower. The CPU
  // itself says when it met one, so this does not depend on timing.
#if defined(__SSE__)
  {
    uint32_t bad = 0, blocks = 0, r = 12345;
    auto rnd = [&] { r ^= r << 13; r ^= r >> 17; r ^= r << 5; return (r >> 8) / 16777216.0f; };
    for (int b = 0; b < kNumFactoryBeats; ++b)
      for (int m = 0; m < 6; ++m) {   // knobs as they come, all up, all down, three at random
        kit.Init(kSr);
        if (m) for (int p = 0; p < DrumKit::NUM_PARAMS; ++p)
          kit.set_param(p, m == 1 ? 1.0f : m == 2 ? 0.0f : rnd());
        DrumSequencer seq;
        seq.Init(kSr);
        DrumPattern beat;
        FactoryBeat(b, &beat);
        seq.Cue(beat);
        seq.Start();
        float buf[32];
        for (int k = 0; k < (int)(10.0f * kSr) / 32; ++k, ++blocks) {
          if (k == (int)(8.0f * kSr) / 32) seq.Stop();   // and let it all ring out
          _mm_setcsr(_mm_getcsr() & ~(_MM_EXCEPT_DENORM | _MM_EXCEPT_UNDERFLOW));
          seq.Process(kit, buf, 32);
          if (_mm_getcsr() & (_MM_EXCEPT_DENORM | _MM_EXCEPT_UNDERFLOW)) ++bad;
        }
      }
    printf("denormals in %u of %u blocks\n", bad, blocks);
    check(bad == 0, "no beat runs into denormal floats, at any knobs");
  }
#endif

  write_wav(path, wav);
  printf("wrote %s (%.1f s)\n", path, wav.size() / kSr);
  printf(failures ? "%d FAILED\n" : "all checks passed\n", failures);
  return failures ? 1 : 0;
}
