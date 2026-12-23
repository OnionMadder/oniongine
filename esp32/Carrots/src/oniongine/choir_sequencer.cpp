// GENERATED COPY of engine/choir_sequencer.cc: edit that file and run tools/sync_esp32.py
// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
#include "choir_sequencer.h"
#include "dsp.h"

namespace oniongine {

void ChoirSequencer::Init(float sample_rate) {
  sr_ = sample_rate;
  groove_ = ChoirGroove();
  cue_ = ChoirGroove();
  has_cue_ = false;
  bpm_ = 110.0f;
  swing_ = 0.0f;
  playing_ = external_ = pending_clock_ = false;
  next_ = current_ = 0;
  step_count_ = 0;
  until_step_ = 0;
  held_.Reset();
  reset_waits_ = false;
}

static int clamp_length(int n) {
  return n < 1 ? 1 : (n > ChoirGroove::kMaxSteps ? ChoirGroove::kMaxSteps : n);
}

void ChoirSequencer::Cue(const ChoirGroove& groove) {
  cue_ = groove;
  cue_.length = clamp_length(cue_.length);
  has_cue_ = true;
  if (!playing_) {
    groove_ = cue_;
    has_cue_ = false;
  }
}

void ChoirSequencer::set_next_hit(int critter, int step, bool on) {
  if (critter < 0 || critter >= NUM_CRITTERS || step < 0 || step >= kMaxSteps) return;
  uint32_t& mask = has_cue_ ? cue_.hits[critter] : groove_.hits[critter];
  if (on) mask |= 1u << step;
  else mask &= ~(1u << step);
}

void ChoirSequencer::set_bpm(float bpm) { bpm_ = clampf(bpm, 20.0f, 400.0f); }
void ChoirSequencer::set_swing(float amount) { swing_ = clampf(amount, 0.0f, 1.0f); }

void ChoirSequencer::set_external_clock(bool on) {
  external_ = on;
  pending_clock_ = false;
  held_.Reset();
  reset_waits_ = false;
}

void ChoirSequencer::Clock() {
  if (external_) pending_clock_ = true;
}

void ChoirSequencer::Start() {
  if (has_cue_) {
    groove_ = cue_;
    has_cue_ = false;
  }
  playing_ = true;
  next_ = 0;
  until_step_ = 0;
  held_.Reset();
  reset_waits_ = false;
}

void ChoirSequencer::Stop() { playing_ = false; }

// Swing lengthens each even 16th and shortens the odd one after it by the
// same amount, so every pair of steps still takes two steps' time. At full
// swing the pair splits 2:1, a triplet shuffle.
int ChoirSequencer::step_samples(int step) const {
  const float base = sr_ * 15.0f / bpm_;
  const float shift = swing_ * (1.0f / 3.0f);
  return (int)(base * ((step & 1) ? 1.0f - shift : 1.0f + shift) + 0.5f);
}

void ChoirSequencer::StartStep(CritterChoir& choir) {
  if (has_cue_ && next_ == 0) {
    groove_ = cue_;
    has_cue_ = false;
  }
  if (next_ >= groove_.length) next_ = 0;
  const uint32_t bit = 1u << next_;
  for (int c = 0; c < NUM_CRITTERS; ++c)
    if (groove_.hits[c] & bit) choir.Sing((Critter)c, groove_.degree[c][next_]);
  until_step_ = external_ ? 0x7fffffff : step_samples(next_);
  current_ = next_;
  next_ = (next_ + 1) % groove_.length;
  ++step_count_;
  if (reset_waits_) {
    reset_waits_ = false;
    next_ = 0;
  }
}

void ChoirSequencer::Process(CritterChoir& choir, float* out, int n) {
  int done = 0;
  while (done < n) {
    int run = n - done;
    const bool pulse = external_ && pending_clock_;
    pending_clock_ = false;
    if (playing_ && external_) {
      if (pulse) {
        // the clock sped up and caught a held step: it plays now, not never
        if (held_.holding()) {
          held_.Release();
          StartStep(choir);
        }
        const int32_t late = held_.Pulse(next_ & 1, swing_);
        if (late > 0) held_.Hold(late);
        else StartStep(choir);
      } else if (held_.late() == 0) {
        held_.Release();
        StartStep(choir);
      }
      if (held_.late() > 0 && held_.late() < run) run = held_.late();
    } else if (playing_) {
      if (until_step_ <= 0) StartStep(choir);
      if (until_step_ < run) run = until_step_;
    }
    choir.Render(out + done, run);
    done += run;
    if (external_) held_.Pass(run);
    else if (playing_) until_step_ -= run;
  }
}

// ---- the grooves ----
// One line per critter, one character per step: '.' a rest, '0' to '7' a
// degree of the scale (0 the key, 5 the key an octave up).
struct GrooveText {
  const char* name;
  const char* row[NUM_CRITTERS];   // BIG, MID, LIL
};

static const GrooveText kGrooves[kNumFactoryGrooves] = {
  {"chatter",
   {"0.......0...3...",
    "..2.2...4.2.....",
    "....5.6.....7.5."}},
  {"march",
   {"0...0...0...0...",
    "..3...3...4...2.",
    "5.......7......."}},
  {"call and answer",
   {"0.......3.......",
    "2.3.4...........",
    "........4.3.2..."}},
  {"lullaby",
   {"0...............",
    "2.......1.......",
    "....4.......3..."}},
  {"squabble",
   {"0.0...0.0...0...",
    "...2.2...3...2.3",
    ".5..6..5..7..6.."}},
  {"parade",
   {"0...3...4...3...",
    "2.4.2.4.3.4.3.2.",
    "......7.......5."}},
  {"night song",
   {"0.......2.......",
    "....3.......1...",
    "..5.......4....6"}},
  {"hiccups",
   {"0.....0.....0...",
    ".4...........4..",
    "...7.7...7.7...."}},
};

static void parse(const GrooveText& t, ChoirGroove* out) {
  *out = ChoirGroove();
  out->length = 16;
  for (int c = 0; c < NUM_CRITTERS; ++c) {
    for (int s = 0; s < 16 && t.row[c][s]; ++s) {
      const char ch = t.row[c][s];
      if (ch >= '0' && ch <= '7') {
        out->hits[c] |= 1u << s;
        out->degree[c][s] = (uint8_t)(ch - '0');
      } else {
        // a rest keeps a degree too, so a step switched on in the grid
        // sings something that fits the groove: the critter's last note
        out->degree[c][s] = s > 0 ? out->degree[c][s - 1] : 0;
      }
    }
  }
}

void FactoryGroove(int index, ChoirGroove* out) {
  if (index < 0) index = 0;
  if (index >= kNumFactoryGrooves) index = kNumFactoryGrooves - 1;
  parse(kGrooves[index], out);
}

const char* factory_groove_name(int index) {
  if (index < 0 || index >= kNumFactoryGrooves) return "";
  return kGrooves[index].name;
}

void RollGroove(uint32_t seed, ChoirGroove* out) {
  Noise r;
  r.state = seed ? seed : 1u;
  for (int i = 0; i < 4; ++i) r.Next();
  auto u = [&]() { return 0.5f + 0.5f * r.Next(); };
  *out = ChoirGroove();
  out->length = 16;
  // BIG on the beats it likes, MID busy, LIL in the gaps
  static const float kChance[NUM_CRITTERS][4] = {
    {0.85f, 0.05f, 0.35f, 0.1f},   // by step % 4: on the beat .. the last 16th
    {0.3f, 0.25f, 0.55f, 0.35f},
    {0.1f, 0.4f, 0.2f, 0.45f},
  };
  static const int kLow[NUM_CRITTERS] = {0, 1, 3};
  static const int kSpan[NUM_CRITTERS] = {4, 5, 5};
  for (int c = 0; c < NUM_CRITTERS; ++c) {
    int last = kLow[c];
    for (int s = 0; s < 16; ++s) {
      if (u() < kChance[c][s & 3]) {
        out->hits[c] |= 1u << s;
        last = kLow[c] + (int)(u() * kSpan[c] * 0.999f);
      }
      out->degree[c][s] = (uint8_t)last;
    }
  }
  out->hits[BIG] |= 1u;   // the groove always starts on the one
  out->degree[BIG][0] = 0;
}

}  // namespace oniongine
