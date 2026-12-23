// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// PICKLE on the ESP32: Oniongine's acid voice as a module.
//
// Two ways to play it:
// - CLOCK patched: every pulse at the CLOCK jack moves the engine's step
//   sequencer one step (one pulse per 16th), so the line follows outside
//   gear. The first pulse starts the line; two seconds with no pulse stops
//   it. V/OCT moves the whole line up and down in semitones. GATE, ACC and
//   SLIDE are ignored while it runs.
//   The PATTERN knob picks one of 8 lines: PICKLE's five (squelch, rubber,
//   scream, slow, rumble), then three random ones. A new pick starts when
//   the line playing reaches its end, so it always lands on the one.
//   On a random line, ROLL makes a new one and saves it; it is still there
//   after the power is off.
// - No clock: GATE, V/OCT, ACC and SLIDE play the voice from a sequencer
//   elsewhere, as before.
//
// Written for a generic ESP32 DevKit (the original
// dual-core ESP32) and a PCM5102 I2S DAC board, with Arduino-ESP32 core 3.0
// or later (the ESP_I2S library). Every pin is in the block below so it can
// be moved to match a real board.
//
// The engine sources in src/oniongine/ are COPIES made by
// tools/sync_esp32.py from engine/. Edit engine/, then run the sync.
//
// What the jacks need in front of them is a separate circuit, not designed
// yet: every input here assumes a signal already scaled and clamped to
// 0..3.3 V, and the DAC's output needs an op-amp stage to reach Eurorack level.

#include <ESP_I2S.h>
#include <Preferences.h>
#include "src/oniongine/acid_voice.h"
#include "src/oniongine/sequencer.h"
#include "src/oniongine/patterns.h"

// ---------------- pins ----------------
// I2S to the PCM5102 (its SCK pin tied to ground, so it makes its own clock)
const int PIN_I2S_BCK = 26;
const int PIN_I2S_WS = 25;   // LRCK
const int PIN_I2S_DOUT = 22; // DIN on the DAC board

// Knobs, in the engine's order (engine/acid_voice.cc). ADC1 pins (32-39)
// are the cleanest; TUNE and WAVE are on ADC2 pins, which only work while
// Wi-Fi is off. This sketch never starts Wi-Fi.
const int PIN_KNOB[oniongine::AcidVoice::NUM_PARAMS] = {
    4,   // TUNE      (ADC2)
    36,  // CUTOFF
    39,  // RESO
    34,  // ENV MOD
    35,  // DECAY
    32,  // ACCENT
    13,  // WAVE      (ADC2)
};
const int PIN_VOCT = 33;     // ADC1, the most important input

// Gates: high = on, after the input circuit
const int PIN_GATE = 18;
const int PIN_ACCENT = 19;
const int PIN_SLIDE = 21;
const int PIN_LED = 2;       // the DevKit's own LED shows the gate

// Clock: a rising edge per step, after the input circuit. Read by an
// interrupt so a short pulse is never missed between polls.
const int PIN_CLOCK = 23;
const uint32_t CLOCK_DEBOUNCE_US = 2000;   // edges closer than this are one pulse
const float CLOCK_STOP_AFTER_S = 2.0f;     // no pulse for this long: the line stops

// Patterns: a knob to pick the line, a button to roll a new random one.
const int PIN_PATTERN = 27;  // ADC2, fine while Wi-Fi is off
const int PIN_ROLL = 17;     // button to ground; the internal pull-up holds it high

// ---------------- V/OCT calibration ----------------
// Millivolts at the ESP32 pin for 0 V at the jack, and for each volt
// (octave) above it. Set both by measuring: send 0 V, then 2 V, read
// the printed millivolts, and work out the two numbers.
const float VOCT_MV_AT_ZERO = 100.0f;
const float VOCT_MV_PER_OCTAVE = 600.0f;
const float VOCT_BASE_NOTE = 36.0f;   // 0 V at the jack plays C2

// ---------------- audio ----------------
const int SAMPLE_RATE = 48000;
const int BLOCK = 32;

static oniongine::AcidVoice voice;
static oniongine::Sequencer seq;
static I2SClass i2s;

// The lines the PATTERN knob picks from: the built-in ones, then
// NUM_RANDOM_SLOTS random ones, each kept as its seed in flash.
const int NUM_RANDOM_SLOTS = 3;
const int NUM_SLOTS = oniongine::kNumFactoryLines + NUM_RANDOM_SLOTS;
const uint32_t DEFAULT_SEEDS[NUM_RANDOM_SLOTS] = {1013, 2027, 3041};
static Preferences prefs;
static volatile uint32_t random_seed[NUM_RANDOM_SLOTS];
static volatile int wanted_slot = 0;          // set by the control task
static volatile uint32_t line_version = 0;    // goes up on every new pick or roll

// The root follows V/OCT; 0 V at the jack is VOCT_BASE_NOTE (C2), so with
// nothing patched the root is A2 (45), and each built-in line is moved to
// the key PICKLE plays it in (rumble a full octave down, in A1).
const float LINE_ROOT_OFFSET = 9.0f;
const int LINE_HOME_ROOT = 45;

// Builds slot's line into out (16 steps), transposed to its home key.
static void make_line(int slot, oniongine::Step* out) {
  if (slot < oniongine::kNumFactoryLines) {
    const oniongine::Line& l = oniongine::factory_line(slot);
    for (int i = 0; i < 16; ++i) {
      out[i] = l.steps[i];
      out[i].note = (int8_t)(out[i].note + l.root - LINE_HOME_ROOT);
    }
  } else {
    oniongine::RandomLine(random_seed[slot - oniongine::kNumFactoryLines], out, 16);
  }
}

// Counted by the interrupt, read by the audio task.
static volatile uint32_t clock_pulses = 0;
static volatile uint32_t last_pulse_us = 0;
static volatile float voct_note = 36.0f;   // kept fresh by the control task

static void IRAM_ATTR on_clock() {
  const uint32_t now = micros();
  if (now - last_pulse_us >= CLOCK_DEBOUNCE_US) {
    last_pulse_us = now;
    clock_pulses = clock_pulses + 1;
  }
}

// The control task (core 0) never touches the voice; it hands knob values
// and note events to the audio task (core 1), which applies them between
// blocks. That keeps the two cores from changing the voice at once.
static volatile float knob_value[oniongine::AcidVoice::NUM_PARAMS];
struct NoteEvent { float note; bool on, accent, slide; };
static QueueHandle_t events;

static float read_voct_note() {
  uint32_t mv = 0;
  for (int i = 0; i < 4; ++i) mv += analogReadMilliVolts(PIN_VOCT);
  const float volts = ((mv / 4.0f) - VOCT_MV_AT_ZERO) / VOCT_MV_PER_OCTAVE;
  return VOCT_BASE_NOTE + volts * 12.0f;
}

static void audio_task(void*) {
  float block[BLOCK];
  int16_t frames[BLOCK * 2];
  uint32_t pulses_seen = clock_pulses;
  uint32_t line_seen = line_version;
  uint32_t samples_since_pulse = 0;
  const uint32_t stop_after = (uint32_t)(CLOCK_STOP_AFTER_S * SAMPLE_RATE);
  for (;;) {
    for (int i = 0; i < oniongine::AcidVoice::NUM_PARAMS; ++i)
      voice.set_param(i, knob_value[i]);

    // a new pattern pick: cued, so it starts when this line ends
    if (line_version != line_seen) {
      line_seen = line_version;
      oniongine::Step line[16];
      make_line(wanted_slot, line);
      seq.Cue(line, 16);
    }

    // the clock: a new pulse starts the next step on this block's first sample
    const uint32_t pulses = clock_pulses;
    if (pulses != pulses_seen) {
      pulses_seen = pulses;
      samples_since_pulse = 0;
      if (!seq.playing()) {
        seq.set_external_clock(true);   // forget the gap since the last run
        seq.Start();
      }
      seq.Clock();
    } else if (seq.playing()) {
      samples_since_pulse += BLOCK;
      if (samples_since_pulse > stop_after) seq.Stop(voice);
    }
    if (seq.playing()) seq.set_root(roundf(voct_note) + LINE_ROOT_OFFSET);

    // notes from the GATE jack, only while no clock is running
    NoteEvent e;
    while (xQueueReceive(events, &e, 0) == pdTRUE) {
      if (seq.playing()) continue;
      if (e.on) voice.NoteOn(e.note, e.accent, e.slide);
      else voice.NoteOff();
    }

    seq.Process(voice, block, BLOCK);
    for (int i = 0; i < BLOCK; ++i) {
      float x = block[i];
      x = x < -1.0f ? -1.0f : (x > 1.0f ? 1.0f : x);
      const int16_t s = (int16_t)(x * 32767.0f);
      frames[2 * i] = s;      // left
      frames[2 * i + 1] = s;  // right: the same mono signal
    }
    // blocks until the DMA has room, which is what paces this loop
    i2s.write((uint8_t*)frames, sizeof(frames));
  }
}

static void control_task(void*) {
  bool gate_was = false;
  float held_note = 0.0f;
  uint32_t knob_tick = 0;
  float pattern_knob = analogRead(PIN_PATTERN) / 4095.0f;
  bool roll_was = false;
  uint32_t roll_quiet_ms = 0;
  for (;;) {
    // knobs and V/OCT every 5 ms, smoothed
    if (++knob_tick >= 5) {
      knob_tick = 0;
      voct_note = read_voct_note();

      // PATTERN: 8 zones, and the knob has to go a quarter of a zone past
      // an edge before the pick changes, so it never flickers between two
      pattern_knob += (analogRead(PIN_PATTERN) / 4095.0f - pattern_knob) * 0.3f;
      const float pos = pattern_knob * NUM_SLOTS;
      const int slot = wanted_slot;
      if (pos < slot - 0.25f || pos > slot + 1.25f) {
        int s = (int)pos;
        wanted_slot = s < 0 ? 0 : (s >= NUM_SLOTS ? NUM_SLOTS - 1 : s);
        line_version = line_version + 1;
      }
      for (int i = 0; i < oniongine::AcidVoice::NUM_PARAMS; ++i) {
        const float raw = analogRead(PIN_KNOB[i]) / 4095.0f;
        knob_value[i] = knob_value[i] + (raw - knob_value[i]) * 0.3f;
      }
    }

    // ROLL: on a random line, a new seed, saved to flash. Pressed means
    // low; it must read the same for 20 ms before it counts.
    const bool roll = digitalRead(PIN_ROLL) == LOW;
    if (roll != roll_was) {
      if (++roll_quiet_ms >= 20) {
        roll_was = roll;
        roll_quiet_ms = 0;
        const int r = wanted_slot - oniongine::kNumFactoryLines;
        if (roll && r >= 0) {
          const uint32_t seed = esp_random();
          random_seed[r] = seed;
          char key[4] = {'r', (char)('0' + r), 0, 0};
          prefs.putUInt(key, seed);   // a flash write: may click the audio once
          line_version = line_version + 1;
        }
      }
    } else {
      roll_quiet_ms = 0;
    }

    const bool gate = digitalRead(PIN_GATE) == HIGH;
    const bool accent = digitalRead(PIN_ACCENT) == HIGH;
    const bool slide = digitalRead(PIN_SLIDE) == HIGH;

    if (gate && !gate_was) {
      // let the sequencer's pitch settle a moment after its gate rises
      vTaskDelay(pdMS_TO_TICKS(1));
      held_note = read_voct_note();
      NoteEvent e = {held_note, true, accent, slide};
      xQueueSend(events, &e, 0);
    } else if (gate && slide) {
      // a tied, slid step: the gate never falls, the pitch moves
      const float note = read_voct_note();
      if (fabsf(note - held_note) > 0.4f) {
        held_note = note;
        NoteEvent e = {note, true, accent, true};
        xQueueSend(events, &e, 0);
      }
    } else if (!gate && gate_was) {
      NoteEvent e = {0.0f, false, false, false};
      xQueueSend(events, &e, 0);
    }
    gate_was = gate;
    digitalWrite(PIN_LED, gate ? HIGH : LOW);
    vTaskDelay(pdMS_TO_TICKS(1));
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_GATE, INPUT);
  pinMode(PIN_ACCENT, INPUT);
  pinMode(PIN_SLIDE, INPUT);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_CLOCK, INPUT);
  pinMode(PIN_ROLL, INPUT_PULLUP);
  analogReadResolution(12);

  voice.Init(SAMPLE_RATE);
  seq.Init(SAMPLE_RATE);
  prefs.begin("oniongine", false);
  for (int r = 0; r < NUM_RANDOM_SLOTS; ++r) {
    char key[4] = {'r', (char)('0' + r), 0, 0};
    random_seed[r] = prefs.getUInt(key, DEFAULT_SEEDS[r]);
  }
  {
    const int s = (int)(analogRead(PIN_PATTERN) / 4095.0f * NUM_SLOTS);
    wanted_slot = s < 0 ? 0 : (s >= NUM_SLOTS ? NUM_SLOTS - 1 : s);
    oniongine::Step line[16];
    make_line(wanted_slot, line);
    seq.Cue(line, 16);   // stopped, so it loads at once
  }
  seq.set_external_clock(true);
  for (int i = 0; i < oniongine::AcidVoice::NUM_PARAMS; ++i)
    knob_value[i] = analogRead(PIN_KNOB[i]) / 4095.0f;
  events = xQueueCreate(16, sizeof(NoteEvent));

  i2s.setPins(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("Oniongine: I2S did not start, check the pins");
    for (;;) delay(1000);
  }

  xTaskCreatePinnedToCore(audio_task, "audio", 4096, nullptr, 10, nullptr, 1);
  attachInterrupt(digitalPinToInterrupt(PIN_CLOCK), on_clock, RISING);
  xTaskCreatePinnedToCore(control_task, "control", 4096, nullptr, 5, nullptr, 0);
  Serial.println("Oniongine: acid voice running");
}

void loop() {
  // For calibrating V/OCT: prints the pin millivolts twice a second.
  Serial.printf("V/OCT pin %u mV\n", (unsigned)analogReadMilliVolts(PIN_VOCT));
  delay(500);
}
