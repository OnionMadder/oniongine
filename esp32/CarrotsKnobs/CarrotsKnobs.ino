// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// CARROTS with knobs: the critter choir on a stripboard module.
//
// Parts: a 38-pin ESP32-WROOM-32E
// DevKit, a PCM5102A DAC board, eight B10K pots, a ROLL button, and CLOCK,
// RESET, PATTERN CV and CHATTER CV jacks. The DAC's own 3.5 mm jack is OUT.
// The controls are the CARROTS PCB's; only the pins differ (that one is an
// ESP32-S3).
//
// THE DAC PINS ARE NOT THE SAME AS Carrots.ino's. On the stripboard the DAC plugs in
// facing the other way, so its wires land on BCK 14, DIN 27, LCK 26.
//
// - CLOCK: one pulse per 16th. With no pulse for 4 seconds it goes back to
//   its own 110 BPM, starting from step 1. SWING only works on its own clock.
// - PATTERN picks one of the 8 grooves, ROLL makes up a new one. Either
//   starts when the playing groove reaches its end. A rolled groove stays
//   until PATTERN lands on a different groove, or ROLL is pressed again.
// - The CVs are 0 to 5 V, added to their knobs.
//
// Board "ESP32 Dev Module", Arduino-ESP32 core 3.0 or later. Upload at 115200.
// Wi-Fi must stay off: four of the analog pins stop reading while it is on.
//
// The engine sources in src/oniongine/ are COPIES made by
// tools/sync_esp32.py from engine/. Edit engine/, then run the sync.

#include <ESP_I2S.h>
#include "src/oniongine/critter_choir.h"
#include "src/oniongine/choir_sequencer.h"

// ---------------- pins ----------------
const int PIN_I2S_BCK = 14;
const int PIN_I2S_WS = 26;    // LCK on the DAC board
const int PIN_I2S_DOUT = 27;  // DIN on the DAC board
const int PIN_CLOCK = 18;     // through a transistor: a pulse reads LOW
const int PIN_RESET = 16;     // the same
const int PIN_ROLL = 21;      // button to ground: LOW while pressed

enum Analog { A_TUNE, A_SIZE, A_MOOD, A_CHATTER, A_DECAY, A_CHORUS, A_PATTERN, A_SWING,
              A_PATTERN_CV, A_CHATTER_CV, NUM_ANALOG };
const int ANALOG_PIN[NUM_ANALOG] = {36, 39, 32, 33, 34, 35, 25, 4, 15, 13};
const char* const ANALOG_NAME[NUM_ANALOG] = {"TUNE", "SIZE", "MOOD", "CHATTER", "DECAY", "CHORUS",
                                             "PATTERN", "SWING", "PATTERN CV", "CHATTER CV"};

// ---------------- audio ----------------
const int SAMPLE_RATE = 48000;
const int BLOCK = 32;
// 0.5 suits headphones. Into the rack, try 1.0: the DAC tops out near
// +/-3 V, a bit quieter than most modules.
const float VOLUME = 0.5f;
const uint32_t BUDGET_US = (uint32_t)(1000000.0f * BLOCK / SAMPLE_RATE);  // 666 us
const uint32_t CLOCK_GONE_MS = 4000;

static oniongine::CritterChoir choir;
static oniongine::ChoirSequencer seq;
static I2SClass i2s;

// written by knobs_task (0..1 each), read by the audio task between blocks
static volatile float level[NUM_ANALOG] = {};
static volatile uint32_t rolls = 0;

// counted by the interrupts, taken by the audio task
static volatile uint32_t clock_pulses = 0;
static volatile uint32_t reset_pulses = 0;
static volatile uint32_t clock_last_us = 0;
static volatile uint32_t reset_last_us = 0;

// set by the audio task, read and cleared by loop()
static volatile uint32_t busy_total_us = 0;
static volatile uint32_t busy_max_us = 0;
static volatile uint32_t blocks = 0;
static volatile int groove_shown = 0;   // -1 while a rolled groove is in
static volatile bool clocked = false;

// The transistors square the edges up; 1 ms of deafness kills any bounce.
void IRAM_ATTR on_clock() {
  const uint32_t now = micros();
  if (now - clock_last_us > 1000) {
    clock_last_us = now;
    clock_pulses = clock_pulses + 1;
  }
}
void IRAM_ATTR on_reset() {
  const uint32_t now = micros();
  if (now - reset_last_us > 1000) {
    reset_last_us = now;
    reset_pulses = reset_pulses + 1;
  }
}

static float clamp01(float x) { return x < 0.0f ? 0.0f : (x > 1.0f ? 1.0f : x); }

// A knob split into n zones that does not flutter on a line between two: it
// has to move an eighth of a zone past the line before the zone changes.
static int zone_of(float x, int n, int now) {
  const float at = clamp01(x) * n;
  if (now >= 0 && at > now - 0.125f && at < now + 1.125f) return now;
  const int z = (int)at;
  return z >= n ? n - 1 : z;
}

// Reads every knob and CV, averaged and smoothed, on the core the audio is
// not using.
static void knobs_task(void*) {
  float smooth[NUM_ANALOG] = {};
  bool first = true;
  bool roll_was_down = false;
  uint32_t roll_changed = 0;
  for (;;) {
    for (int a = 0; a < NUM_ANALOG; ++a) {
      uint32_t sum = 0;
      for (int i = 0; i < 8; ++i) sum += analogReadMilliVolts(ANALOG_PIN[a]);
      const float mv = (float)sum / 8.0f;
      // The ESP32 cannot see the bottom 0.15 V or the top of its range, so
      // both ends are pulled in: fully down is 0 and fully up is 1.
      const bool cv = a >= A_PATTERN_CV;
      const float x = clamp01((mv - 160.0f) / ((cv ? 3000.0f : 3050.0f) - 160.0f));
      smooth[a] = first ? x : smooth[a] + 0.35f * (x - smooth[a]);
      level[a] = smooth[a];
    }
    first = false;

    const bool down = digitalRead(PIN_ROLL) == LOW;
    const uint32_t now = millis();
    if (down != roll_was_down && now - roll_changed > 30) {
      roll_was_down = down;
      roll_changed = now;
      if (down) rolls = rolls + 1;
    }
    delay(4);
  }
}

static void audio_task(void*) {
  float block[BLOCK];
  int16_t frames[BLOCK * 2];
  int groove_now = 0;
  int chorus_now = -1;
  uint32_t rolls_seen = 0, clocks_seen = 0, clocks_ready = 0, resets_seen = 0;
  uint32_t clock_heard_ms = 0;
  bool external = false;
  for (;;) {
    // ---- knobs ----
    choir.set_param(oniongine::CH_TUNE, level[A_TUNE]);
    choir.set_param(oniongine::CH_SIZE, level[A_SIZE]);
    choir.set_param(oniongine::CH_MOOD, level[A_MOOD]);
    choir.set_param(oniongine::CH_CHATTER, clamp01(level[A_CHATTER] + level[A_CHATTER_CV]));
    choir.set_param(oniongine::CH_DECAY, level[A_DECAY]);
    seq.set_swing(level[A_SWING]);
    const int chorus = zone_of(level[A_CHORUS], oniongine::NUM_CHORUS_MODES, chorus_now);
    if (chorus != chorus_now) {
      chorus_now = chorus;
      choir.set_param(oniongine::CH_CHORUS, (chorus + 0.5f) / oniongine::NUM_CHORUS_MODES);
    }

    // ---- grooves: cued, they start when the playing one ends ----
    const int groove = zone_of(level[A_PATTERN] + level[A_PATTERN_CV],
                               oniongine::kNumFactoryGrooves, groove_now);
    if (groove != groove_now) {
      groove_now = groove;
      oniongine::ChoirGroove g;
      oniongine::FactoryGroove(groove, &g);
      seq.Cue(g);
      groove_shown = groove;
    }
    if (rolls != rolls_seen) {
      rolls_seen = rolls;
      oniongine::ChoirGroove g;
      oniongine::RollGroove(esp_random(), &g);
      seq.Cue(g);
      groove_shown = -1;
    }

    // ---- CLOCK and RESET ----
    // A clock waits one block (0.7 ms), so a RESET arriving together with it
    // always wins and step 1 is what plays.
    const uint32_t now = millis();
    if (reset_pulses != resets_seen) {
      resets_seen = reset_pulses;
      seq.Reset();
    }
    if (clocks_ready != clocks_seen) {
      ++clocks_seen;
      clock_heard_ms = now;
      if (!external) {
        external = true;
        seq.set_external_clock(true);
      }
      seq.Clock();
    } else if (external && now - clock_heard_ms > CLOCK_GONE_MS) {
      external = false;
      seq.set_external_clock(false);
      seq.Start();   // the engine's own clock needs a fresh start
    }
    clocks_ready = clock_pulses;
    clocked = external;

    // ---- sound ----
    const uint32_t t0 = micros();
    seq.Process(choir, block, BLOCK);
    const uint32_t used = micros() - t0;
    busy_total_us = busy_total_us + used;
    if (used > busy_max_us) busy_max_us = used;
    blocks = blocks + 1;

    for (int i = 0; i < BLOCK; ++i) {
      float x = block[i] * VOLUME;
      x = x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x);
      const int16_t s = (int16_t)(x * 32767.0f);
      frames[2 * i] = s;      // left
      frames[2 * i + 1] = s;  // right: the same mono signal
    }
    // blocks until the DMA has room, which is what paces this loop
    i2s.write((uint8_t*)frames, sizeof(frames));
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_ROLL, INPUT_PULLUP);
  pinMode(PIN_CLOCK, INPUT_PULLUP);
  pinMode(PIN_RESET, INPUT_PULLUP);

  choir.Init(SAMPLE_RATE);
  seq.Init(SAMPLE_RATE);
  {
    oniongine::ChoirGroove g;
    oniongine::FactoryGroove(0, &g);
    seq.Cue(g);   // stopped, so it loads at once
  }

  i2s.setPins(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("CARROTS: I2S did not start, check the pins");
    for (;;) delay(1000);
  }

  xTaskCreatePinnedToCore(knobs_task, "knobs", 4096, nullptr, 1, nullptr, 0);
  delay(100);   // let every knob be read once before the first note
  attachInterrupt(digitalPinToInterrupt(PIN_CLOCK), on_clock, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_RESET), on_reset, FALLING);
  seq.Start();
  xTaskCreatePinnedToCore(audio_task, "audio", 8192, nullptr, 10, nullptr, 1);
  Serial.println("CARROTS: singing. The knobs print here once a second.");
}

// Serial Monitor at 115200: every knob in percent, so a pot that does not
// move its number is a bad joint, not a mystery.
void loop() {
  delay(1000);
  const uint32_t n = blocks, total = busy_total_us, worst = busy_max_us;
  blocks = 0;
  busy_total_us = 0;
  busy_max_us = 0;
  for (int a = 0; a < NUM_ANALOG; ++a)
    Serial.printf("%s %d  ", ANALOG_NAME[a], (int)(level[a] * 100.0f + 0.5f));
  if (n > 0) {
    Serial.printf("| groove %s, clock %s, CPU average %u%% worst %u%%\n",
                  groove_shown < 0 ? "ROLLED" : oniongine::factory_groove_name(groove_shown),
                  clocked ? "jack" : "own",
                  (unsigned)(100 * total / n / BUDGET_US), (unsigned)(100 * worst / BUDGET_US));
  }
}
