// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine native test: plays an acid pattern through the acid voice,
// writes it to a WAV, and checks what can be measured: no NaN or runaway,
// pitch on target, self-oscillation stays bounded, silence after release,
// and how long a sample takes to make.
//
//   g++ -O2 -std=c++17 -Iengine engine/acid_voice.cc tools/render_test.cc -o render_test
//   ./render_test out.wav
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <chrono>
#include <vector>
#include "acid_voice.h"

using oniongine::AcidVoice;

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

struct Step { int note; bool accent, slide, rest; };

// A 16-step line in A: notes relative to A2 (45), with accents and slides.
static const Step kPattern[16] = {
    {0, true, false, false},  {0, false, false, false}, {12, false, true, false}, {0, false, false, false},
    {3, true, false, false},  {0, false, false, true},  {0, false, true, false},  {7, false, false, false},
    {0, false, false, false}, {10, true, true, false},  {12, false, false, false}, {0, false, false, true},
    {5, false, false, false}, {3, true, false, false},  {15, false, true, false}, {12, false, false, false},
};

int main(int argc, char** argv) {
  const char* path = argc > 1 ? argv[1] : "oniongine_test.wav";
  static AcidVoice v;
  v.Init(kSr);
  std::vector<float> all;
  float buf[32];

  // 1. The pattern, four times, with the cutoff opening bar by bar.
  const float bpm = 132.0f;
  const int step_len = (int)(kSr * 60.0f / bpm / 4.0f);
  bool any_bad = false;
  float peak = 0;
  double sum2 = 0;
  for (int bar = 0; bar < 4; ++bar) {
    v.set_param(AcidVoice::CUTOFF, 0.18f + 0.12f * bar);
    for (int s = 0; s < 16; ++s) {
      const Step& st = kPattern[s];
      const Step& next = kPattern[(s + 1) % 16];
      if (!st.rest) v.NoteOn(45 + st.note, st.accent, st.slide);
      // the gate falls halfway through the step unless the next step slides
      const int gate_len = next.slide && !next.rest ? step_len : step_len / 2;
      for (int done = 0; done < step_len; done += 32) {
        if (done >= gate_len && done - 32 < gate_len && !(next.slide && !next.rest)) v.NoteOff();
        const int m = step_len - done < 32 ? step_len - done : 32;
        v.Render(buf, m);
        for (int i = 0; i < m; ++i) {
          if (!isfinite(buf[i])) any_bad = true;
          peak = fmaxf(peak, fabsf(buf[i]));
          sum2 += buf[i] * buf[i];
          all.push_back(buf[i]);
        }
      }
    }
  }
  const double rms = sqrt(sum2 / all.size());
  printf("pattern: %zu samples, peak %.3f, rms %.3f\n", all.size(), peak, rms);
  check(!any_bad, "pattern has no NaN or infinity");
  check(peak <= 1.0f && peak > 0.3f, "pattern peak is loud but inside -1..1");
  check(rms > 0.05, "pattern is not near-silent");

  // 2. Silence after release.
  v.NoteOff();
  float tail_peak = 0;
  for (int k = 0; k < (int)(kSr * 0.5f) / 32; ++k) {
    v.Render(buf, 32);
    if (k * 32 > kSr * 0.3f)
      for (float x : buf) tail_peak = fmaxf(tail_peak, fabsf(x));
    for (float x : buf) all.push_back(x);
  }
  printf("tail peak 0.3 s after release: %.6f\n", tail_peak);
  check(tail_peak < 1e-3f, "goes quiet after the gate falls");

  // 3. Pitch: A2, A4 and A5 with the filter wide open, no resonance,
  // envelope off. A4 alone cannot catch a wrong octave scale (it is the
  // reference note), so the other two are what test V/OCT tracking.
  const struct { int note; float hz; const char* name; } kPitches[] = {
      {45, 110.0f, "A2 is 110 Hz within 0.3%"},
      {69, 440.0f, "A4 is 440 Hz within 0.3%"},
      {81, 880.0f, "A5 is 880 Hz within 0.3%"},
  };
  for (const auto& target : kPitches) {
    v.Init(kSr);
    v.set_param(AcidVoice::CUTOFF, 1.0f);
    v.set_param(AcidVoice::RESONANCE, 0.0f);
    v.set_param(AcidVoice::ENV_MOD, 0.0f);
    v.NoteOn(target.note, false, false);
    std::vector<float> p;
    for (int k = 0; k < (int)kSr / 32; ++k) {
      v.Render(buf, 32);
      for (float x : buf) p.push_back(x);
    }
    // count upward zero crossings over the last half second
    int crossings = 0, first = -1, last = -1;
    for (size_t i = p.size() / 2; i + 1 < p.size(); ++i)
      if (p[i] <= 0 && p[i + 1] > 0) {
        const int at = (int)i;
        if (first < 0) first = at;
        last = at;
        ++crossings;
      }
    const float hz = (crossings - 1) * kSr / (float)(last - first);
    printf("note %d measures %.2f Hz\n", target.note, hz);
    check(fabsf(hz - target.hz) < target.hz * 0.003f, target.name);
  }

  // 4. Resonance all the way up: rings but stays bounded.
  v.Init(kSr);
  v.set_param(AcidVoice::RESONANCE, 1.0f);
  v.set_param(AcidVoice::CUTOFF, 0.5f);
  v.NoteOn(45, true, false);
  float rpeak = 0;
  bool rbad = false;
  for (int k = 0; k < (int)kSr / 32; ++k) {
    v.Render(buf, 32);
    for (float x : buf) {
      if (!isfinite(x)) rbad = true;
      rpeak = fmaxf(rpeak, fabsf(x));
      all.push_back(x);
    }
  }
  printf("full resonance peak %.3f\n", rpeak);
  check(!rbad && rpeak <= 1.0f && rpeak > 0.1f, "full resonance is bounded and audible");

  // 5. Speed: one second of audio, timed.
  v.Init(kSr);
  v.NoteOn(45, false, false);
  const int reps = 200;
  auto t0 = std::chrono::steady_clock::now();
  for (int r = 0; r < reps; ++r)
    for (int k = 0; k < (int)kSr / 32; ++k) v.Render(buf, 32);
  auto t1 = std::chrono::steady_clock::now();
  const double ns = std::chrono::duration<double, std::nano>(t1 - t0).count() / (reps * kSr);
  printf("%.1f ns per sample on this machine (%.4f%% of real time at 48 kHz)\n",
         ns, ns * kSr / 1e7);

  write_wav(path, all);
  printf("wrote %s (%.1f s)\n", path, all.size() / kSr);
  printf(failures ? "%d FAILED\n" : "all checks passed\n", failures);
  return failures ? 1 : 0;
}
