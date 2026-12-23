// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine critter choir for the browser (CARROTS): the choir and its
// sequencer, the same engine code the ESP32 runs, compiled to their own
// WebAssembly file (web/out/oniongine_carrots.wasm) so the other modules'
// files are untouched. All audio goes through the sequencer; when it is
// stopped, a critter played by hand still sings.
#include "critter_choir.h"
#include "choir_sequencer.h"

using namespace oniongine;

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

static CritterChoir choir;
static ChoirSequencer seq;
static float output[1024];

// ---- the choir ----
EXPORT(og_init) void og_init(float sample_rate) {
  choir.Init(sample_rate);
  seq.Init(sample_rate);
}
EXPORT(og_num_params) int og_num_params() { return choir.num_params(); }
EXPORT(og_param_default) float og_param_default(int i) {
  return choir.param_info(i).default_value;
}
EXPORT(og_set_param) void og_set_param(int i, float v) { choir.set_param(i, v); }
EXPORT(og_num_critters) int og_num_critters() { return NUM_CRITTERS; }
// A critter (0 BIG, 1 MID, 2 LIL) says a word on a degree of the scale.
EXPORT(og_sing) void og_sing(int critter, int degree) {
  if (critter >= 0 && critter < NUM_CRITTERS) choir.Sing((Critter)critter, degree);
}
EXPORT(og_words) int og_words() { return (int)choir.word_count(); }
EXPORT(og_output) float* og_output() { return output; }
// Renders n samples (at most 1024) into og_output(), through the sequencer.
EXPORT(og_render) void og_render(int n) {
  seq.Process(choir, output, n > 1024 ? 1024 : n);
}

// ---- the sequencer ----
EXPORT(og_seq_set_bpm) void og_seq_set_bpm(float bpm) { seq.set_bpm(bpm); }
EXPORT(og_seq_set_swing) void og_seq_set_swing(float a) { seq.set_swing(a); }
EXPORT(og_seq_set_external) void og_seq_set_external(int on) { seq.set_external_clock(on != 0); }
EXPORT(og_seq_clock) void og_seq_clock() { seq.Clock(); }
EXPORT(og_seq_start) void og_seq_start() { seq.Start(); }
EXPORT(og_seq_stop) void og_seq_stop() { seq.Stop(); }
EXPORT(og_seq_reset) void og_seq_reset() { seq.Reset(); }
EXPORT(og_seq_playing) int og_seq_playing() { return seq.playing() ? 1 : 0; }
EXPORT(og_seq_current) int og_seq_current() { return seq.current_step(); }
EXPORT(og_seq_count) int og_seq_count() { return (int)seq.step_count(); }

// ---- grooves, as the PATTERN knob and ROLL pick them ----
// Cued: a groove starts when the playing one ends (at once when stopped).
EXPORT(og_groove_count) int og_groove_count() { return kNumFactoryGrooves; }
EXPORT(og_groove_cue) void og_groove_cue(int i) {
  ChoirGroove g;
  FactoryGroove(i, &g);
  seq.Cue(g);
}
EXPORT(og_groove_roll) void og_groove_roll(int seed) {
  ChoirGroove g;
  RollGroove((uint32_t)seed, &g);
  seq.Cue(g);
}
// Bit s is step s. Returned as an int; a page reads it with >>> 0.
EXPORT(og_next_hits) int og_next_hits(int c) {
  return (c >= 0 && c < NUM_CRITTERS) ? (int)seq.next_groove().hits[c] : 0;
}
EXPORT(og_play_hits) int og_play_hits(int c) {
  return (c >= 0 && c < NUM_CRITTERS) ? (int)seq.groove().hits[c] : 0;
}
// The degree a critter sings on a step of the groove that plays next.
EXPORT(og_next_degree) int og_next_degree(int c, int step) {
  if (c < 0 || c >= NUM_CRITTERS || step < 0 || step >= ChoirGroove::kMaxSteps) return 0;
  return seq.next_groove().degree[c][step];
}
EXPORT(og_next_set_hit) void og_next_set_hit(int c, int step, int on) {
  seq.set_next_hit(c, step, on != 0);
}
