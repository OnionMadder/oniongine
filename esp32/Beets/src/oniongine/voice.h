// GENERATED COPY of engine/voice.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine: what every voice looks like from the outside.
// A front end (the browser page, the ESP32) only ever talks to a voice
// through this: knobs as 0..1 values, notes on and off, and blocks of audio.
#pragma once

namespace oniongine {

struct ParamInfo {
  const char* id;      // stable name for code and presets, e.g. "cutoff"
  const char* label;   // what the panel prints, e.g. "CUTOFF"
  float default_value; // 0..1
};

class Voice {
 public:
  virtual void Init(float sample_rate) = 0;

  virtual int num_params() const = 0;
  virtual const ParamInfo& param_info(int index) const = 0;
  // Every knob is 0..1; the voice decides what the range means.
  virtual void set_param(int index, float value) = 0;

  // note: MIDI note number, fractional allowed (a V/OCT input is fractional).
  // accent and slide are the two extra gates an acid line uses; a voice that
  // has no use for them ignores them.
  virtual void NoteOn(float note, bool accent, bool slide) = 0;
  virtual void NoteOff() = 0;

  // Writes n mono samples, about -1..1, into out.
  virtual void Render(float* out, int n) = 0;

 protected:
  // Not virtual and not public: voices live in static storage and are never
  // deleted through this type, which keeps new/delete out of the builds.
  ~Voice() {}
};

}  // namespace oniongine
