// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// BEETS: the drum machine module. Oniongine's drum kit and its 16 beats on
// the BEETS v1.0 PCB (ESP32-S3-WROOM-1-N16R8, PCM5100A/5102A DAC).
//
// The pins below follow the BEETS v1.0 board;
// change them here for any other wiring.
//
// Panel:
// - 13 drum knobs, SWING, PATTERN, TEMPO (60 to 180 BPM, 120 at noon).
// - PATTERN picks one of the 16 beats, and PATTERN CV (0 to 5 V) adds to the
//   knob. A new beat starts when the playing one ends, so it lands on the one.
// - CLOCK: one pulse per 16th. With no pulse for 4 seconds BEETS goes back to
//   its own TEMPO, from step 1. SWING only works on its own TEMPO.
// - RESET: the next step played is step 1.
//
// To upload (Arduino IDE, "esp32" boards by Espressif, 3.0 or later):
//   Board "ESP32S3 Dev Module", USB CDC On Boot "Enabled", Flash Size "16MB",
//   PSRAM "Disabled" (nothing here uses it), Partition Scheme "Default 4MB
//   with spiffs" is fine. If it will not connect: hold BOOT, tap RESET, let
//   go of BOOT, upload, then tap RESET.
//
// ON THE BENCH: built for the original ESP32 (Board "ESP32 Dev Module") this
// same sketch plays on the WROOM-32E DevKit and PCM5102A board wired for the
// CARROTS bench sketch (Carrots.ino), with no knobs. BOOT: tap for the next
// beat, hold for every sound knob all the way up (the most work it can do).
//
// Serial Monitor at 115200 prints the knobs and how much of the ESP32's time
// the drums take, once a second.
//
// Wi-Fi must stay off: seven of the knobs and the CV stop reading while it is on.
//
// The engine sources in src/oniongine/ are COPIES made by
// tools/sync_esp32.py from engine/. Edit engine/, then run the sync.
#include <ESP_I2S.h>
#include "src/oniongine/drum_kit.h"
#include "src/oniongine/drum_patterns.h"
#include "src/oniongine/drum_sequencer.h"

#if defined(CONFIG_IDF_TARGET_ESP32)
#define BEETS_BENCH 1
#else
#define BEETS_BENCH 0
#endif

using oniongine::DrumKit;

// ---------------- knobs and jacks ----------------
// The first 13 are the engine's own parameters, in its order.
enum Analog {
  A_SWING = DrumKit::NUM_PARAMS, A_PATTERN, A_TEMPO, A_PATTERN_CV, NUM_ANALOG
};
struct AnalogIn { const char* name; int pin; float bench; };   // bench: where it sits with no knobs
const AnalogIn PANEL[] = {
    {"KICK TUNE", 14, 0.40f},   {"KICK DECAY", 10, 0.45f},   {"PUNCH", 8, 0.50f},
    {"SNARE TUNE", 9, 0.50f}, {"SNAP", 11, 0.50f},        {"SNARE DECAY", 12, 0.40f},
    {"TOM TUNE", 4, 0.50f},    {"TOM DECAY", 1, 0.40f},    {"CLAP DECAY", 7, 0.40f},
    {"HAT TONE", 17, 0.50f},   {"CLOSED", 18, 0.35f},       {"OPEN", 13, 0.45f},
    {"ACCENT", 5, 0.60f},      {"SWING", 6, 0.0f},        {"PATTERN", 2, 0.03125f},
    {"TEMPO", 15, 0.5f},       {"PATTERN CV", 16, 0.0f},
};
static_assert(sizeof(PANEL) / sizeof(PANEL[0]) == NUM_ANALOG, "one line per knob and CV");

#if BEETS_BENCH
const int PIN_I2S_BCK = 25;
const int PIN_I2S_WS = 27;     // LCK on the DAC board
const int PIN_I2S_DOUT = 26;   // DIN on the DAC board
#else
const int PIN_I2S_BCK = 47;
const int PIN_I2S_WS = 40;
const int PIN_I2S_DOUT = 38;
const int PIN_XSMT = 39;       // the DAC's mute: LOW is silent (the board pulls it down)
const int PIN_CLOCK = 48;      // through a transistor: a pulse reads LOW
const int PIN_RESET = 21;      // the same
#endif
const int PIN_BOOT = 0;        // LOW while pressed

// ---------------- audio ----------------
const int SAMPLE_RATE = 48000;
const int BLOCK = 32;
const uint32_t BUDGET_US = (uint32_t)(1000000.0f * BLOCK / SAMPLE_RATE);  // 666 us
const uint32_t CLOCK_GONE_MS = 4000;
const float BPM_MIN = 60.0f, BPM_MAX = 180.0f;   // the web page's range
#if BEETS_BENCH
const float VOLUME = 0.5f;     // headphones on the DAC board
#else
const float VOLUME = 1.0f;     // the board's output stage makes this about 10 V peak to peak
#endif

static DrumKit kit;
static oniongine::DrumSequencer seq;
static I2SClass i2s;

// written by the knobs' core (0..1 each), read by the audio between blocks
static volatile float level[NUM_ANALOG];

// counted by the interrupts, taken by the audio
static volatile uint32_t clock_pulses = 0, reset_pulses = 0;
static volatile uint32_t clock_last_us = 0, reset_last_us = 0;

// set by the audio, read and cleared by loop()
static volatile uint32_t busy_total_us = 0, busy_max_us = 0, blocks = 0;
static volatile int beat_shown = 0;
static volatile int bpm_shown = 0;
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

#if !BEETS_BENCH
// ---------------- reading the knobs ----------------
// One pass over every knob and the CV, averaged and smoothed. The ends are
// pulled in so fully down is exactly 0 and fully up exactly 1: the ESP32-S3
// tops out near 3.1 V and a knob goes to 3.3 V. The CV's 5 V arrives as 3.0 V.
static void read_knobs() {
  static float smooth[NUM_ANALOG];
  static bool first = true;
  for (int a = 0; a < NUM_ANALOG; ++a) {
    uint32_t sum = 0;
    for (int i = 0; i < 8; ++i) sum += analogReadMilliVolts(PANEL[a].pin);
    const float mv = (float)sum / 8.0f;
    const float low = 25.0f, high = a == A_PATTERN_CV ? 3000.0f : 3050.0f;
    const float x = clamp01((mv - low) / (high - low));
    smooth[a] = first ? x : smooth[a] + 0.35f * (x - smooth[a]);
    // the smoothing creeps toward an end without quite landing on it
    level[a] = smooth[a] > 0.999f ? 1.0f : (smooth[a] < 0.001f ? 0.0f : smooth[a]);
  }
  first = false;
}

static void knobs_task(void*) {
  for (;;) {
    read_knobs();
    delay(4);
  }
}
#endif

// ---------------- the audio ----------------
// Everything the module does in one block of sound. Knobs go to the kit only
// when they move: HAT TONE works its filters out again every time it is set.
static void make_block(float* out) {
  static float sent[DrumKit::NUM_PARAMS];
  static bool started = false, external = false;
  static int beat = 0, bpm = 0;
  static uint32_t clocks_seen = 0, clocks_ready = 0, resets_seen = 0, clock_heard_ms = 0;

  for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) {
    const float v = level[p];
    const bool at_end = (v == 0.0f || v == 1.0f) && v != sent[p];
    if (!started || fabsf(v - sent[p]) > 0.003f || at_end) {
      sent[p] = v;
      kit.set_param(p, v);
    }
  }
  seq.set_swing(level[A_SWING] < 0.02f ? 0.0f : level[A_SWING]);

  // TEMPO in whole BPM, and it has to move most of one to change, so a noisy
  // knob cannot make the beat wobble
  const float want = BPM_MIN + (BPM_MAX - BPM_MIN) * level[A_TEMPO];
  if (!started || fabsf(want - (float)bpm) > 0.75f) {
    bpm = (int)(want + 0.5f);
    seq.set_bpm((float)bpm);
  }

  // PATTERN: 16 zones, a quarter zone past an edge before it changes, the
  // CV added to the knob. The same rule as the web page and the Spice Rack.
  const int n = oniongine::kNumFactoryBeats;
  const float at = clamp01(level[A_PATTERN] + level[A_PATTERN_CV]) * n;
  if (!started || at < beat - 0.25f || at > beat + 1.25f) {
    beat = (int)at >= n ? n - 1 : (int)at;
    oniongine::DrumPattern p;
    oniongine::FactoryBeat(beat, &p);
    seq.Cue(p);
  }
  if (!started) {
    started = true;
    seq.Start();
  }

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
    seq.Start();   // the own tempo needs a fresh start
  }
  clocks_ready = clock_pulses;

  seq.Process(kit, out, BLOCK);

  beat_shown = beat;
  bpm_shown = bpm;
  clocked = external;
}

static void send_block(const float* block) {
  static int16_t frames[BLOCK * 2];
  for (int i = 0; i < BLOCK; ++i) {
    float x = block[i] * VOLUME;
    x = x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x);
    const int16_t s = (int16_t)(x * 32767.0f);
    frames[2 * i] = s;      // left: the one the board uses
    frames[2 * i + 1] = s;
  }
  // blocks until the DMA has room, which is what paces the audio
  i2s.write((uint8_t*)frames, sizeof(frames));
}

static void audio_task(void*) {
  float block[BLOCK] = {};
#if !BEETS_BENCH
  // a quarter second of silence so the DAC locks on, then let it speak
  for (int i = 0; i < SAMPLE_RATE / 4 / BLOCK; ++i) send_block(block);
  digitalWrite(PIN_XSMT, HIGH);
  for (int i = 0; i < SAMPLE_RATE / 20 / BLOCK; ++i) send_block(block);
#endif
  for (;;) {
    const uint32_t t0 = micros();
    make_block(block);
    const uint32_t used = micros() - t0;
    busy_total_us = busy_total_us + used;
    if (used > busy_max_us) busy_max_us = used;
    blocks = blocks + 1;
    send_block(block);
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_BOOT, INPUT_PULLUP);
#if !BEETS_BENCH
  pinMode(PIN_XSMT, OUTPUT);
  digitalWrite(PIN_XSMT, LOW);
  pinMode(PIN_CLOCK, INPUT_PULLUP);
  pinMode(PIN_RESET, INPUT_PULLUP);
#endif

  kit.Init(SAMPLE_RATE);
  seq.Init(SAMPLE_RATE);

  i2s.setPins(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    for (;;) {
      Serial.println("BEETS: I2S did not start, check the pins");
      delay(1000);
    }
  }

#if BEETS_BENCH
  for (int a = 0; a < NUM_ANALOG; ++a) level[a] = PANEL[a].bench;
#else
  read_knobs();   // every knob once, before the first hit
  xTaskCreatePinnedToCore(knobs_task, "knobs", 4096, nullptr, 1, nullptr, 0);
  attachInterrupt(digitalPinToInterrupt(PIN_CLOCK), on_clock, FALLING);
  attachInterrupt(digitalPinToInterrupt(PIN_RESET), on_reset, FALLING);
#endif
  xTaskCreatePinnedToCore(audio_task, "audio", 8192, nullptr, 10, nullptr, 1);
}

#if BEETS_BENCH
// BOOT stands in for the panel: a tap is the next beat, a hold puts every
// sound knob all the way up, or back.
static void bench_button() {
  static bool was_down = false, held = false, all_up = false;
  static uint32_t down_since = 0;
  const bool down = digitalRead(PIN_BOOT) == LOW;
  const uint32_t now = millis();
  if (down && !was_down) {
    down_since = now;
    held = false;
  } else if (down && !held && now - down_since > 800) {
    held = true;
    all_up = !all_up;
    for (int p = 0; p < DrumKit::NUM_PARAMS; ++p) level[p] = all_up ? 1.0f : PANEL[p].bench;
  } else if (!down && was_down && !held && now - down_since > 30) {
    const int n = oniongine::kNumFactoryBeats;
    level[A_PATTERN] = ((float)((beat_shown + 1) % n) + 0.5f) / (float)n;
  }
  was_down = down;
}
#endif

// Once a second: every knob in percent, so one that does not move its number
// is a bad joint and not a mystery, then the beat, the clock and the CPU.
void loop() {
  static uint32_t last_print = 0;
#if BEETS_BENCH
  bench_button();
#endif
  delay(10);
  if (millis() - last_print < 1000) return;
  last_print = millis();
  const uint32_t n = blocks, total = busy_total_us, worst = busy_max_us;
  blocks = 0;
  busy_total_us = 0;
  busy_max_us = 0;
  for (int a = 0; a < NUM_ANALOG; ++a)
    Serial.printf("%s %d  ", PANEL[a].name, (int)(level[a] * 100.0f + 0.5f));
  if (n > 0) {
    Serial.printf("| beat %d %s, %s %d BPM, CPU average %u%% worst %u%%\n",
                  beat_shown + 1, oniongine::factory_beat_name(beat_shown),
                  clocked ? "CLOCK jack, TEMPO knob at" : "own clock,", bpm_shown,
                  (unsigned)(100 * total / n / BUDGET_US), (unsigned)(100 * worst / BUDGET_US));
  }
}
