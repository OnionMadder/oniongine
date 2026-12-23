// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine sequencer test: a stand-in voice records every note-on and
// note-off with the sample it landed on, and the test checks them against
// the exact samples they should fall on. Audio is rendered in odd block
// sizes, so the timing is proven not to depend on how a front end chunks it.
//
//   g++ -O2 -std=c++17 -Iengine engine/sequencer.cc engine/patterns.cc tools/seq_test.cc -o seq_test
#include <stdio.h>
#include <string.h>
#include <vector>
#include "sequencer.h"
#include "patterns.h"

using namespace oniongine;

static int failures = 0;
static void check(bool ok, const char* what) {
  printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
  if (!ok) ++failures;
}

struct Event {
  long at;
  char kind;  // 'n' on, 'f' off
  float note = 0;
  bool accent = false, slide = false;
  bool operator==(const Event& o) const {
    return at == o.at && kind == o.kind &&
           (kind == 'f' || (note == o.note && accent == o.accent && slide == o.slide));
  }
};

class RecordingVoice : public Voice {
 public:
  long now = 0;
  std::vector<Event> events;
  void Init(float) override {}
  int num_params() const override { return 0; }
  const ParamInfo& param_info(int) const override { static ParamInfo p{"", "", 0}; return p; }
  void set_param(int, float) override {}
  void NoteOn(float note, bool accent, bool slide) override { events.push_back({now, 'n', note, accent, slide}); }
  void NoteOff() override { events.push_back({now, 'f', 0, false, false}); }
  void Render(float* out, int n) override { memset(out, 0, n * sizeof(float)); now += n; }
};

static void run(Sequencer& seq, RecordingVoice& v, long samples, int block) {
  float buf[512];
  while (samples > 0) {
    const int n = samples < block ? (int)samples : block;
    seq.Process(v, buf, n);
    samples -= n;
  }
}

static bool same(const std::vector<Event>& got, const std::vector<Event>& want, const char* name) {
  bool ok = got.size() == want.size();
  for (size_t i = 0; ok && i < got.size(); ++i) ok = got[i] == want[i];
  if (!ok) {
    printf("  %s: got", name);
    for (auto& e : got) printf(" %c@%ld", e.kind, e.at);
    printf("\n  %s: want", name);
    for (auto& e : want) printf(" %c@%ld", e.kind, e.at);
    printf("\n");
  }
  return ok;
}

static Step S(int note, bool accent = false, bool slide = false, bool rest = false) {
  Step s; s.note = (int8_t)note; s.accent = accent; s.slide = slide; s.rest = rest; return s;
}

int main() {
  const float sr = 48000.0f;

  // 1. Internal clock, 120 BPM: a 16th is exactly 6000 samples at 48 kHz.
  //    note, rest, slid note, accent; twice round, in 37-sample blocks.
  for (int block : {37, 128, 1}) {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(120); seq.set_root(45); seq.set_length(4);
    seq.set_step(0, S(0)); seq.set_step(1, S(0, false, false, true));
    seq.set_step(2, S(7, false, true)); seq.set_step(3, S(12, true));
    seq.Start();
    run(seq, v, 6000 * 8, block);
    const std::vector<Event> want = {
        {0, 'n', 45, false, false},     {3000, 'f'},
        {12000, 'n', 52, false, true},  {15000, 'f'},
        {18000, 'n', 57, true, false},  {21000, 'f'},
        {24000, 'n', 45, false, false}, {27000, 'f'},
        {36000, 'n', 52, false, true},  {39000, 'f'},
        {42000, 'n', 57, true, false},  {45000, 'f'},
    };
    char name[80];
    snprintf(name, sizeof name, "steps land on their exact samples (blocks of %d)", block);
    check(same(v.events, want, name), name);
  }

  // 2. A step followed by a slid step holds its gate, so the voice glides.
  {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(120); seq.set_root(45); seq.set_length(2);
    seq.set_step(0, S(0)); seq.set_step(1, S(5, false, true));
    seq.Start();
    run(seq, v, 12000, 64);
    const std::vector<Event> want = {{0, 'n', 45, false, false}, {6000, 'n', 50, false, true}, {9000, 'f'}};
    check(same(v.events, want, "slide"), "a slid step keeps the gate up through it");
  }

  // 3. Gate length a quarter of a step.
  {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(120); seq.set_length(1); seq.set_step(0, S(0));
    seq.set_gate_length(0.25f);
    seq.Start();
    run(seq, v, 12000, 100);
    const std::vector<Event> want = {{0, 'n', 45}, {1500, 'f'}, {6000, 'n', 45}, {7500, 'f'}};
    check(same(v.events, want, "gate"), "gate length follows set_gate_length");
  }

  // 4. Outside clock: pulses every 5000 samples. The first step has no
  //    period yet so its gate waits for the next pulse; after that the gate
  //    is half the measured period. The internal tempo is ignored.
  {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(300); seq.set_length(2);
    seq.set_step(0, S(0)); seq.set_step(1, S(3));
    seq.set_external_clock(true);
    seq.Start();
    for (int pulse = 0; pulse < 3; ++pulse) {
      seq.Clock();
      run(seq, v, 5000, 33);
    }
    const std::vector<Event> want = {
        {0, 'n', 45}, {5000, 'n', 48}, {7500, 'f'}, {10000, 'n', 45}, {12500, 'f'}};
    check(same(v.events, want, "external"), "outside clock starts steps and measures the gate");
  }

  // 5. Stop releases the note and the sequencer stays quiet.
  {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(120); seq.set_length(1); seq.set_step(0, S(0));
    seq.set_gate_length(0.95f);
    seq.Start();
    run(seq, v, 1000, 50);
    seq.Stop(v);
    run(seq, v, 20000, 50);
    const std::vector<Event> want = {{0, 'n', 45}, {1000, 'f'}};
    check(same(v.events, want, "stop") && seq.current_step() == -1, "Stop releases the note and nothing plays after");
  }

  // 6. Randomize: the same seed gives the same line, another seed does not,
  //    and every note is in the scale.
  {
    Sequencer a, b, c;
    a.Init(sr); b.Init(sr); c.Init(sr);
    a.Randomize(1234); b.Randomize(1234); c.Randomize(99);
    bool same_ab = true, diff_ac = false, in_scale = true;
    const int ok_notes[] = {0, 3, 5, 7, 10, 12, 15, 17, 19};
    for (int i = 0; i < 16; ++i) {
      const Step &x = a.step(i), &y = b.step(i), &z = c.step(i);
      same_ab &= x.note == y.note && x.accent == y.accent && x.slide == y.slide && x.rest == y.rest;
      diff_ac |= x.note != z.note || x.accent != z.accent || x.slide != z.slide || x.rest != z.rest;
      bool found = false;
      for (int n : ok_notes) found |= x.note == n;
      in_scale &= found;
    }
    check(same_ab, "Randomize: the same seed gives the same line");
    check(diff_ac, "Randomize: a different seed gives a different line");
    check(in_scale, "Randomize: every note is in the scale");
  }

  // 7. A line cued while playing waits for the current line to finish, so
  //    the change lands on the one. Two-step line of A, cue a line of C
  //    during its first step: the second step still plays A's, then C's.
  {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(120); seq.set_root(45); seq.set_length(2);
    seq.set_step(0, S(0)); seq.set_step(1, S(2));
    seq.Start();
    run(seq, v, 1000, 50);
    const Step other[3] = {S(3), S(5), S(7)};
    seq.Cue(other, 3);
    bool waiting = seq.cued() && seq.length() == 2;
    run(seq, v, 6000 * 5 - 1000, 50);
    const std::vector<Event> want = {
        {0, 'n', 45}, {3000, 'f'}, {6000, 'n', 47}, {9000, 'f'},
        {12000, 'n', 48}, {15000, 'f'}, {18000, 'n', 50}, {21000, 'f'},
        {24000, 'n', 52}, {27000, 'f'}};
    check(waiting && same(v.events, want, "cue") && !seq.cued() && seq.length() == 3,
          "a cued line starts on the one after the current line ends");
  }

  // 8. The last step of the old line looks ahead into the cued line: if the
  //    cued line's first step slides, the gate is held into it.
  {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(120); seq.set_root(45); seq.set_length(2);
    seq.set_step(0, S(0)); seq.set_step(1, S(2));
    seq.Start();
    run(seq, v, 1000, 64);   // the line has started; a cue now waits
    const Step other[2] = {S(7, false, true), S(0)};
    seq.Cue(other, 2);
    run(seq, v, 6000 * 3 - 1000, 64);
    const std::vector<Event> want = {
        {0, 'n', 45}, {3000, 'f'}, {6000, 'n', 47}, {12000, 'n', 52, false, true}, {15000, 'f'}};
    check(same(v.events, want, "cue slide"), "the old line's last step glides into a cued slid step");
  }

  // 9. Cued while stopped: loads at once.
  {
    Sequencer seq; RecordingVoice v;
    seq.Init(sr); seq.set_bpm(120); seq.set_root(45);
    const Step other[1] = {S(9)};
    seq.Cue(other, 1);
    bool now = !seq.cued() && seq.length() == 1 && seq.step(0).note == 9;
    seq.Start();
    run(seq, v, 6000, 64);
    const std::vector<Event> want = {{0, 'n', 54}, {3000, 'f'}};
    check(now && same(v.events, want, "cue stopped"), "a line cued while stopped loads at once");
  }

  // 10. The built-in lines are PICKLE's five, 16 steps each, in order.
  {
    const char* names[] = {"squelch", "rubber", "scream", "slow", "rumble"};
    const int roots[] = {45, 43, 45, 40, 33};
    bool ok = kNumFactoryLines == 5;
    for (int i = 0; ok && i < 5; ++i) {
      const Line& l = factory_line(i);
      ok = strcmp(l.name, names[i]) == 0 && l.root == roots[i] && l.length == 16 && l.steps[0].note == 0;
    }
    check(ok && factory_line(2).steps[14].note == 19 && factory_line(3).steps[15].rest,
          "the built-in lines are PICKLE's five");
  }

  printf(failures ? "%d FAILED\n" : "all sequencer checks passed\n", failures);
  return failures ? 1 : 0;
}
