// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine drums for the browser: the drum kit and the drum sequencer,
// the same engine code the ESP32 runs, compiled to their own WebAssembly
// file (web/out/oniongine_drums.wasm) so the acid module's file is untouched.
// All audio goes through the sequencer; when it is stopped, pads still play.
#include "drum_kit.h"
#include "drum_sequencer.h"
#include "drum_patterns.h"

using namespace oniongine;

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

static DrumKit kit;
static DrumSequencer seq;
static float output[1024];

// ---- the kit ----
EXPORT(og_init) void og_init(float sample_rate) {
  kit.Init(sample_rate);
  seq.Init(sample_rate);
}
EXPORT(og_num_params) int og_num_params() { return kit.num_params(); }
EXPORT(og_param_default) float og_param_default(int i) {
  return kit.param_info(i).default_value;
}
EXPORT(og_set_param) void og_set_param(int i, float v) { kit.set_param(i, v); }
EXPORT(og_num_drums) int og_num_drums() { return NUM_DRUMS; }
EXPORT(og_trigger) void og_trigger(int drum, int accent) {
  if (drum >= 0 && drum < NUM_DRUMS) kit.Trigger((Drum)drum, accent != 0);
}
// A General MIDI drum note (36 kick, 38 snare, 42 closed hat...).
EXPORT(og_note_on) void og_note_on(float note, int accent) {
  kit.NoteOn(note, accent != 0, false);
}
EXPORT(og_hits) int og_hits() { return (int)kit.hit_count(); }
EXPORT(og_output) float* og_output() { return output; }
// Renders n samples (at most 1024) into og_output(), through the sequencer.
EXPORT(og_render) void og_render(int n) {
  seq.Process(kit, output, n > 1024 ? 1024 : n);
}

// ---- the drum sequencer ----
EXPORT(og_seq_max_steps) int og_seq_max_steps() { return DrumSequencer::kMaxSteps; }
EXPORT(og_seq_set_hit) void og_seq_set_hit(int drum, int step, int on) {
  seq.set_hit(drum, step, on != 0);
}
EXPORT(og_seq_set_accent) void og_seq_set_accent(int step, int on) {
  seq.set_accent(step, on != 0);
}
EXPORT(og_seq_set_length) void og_seq_set_length(int n) { seq.set_length(n); }
EXPORT(og_seq_set_bpm) void og_seq_set_bpm(float bpm) { seq.set_bpm(bpm); }
// 0 straight .. 1 a triplet shuffle; on either clock (BEETS' SWING knob)
EXPORT(og_seq_set_swing) void og_seq_set_swing(float amount) { seq.set_swing(amount); }
EXPORT(og_seq_set_external) void og_seq_set_external(int on) { seq.set_external_clock(on != 0); }
EXPORT(og_seq_clock) void og_seq_clock() { seq.Clock(); }
EXPORT(og_seq_start) void og_seq_start() { seq.Start(); }
EXPORT(og_seq_stop) void og_seq_stop() { seq.Stop(); }
EXPORT(og_seq_playing) int og_seq_playing() { return seq.playing() ? 1 : 0; }
EXPORT(og_seq_current) int og_seq_current() { return seq.current_step(); }
EXPORT(og_seq_count) int og_seq_count() { return (int)seq.step_count(); }
EXPORT(og_seq_reset) void og_seq_reset() { seq.Reset(); }

// ---- beats, as the module's PATTERN knob picks them ----
// A built-in beat is cued: it starts when the playing beat ends (at once
// when stopped). A page's step grid shows and edits the beat that plays
// next (the cued one while it waits), through og_next_*.
EXPORT(og_beat_count) int og_beat_count() { return kNumFactoryBeats; }
EXPORT(og_beat_cue) void og_beat_cue(int i) {
  DrumPattern p;
  FactoryBeat(i, &p);
  seq.Cue(p);
}
// Bit s is step s. Returned as an int; a page reads it with >>> 0.
EXPORT(og_next_hits) int og_next_hits(int drum) {
  return (drum >= 0 && drum < NUM_DRUMS) ? (int)seq.next_pattern().hits[drum] : 0;
}
// The beat playing now (not the cued one), so a page can light each drum
// as its step plays.
EXPORT(og_play_hits) int og_play_hits(int drum) {
  return (drum >= 0 && drum < NUM_DRUMS) ? (int)seq.pattern().hits[drum] : 0;
}
EXPORT(og_play_accents) int og_play_accents() { return (int)seq.pattern().accent; }
EXPORT(og_next_accents) int og_next_accents() { return (int)seq.next_pattern().accent; }
EXPORT(og_next_set_hit) void og_next_set_hit(int drum, int step, int on) {
  seq.set_next_hit(drum, step, on != 0);
}
EXPORT(og_next_set_accent) void og_next_set_accent(int step, int on) {
  seq.set_next_accent(step, on != 0);
}
