// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine for the browser: the same engine code the ESP32 runs, compiled
// to WebAssembly and called from an audio worklet. All audio goes through
// the sequencer; when it is stopped, notes sent straight to the voice play.
#include "acid_voice.h"
#include "sequencer.h"
#include "patterns.h"

using namespace oniongine;

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

static AcidVoice voice;
static Sequencer seq;
static float output[1024];

// ---- the voice ----
EXPORT(og_init) void og_init(float sample_rate) {
  voice.Init(sample_rate);
  seq.Init(sample_rate);
}
EXPORT(og_num_params) int og_num_params() { return voice.num_params(); }
EXPORT(og_param_default) float og_param_default(int i) {
  return voice.param_info(i).default_value;
}
EXPORT(og_set_param) void og_set_param(int i, float v) { voice.set_param(i, v); }
EXPORT(og_note_on) void og_note_on(float note, int accent, int slide) {
  voice.NoteOn(note, accent != 0, slide != 0);
}
EXPORT(og_note_off) void og_note_off() { voice.NoteOff(); }
EXPORT(og_output) float* og_output() { return output; }
// Renders n samples (at most 1024) into og_output(), through the sequencer.
EXPORT(og_render) void og_render(int n) {
  seq.Process(voice, output, n > 1024 ? 1024 : n);
}

// ---- the sequencer ----
// A step's flags: 1 accent, 2 slide, 4 rest.
EXPORT(og_seq_set_step) void og_seq_set_step(int i, int note, int flags) {
  Step s;
  s.note = (int8_t)note;
  s.accent = flags & 1;
  s.slide = flags & 2;
  s.rest = flags & 4;
  seq.set_step(i, s);
}
// Returns note * 8 + flags, so a page can show a line the engine wrote.
EXPORT(og_seq_get_step) int og_seq_get_step(int i) {
  const Step& s = seq.step(i);
  return s.note * 8 + (s.accent ? 1 : 0) + (s.slide ? 2 : 0) + (s.rest ? 4 : 0);
}
EXPORT(og_seq_max_steps) int og_seq_max_steps() { return Sequencer::kMaxSteps; }
EXPORT(og_seq_set_length) void og_seq_set_length(int n) { seq.set_length(n); }
EXPORT(og_seq_set_root) void og_seq_set_root(float note) { seq.set_root(note); }
EXPORT(og_seq_set_bpm) void og_seq_set_bpm(float bpm) { seq.set_bpm(bpm); }
EXPORT(og_seq_set_gate) void og_seq_set_gate(float fraction) { seq.set_gate_length(fraction); }
EXPORT(og_seq_set_external) void og_seq_set_external(int on) { seq.set_external_clock(on != 0); }
EXPORT(og_seq_clock) void og_seq_clock() { seq.Clock(); }
EXPORT(og_seq_randomize) void og_seq_randomize(int seed) { seq.Randomize((uint32_t)seed); }
EXPORT(og_seq_start) void og_seq_start() { seq.Start(); }
EXPORT(og_seq_stop) void og_seq_stop() { seq.Stop(voice); }
EXPORT(og_seq_playing) int og_seq_playing() { return seq.playing() ? 1 : 0; }
EXPORT(og_seq_current) int og_seq_current() { return seq.current_step(); }
EXPORT(og_seq_count) int og_seq_count() { return (int)seq.step_count(); }

// ---- lines, as the hardware's PATTERN knob and ROLL button use them ----
// A line is built into a scratch buffer, read back if wanted, then cued: it
// starts when the playing line ends (at once when stopped).
static Step scratch[Sequencer::kMaxSteps];
static int scratch_length = 16;
static const int kHomeRoot = 45;   // the root a built-in line's key is measured from (A2)

EXPORT(og_line_count) int og_line_count() { return kNumFactoryLines; }
// Built-in line i, moved to its own key relative to A2, as the ESP32 does.
EXPORT(og_line_factory) int og_line_factory(int i) {
  const Line& l = factory_line(i);
  scratch_length = l.length;
  for (int s = 0; s < l.length; ++s) {
    scratch[s] = l.steps[s];
    scratch[s].note = (int8_t)(scratch[s].note + l.root - kHomeRoot);
  }
  return scratch_length;
}
EXPORT(og_line_random) int og_line_random(int seed, int length) {
  scratch_length = length < 1 ? 1 : (length > Sequencer::kMaxSteps ? Sequencer::kMaxSteps : length);
  RandomLine((uint32_t)seed, scratch, scratch_length);
  return scratch_length;
}
// note * 8 + flags (1 accent, 2 slide, 4 rest); note may be negative.
EXPORT(og_line_get) int og_line_get(int i) {
  const Step& s = scratch[i < 0 ? 0 : (i >= Sequencer::kMaxSteps ? Sequencer::kMaxSteps - 1 : i)];
  return s.note * 8 + (s.accent ? 1 : 0) + (s.slide ? 2 : 0) + (s.rest ? 4 : 0);
}
EXPORT(og_seq_cue) void og_seq_cue() { seq.Cue(scratch, scratch_length); }
