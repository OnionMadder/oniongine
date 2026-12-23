// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Runs the BEETS module's own sketch (esp32/Beets/Beets.ino) on a PC against
// a pretend board: voltages on its pins in, the samples it sends its DAC out.
// The sketch is included as it is, so this tests the file that gets flashed,
// not a copy. The real chip, its ADC and its timing are NOT tested here.
//
//   python tools/sync_esp32.py
//   g++ -O2 -std=gnu++17 -Wall -Wextra -Itools/esp32_stub -Iesp32/Beets engine/drum_kit.cc engine/drum_sequencer.cc engine/drum_patterns.cc tools/beets_sketch_test.cc -o beets_sketch_test
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>

// ---- the pretend board. Defined before the sketch, in place of the stand-ins ----
static float pin_volts[64];
static uint64_t samples_sent = 0;
static std::vector<int16_t> sent;
static bool uneven = false;
static uint32_t fake_ms() { return (uint32_t)(samples_sent * 1000 / 48000); }
static uint32_t fake_us() { return (uint32_t)(samples_sent * 1000000 / 48000) + 5000; }
static uint32_t noise = 1;
static float adc_noise_mv = 0.0f;
static uint32_t fake_mv(int pin) {       // the S3 reads 0 to about 3.1 V
  noise = noise * 1664525u + 1013904223u;
  float mv = pin_volts[pin] * 1000.0f + adc_noise_mv * ((float)(noise >> 16) / 32768.0f - 1.0f);
  return mv < 0 ? 0u : mv > 3100 ? 3100u : (uint32_t)mv;
}
static void fake_write(int pin, int v);
#include "Arduino.h"
#include "ESP_I2S.h"
#define millis fake_ms
#define micros fake_us
#define analogReadMilliVolts fake_mv
#define digitalWrite fake_write
static void fake_audio(const uint8_t* p, size_t n) {
  const int16_t* s = (const int16_t*)p;
  for (size_t i = 0; i < n / 4; ++i) {
    if (s[2 * i] != s[2 * i + 1]) uneven = true;   // left and right must match
    sent.push_back(s[2 * i]);
  }
  samples_sent += n / 4;
}
#define write(p, n) write(p, (fake_audio(p, n), n))
#include "Beets.ino"
#undef write
static int mute_pin = -1;   // what the sketch last put on the DAC's mute
static void fake_write(int pin, int v) { if (pin == PIN_XSMT) mute_pin = v; }

using namespace oniongine;
static int failures = 0;
static void check(bool ok, const char* what) { printf("%s  %s\n", ok ? "PASS" : "FAIL", what); if (!ok) ++failures; }

// ---- the board as drawn: which net is on which ESP32 pin (BEETS v1.0) ----
struct Net { const char* knob; int io; };
static const Net BOARD[] = {
    {"KICK TUNE", 14}, {"KICK DECAY", 10}, {"PUNCH", 8}, {"SNARE TUNE", 9}, {"SNAP", 11}, {"SNARE DECAY", 12},
    {"TOM TUNE", 4}, {"TOM DECAY", 1}, {"CLAP DECAY", 7}, {"HAT TONE", 17}, {"CLOSED", 18}, {"OPEN", 13},
    {"ACCENT", 5}, {"SWING", 6}, {"PATTERN", 2}, {"TEMPO", 15}, {"PATTERN CV", 16}};
static int io_of(const char* k) { for (auto& n : BOARD) if (!strcmp(n.knob, k)) return n.io; return -1; }
static void knob(const char* k, float turn) { pin_volts[io_of(k)] = 3.3f * turn; }
static void cv(float volts) { pin_volts[io_of("PATTERN CV")] = volts * 0.6f; }

static float last[BLOCK];
// ms of module time: the knobs every 4 ms, a block of sound each 0.67 ms
static void run(float ms) {
  const uint64_t end = samples_sent + (uint64_t)(ms * 48.0f);
  static uint64_t next_read = 0;
  while (samples_sent < end) {
    if (samples_sent >= next_read) { read_knobs(); next_read = samples_sent + 192; }
    make_block(last);
    send_block(last);
  }
}
static void pulse() { on_clock(); }
static bool x_near(long x, long want) { return x > want - 32 && x < want + 128; }

int main() {
  // the engine's defaults on the knobs, as the page starts
  DrumKit def;
  def.Init(48000);
  static const char* const kKnob[DrumKit::NUM_PARAMS] = {"KICK TUNE", "KICK DECAY", "PUNCH", "SNARE TUNE", "SNAP",
      "SNARE DECAY", "TOM TUNE", "TOM DECAY", "CLAP DECAY", "HAT TONE", "CLOSED", "OPEN", "ACCENT"};
  // which engine parameter each printed name must be
  static const char* const kKey[DrumKit::NUM_PARAMS] = {"kick_tune", "kick_decay", "kick_punch", "snare_tune", "snare_snap",
      "snare_decay", "tom_tune", "tom_decay", "clap_decay", "hat_tone", "ch_decay", "oh_decay", "accent"};
  bool order = true, pins = true;
  for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) {
    order = order && !strcmp(def.param_info(p).id, kKey[p]) && !strcmp(PANEL[p].name, kKnob[p]);
    order = order && PANEL[p].bench == def.param_info(p).default_value;
  }
  for (int a = 0; a < NUM_ANALOG; ++a) pins = pins && PANEL[a].pin == io_of(PANEL[a].name);
  check(order, "every knob is the engine parameter its name says, with the engine's default on the bench");
  check(pins && PIN_I2S_BCK == 47 && PIN_I2S_WS == 40 && PIN_I2S_DOUT == 38 && PIN_XSMT == 39 && PIN_CLOCK == 48 && PIN_RESET == 21,
        "every pin is the board's");

  // 1. each knob moves its own reading, all the way, and nobody else's
  bool own = true, ends = true;
  for (int a = 0; a < NUM_ANALOG; ++a) {
    memset(pin_volts, 0, sizeof pin_volts);
    if (a == A_PATTERN_CV) cv(5.0f); else knob(PANEL[a].name, 1.0f);
    for (int i = 0; i < 80; ++i) read_knobs();
    for (int b = 0; b < NUM_ANALOG; ++b) {
      if (b == a) ends = ends && level[b] > 0.9999f; else own = own && level[b] < 0.0001f;
    }
  }
  check(own, "a knob moves only its own reading");
  check(ends, "every knob reaches the very top, and 5 V tops out PATTERN CV");

  memset(pin_volts, 0, sizeof pin_volts);
  for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) knob(kKnob[p], def.param_info(p).default_value);
  knob("TEMPO", 0.46f);
  for (int i = 0; i < 80; ++i) read_knobs();

  // 2. it starts by itself, on beat 1, and sounds exactly as the engine does at those readings
  setup();
  check(mute_pin == LOW, "the DAC is held silent through setup");
  static DrumKit ref;
  static DrumSequencer rs;
  ref.Init(48000);
  rs.Init(48000);
  for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) ref.set_param(p, level[p]);
  DrumPattern pat;
  FactoryBeat(0, &pat);
  rs.Cue(pat);
  rs.set_bpm((float)(int)(60.0f + 120.0f * level[A_TEMPO] + 0.5f));
  rs.Start();
  sent.clear();
  run(6000);
  std::vector<float> want(sent.size());
  for (size_t i = 0; i < want.size(); i += BLOCK) rs.Process(ref, &want[i], BLOCK);
  bool same = true;
  int peak = 0;
  for (size_t i = 0; i < want.size(); ++i) {
    same = same && sent[i] == (int16_t)(want[i] * 32767.0f);
    if (abs(sent[i]) > peak) peak = abs(sent[i]);
  }
  printf("own clock at %d BPM, peak %.2f of full scale\n", bpm_shown, peak / 32767.0);
  check(same && peak > 8000, "six seconds are the engine's own beat, sample for sample");

  // 3. TEMPO: its ends and its middle, and a noisy knob does not wobble it
  knob("TEMPO", 0); run(200); check(bpm_shown == 60, "TEMPO fully down is 60 BPM");
  knob("TEMPO", 1); run(200); check(bpm_shown == 180, "TEMPO fully up is 180 BPM");
  bool steady = true;
  for (float t = 0.05f; t < 0.92f; t += 0.0137f) {
    knob("TEMPO", t); run(300);
    adc_noise_mv = 12.0f;
    const int b = bpm_shown;
    run(60);
    int moves = 0, was = b;
    for (int i = 0; i < 200; ++i) { run(4); if (bpm_shown != was) { ++moves; was = bpm_shown; } }
    if (moves > 1) steady = false;
    adc_noise_mv = 0;
  }
  check(steady, "12 mV of noise on TEMPO never makes the tempo wobble");
  // the step length really is the tempo
  knob("TEMPO", 0.46f); run(400);
  { const uint32_t c0 = seq.step_count(); const uint64_t s0 = samples_sent; run(20000);
    const float bpm = (seq.step_count() - c0) * 15.0f * 48000.0f / (float)(samples_sent - s0);
    printf("measured %.1f BPM, shown %d\n", bpm, bpm_shown);
    check(fabsf(bpm - bpm_shown) < 1.0f, "the steps come at the shown tempo"); }

  // 4. PATTERN: all 16 reachable, quarter-zone hold, the CV adds, and changes land on the one
  bool all = true;
  for (int b = 0; b < 16; ++b) { pin_volts[io_of("PATTERN")] = 0.025f + 3.025f * (b + 0.5f) / 16; run(250); all = all && beat_shown == b; }
  for (int b = 15; b >= 0; --b) { pin_volts[io_of("PATTERN")] = 0.025f + 3.025f * (b + 0.5f) / 16; run(250); all = all && beat_shown == b; }
  knob("PATTERN", 1); run(250); all = all && beat_shown == 15;
  knob("PATTERN", 0); run(250); all = all && beat_shown == 0;
  check(all, "PATTERN reaches all 16 beats, up and down, and both ends");
  auto pattern_at = [&](float zones) { pin_volts[io_of("PATTERN")] = 0.025f + 3.025f * zones / 16; run(250); return (int)beat_shown; };
  pattern_at(5.5f);
  check(pattern_at(6.2f) == 5 && pattern_at(6.3f) == 6 && pattern_at(5.8f) == 6 && pattern_at(5.7f) == 5,
        "PATTERN holds a quarter zone past each edge, as the page does");
  knob("PATTERN", 0);
  bool cvok = true;
  for (int b = 0; b < 16; ++b) { cv(5.0f * (b + 0.5f) / 16); run(250); cvok = cvok && beat_shown == b; }
  cv(0); run(250);
  pattern_at(3.5f); cv(5.0f * 4 / 16); run(250);
  cvok = cvok && beat_shown == 7;
  cv(5); run(250);
  cvok = cvok && beat_shown == 15;
  cv(0); knob("PATTERN", 0); run(250);
  check(cvok, "PATTERN CV: 0 to 5 V picks any beat, adds to the knob, stops at 16");
  {
    run(9000);   // let beat 1 be the one playing
    while (seq.current_step() != 10) run(0.7f);
    pattern_at(7.5f);
    DrumPattern p0, p7;
    FactoryBeat(0, &p0); FactoryBeat(7, &p7);
    bool held = true;
    int last_step = 0;
    while (seq.current_step() >= 10) { last_step = seq.current_step(); held = held && !memcmp(seq.pattern().hits, p0.hits, sizeof p0.hits); run(0.7f); }
    check(held && last_step == 31 && !memcmp(seq.pattern().hits, p7.hits, sizeof p7.hits), "a new beat waits for the end of the old one");
    knob("PATTERN", 0);
  }

  // 5. SWING at its left end is dead straight even with a little left on the knob
  knob("SWING", 0.012f); run(300); check(seq.swing() == 0.0f, "SWING near its left end is straight");
  knob("SWING", 1.0f); run(300); check(seq.swing() > 0.999f, "SWING reaches the full shuffle");
  knob("SWING", 0); run(300);

  // 6. CLOCK: one step a pulse, whatever the speed, then back to TEMPO after 4 s
  bool steps = true;
  for (float gap : {125.0f, 30.0f, 500.0f, 11.0f}) {
    pulse(); run(gap);
    for (int i = 0; i < 40; ++i) { const uint32_t c = seq.step_count(); pulse(); run(gap); steps = steps && seq.step_count() == c + 1; }
  }
  check(steps && clocked, "each CLOCK pulse plays exactly one step, 2 to 90 a second");
  // SWING follows the CLOCK jack: 125 ms a pulse, so 6000 samples a 16th, give or take a block
  {
    knob("SWING", 1.0f); run(300);
    for (int i = 0; i < 6; ++i) { pulse(); run(125); }
    on_reset(); run(5);
    std::vector<long> late[2];
    for (int i = 0; i < 24; ++i) {
      const uint32_t c = seq.step_count();
      const uint64_t s0 = samples_sent;
      pulse();
      long at = -1;
      while (samples_sent < s0 + 6000) { run(0.6f); if (at < 0 && seq.step_count() != c) at = (long)(samples_sent - s0); }
      late[seq.current_step() & 1].push_back(at);
    }
    bool ok = late[0].size() == 12 && late[1].size() == 12;
    for (long x : late[0]) ok = ok && x > 0 && x <= 96;
    for (size_t i = 1; i < late[1].size(); ++i) ok = ok && x_near(late[1][i], 2000);
    printf("swung CLOCK: even 16ths %ld samples after the pulse, odd %ld\n", late[0][3], late[1][3]);
    check(ok, "SWING follows the CLOCK jack: odd 16ths a third of a pulse late, even ones on it");
    knob("SWING", 0); run(300);
    for (int i = 0; i < 4; ++i) { pulse(); run(125); }
  }
  { const uint32_t c = seq.step_count(); on_clock(); on_clock(); on_clock(); run(20);
    check(seq.step_count() == c + 1, "a bouncing edge counts once"); }
  { const uint32_t c = seq.step_count(); run(3800); const bool waits = seq.step_count() == c && clocked;
    run(400); check(waits && !clocked && seq.current_step() <= 3 && seq.step_count() > c, "4 s with no pulse: back to its own tempo from step 1"); }

  // 7. RESET, own tempo and with a clock, and the two edges in either order
  run(1500); on_reset(); { int s = seq.current_step(); while (seq.current_step() == s) run(0.7f); }
  check(seq.current_step() == 0, "RESET: the next step on its own tempo is step 1");
  bool rst = true;
  for (int order2 = 0; order2 < 3; ++order2)
    for (int i = 0; i < 20; ++i) {
      for (int k = 0; k < 5 + i % 3; ++k) { pulse(); run(60); }
      if (order2 == 2) { pulse(); run(0.6f); on_reset(); }   // a block apart
      else if (order2) { on_reset(); pulse(); } else { pulse(); on_reset(); }
      run(60);
      rst = rst && seq.current_step() == 0;
      pulse(); run(60);
      rst = rst && seq.current_step() == 1;
    }
  check(rst, "RESET with a CLOCK pulse plays step 1 on that pulse, whichever edge is first");
  run(4300);

  // 8. the ends of the sound knobs
  for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) knob(kKnob[p], 1);
  run(400);
  bool top = true;
  for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) top = top && level[p] == 1.0f;
  check(top, "every sound knob fully up is exactly 1");
  check(!uneven, "left and right always match");
  printf(failures ? "%d FAILED\n" : "all checks passed\n", failures);
  return failures ? 1 : 0;
}
