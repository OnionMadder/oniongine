// GENERATED COPY of engine/dsp.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine: small DSP helpers shared by every voice.
// Plain C++, no platform headers, so the same code builds for the browser
// (WebAssembly) and the ESP32.
#pragma once
#include <math.h>
#include <stdint.h>

namespace oniongine {

constexpr float kPi = 3.14159265358979f;

inline float clampf(float x, float lo, float hi) {
  return x < lo ? lo : (x > hi ? hi : x);
}

// Rational stand-in for tanh: within a few percent of it below |x| = 3 and
// exactly +-1 beyond, with no call into the math library.
inline float soft_clip(float x) {
  if (x < -3.0f) return -1.0f;
  if (x > 3.0f) return 1.0f;
  const float x2 = x * x;
  return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// MIDI note number (fractional allowed) to Hz, A4 = 69 = 440 Hz.
inline float note_to_hz(float note) {
  return 440.0f * exp2f((note - 69.0f) * (1.0f / 12.0f));
}

// Polynomial band-limited step, to take the aliasing off a saw or square edge.
// t is the oscillator phase 0..1, dt the phase step per sample.
inline float poly_blep(float t, float dt) {
  if (t < dt) {
    t /= dt;
    return t + t - t * t - 1.0f;
  }
  if (t > 1.0f - dt) {
    t = (t - 1.0f) / dt;
    return t * t + t + t + 1.0f;
  }
  return 0.0f;
}

// Per-sample coefficient for a one-pole smoother that covers about 63% of
// the distance to its target in `seconds`.
inline float one_pole_coef(float seconds, float sample_rate) {
  return 1.0f - expf(-1.0f / (seconds * sample_rate));
}

// Per-sample multiplier for an exponential decay to 1/e in `seconds`.
inline float decay_mult(float seconds, float sample_rate) {
  return expf(-1.0f / (seconds * sample_rate));
}

// Sine of a phase 0..1 (one full turn), without the math library: a
// parabola, refined once. Within about 0.1% of sinf, cheap enough to run
// every sample on the ESP32.
inline float sine01(float phase) {
  const float x = phase < 0.5f ? phase : phase - 1.0f;   // -0.5..0.5
  const float y = 8.0f * x - 16.0f * x * fabsf(x);
  return 0.225f * (y * fabsf(y) - y) + y;
}

// White noise from a fixed xorshift, -1..1. The same seed gives the same
// noise on every platform.
struct Noise {
  uint32_t state = 0x9e3779b9u;
  float Next() {
    state ^= state << 13;
    state ^= state >> 17;
    state ^= state << 5;
    return (float)(int32_t)state * (1.0f / 2147483648.0f);
  }
};

// Zero-delay state-variable filter (lowpass, bandpass and highpass at once).
// Set() calls tanf, so call it when a knob moves, not every sample.
struct Svf {
  float a1 = 0.0f, a2 = 0.0f, a3 = 0.0f, k = 1.0f;
  float ic1 = 0.0f, ic2 = 0.0f;
  float lp = 0.0f, bp = 0.0f, hp = 0.0f;

  void Set(float hz, float q, float sample_rate) {
    const float g = tanf(kPi * clampf(hz, 10.0f, 0.45f * sample_rate) / sample_rate);
    k = 1.0f / q;
    a1 = 1.0f / (1.0f + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
  }
  void Reset() { ic1 = ic2 = lp = bp = hp = 0.0f; }
  void Process(float in) {
    const float v3 = in - ic2;
    const float v1 = a1 * ic1 + a2 * v3;
    const float v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0f * v1 - ic1;
    ic2 = 2.0f * v2 - ic2;
    lp = v2;
    bp = v1;
    hp = in - k * v1 - v2;
  }
};

}  // namespace oniongine
