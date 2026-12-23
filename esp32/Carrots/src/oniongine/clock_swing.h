// GENERATED COPY of engine/clock_swing.h: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine: SWING on an outside clock, shared by the drum and the choir
// sequencers. One pulse is one 16th. An even step plays on its pulse; the odd
// one after it is held back by swing/3 of the time between pulses, which is
// where the sequencers' own clocks put it (full swing splits a pair 2 to 1).
#pragma once
#include <stdint.h>

namespace oniongine {

class ClockSwing {
 public:
  // Forgets the pulses so far: a new clock, or a fresh start.
  void Reset() {
    late_ = -1;
    since_ = gap_ = last_gap_ = 0;
    heard_ = false;
  }

  // A pulse has come in for a step. Says how many samples late to play it.
  int32_t Pulse(bool odd_step, float swing) {
    last_gap_ = gap_;
    gap_ = heard_ ? since_ : 0;   // 0: not known yet
    heard_ = true;
    since_ = 0;
    // The shorter of the last two gaps, so a clock that stops for a while and
    // comes back does not hold the next step back by a third of the pause.
    const int32_t gap = last_gap_ > 0 && last_gap_ < gap_ ? last_gap_ : gap_;
    return odd_step ? (int32_t)((float)gap * swing * (1.0f / 3.0f) + 0.5f) : 0;
  }

  // The step being held back, if there is one.
  void Hold(int32_t samples) { late_ = samples; }
  void Release() { late_ = -1; }
  bool holding() const { return late_ >= 0; }
  int32_t late() const { return late_; }

  // n samples have gone by.
  void Pass(int32_t n) {
    if (since_ < (1 << 28)) since_ += n;
    if (late_ > 0) late_ -= n;
  }

 private:
  int32_t late_ = -1;       // samples until the held step plays, -1 for none
  int32_t since_ = 0;       // since the last pulse
  int32_t gap_ = 0, last_gap_ = 0;
  bool heard_ = false;
};

}  // namespace oniongine
