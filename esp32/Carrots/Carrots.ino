// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// CARROTS on the ESP32: the critter choir on the bench, and a meter for
// how much of the ESP32's time it takes.
//
// Plays the choir on its own clock and prints, once a second on Serial
// Monitor (115200), how much of each block's time budget the engine used:
// average and worst. Near or over 100% means clicks and dropouts. An
// original ESP32 at 240 MHz measured 53 to 61% average, 67% worst, with
// CHORUS on a 3rd.
//
// No knobs or jacks yet. The board's BOOT button:
// - a short press moves to the next of the 8 built-in grooves
// - a long press (hold about a second) steps CHORUS: off, unison, 3rd,
//   5th, octave, then off again
//
// Wiring: an ESP32-WROOM-32E DevKit and a
// PCM5102A board, the DAC's VIN on 3V3, its SCK bridged to ground.
// Arduino-ESP32 core 3.0 or later (ESP_I2S). Upload at 115200.
//
// The engine sources in src/oniongine/ are COPIES made by
// tools/sync_esp32.py from engine/. Edit engine/, then run the sync.

#include <ESP_I2S.h>
#include "src/oniongine/critter_choir.h"
#include "src/oniongine/choir_sequencer.h"

// ---------------- pins ----------------
const int PIN_I2S_BCK = 25;
const int PIN_I2S_WS = 27;    // LCK on the DAC board
const int PIN_I2S_DOUT = 26;  // DIN on the DAC board
const int PIN_BUTTON = 0;     // the BOOT button: low while pressed

// ---------------- audio ----------------
const int SAMPLE_RATE = 48000;
const int BLOCK = 32;
const float VOLUME = 0.5f;    // headroom for headphones on a line output
const uint32_t BUDGET_US = (uint32_t)(1000000.0f * BLOCK / SAMPLE_RATE);  // 666 us

// The middle of each CHORUS zone (five zones over the knob)
const float CHORUS_AT[oniongine::NUM_CHORUS_MODES] = {0.1f, 0.3f, 0.5f, 0.7f, 0.9f};
const char* CHORUS_NAME[oniongine::NUM_CHORUS_MODES] = {"off", "unison", "3rd", "5th", "octave"};

static oniongine::CritterChoir choir;
static oniongine::ChoirSequencer seq;
static I2SClass i2s;

// set by loop(), applied by the audio task between blocks
static volatile int wanted_groove = 0;
static volatile int wanted_chorus = 0;

// set by the audio task, read and cleared by loop()
static volatile uint32_t busy_total_us = 0;
static volatile uint32_t busy_max_us = 0;
static volatile uint32_t blocks = 0;

static void audio_task(void*) {
  float block[BLOCK];
  int16_t frames[BLOCK * 2];
  int groove_now = -1;
  int chorus_now = -1;
  for (;;) {
    if (wanted_chorus != chorus_now) {
      chorus_now = wanted_chorus;
      choir.set_param(oniongine::CH_CHORUS, CHORUS_AT[chorus_now]);
    }
    if (wanted_groove != groove_now) {
      groove_now = wanted_groove;
      oniongine::ChoirGroove g;
      oniongine::FactoryGroove(groove_now, &g);
      seq.Cue(g);   // starts when the playing groove reaches its end
    }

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
  pinMode(PIN_BUTTON, INPUT_PULLUP);

  choir.Init(SAMPLE_RATE);
  seq.Init(SAMPLE_RATE);
  {
    oniongine::ChoirGroove g;
    oniongine::FactoryGroove(0, &g);
    seq.Cue(g);   // stopped, so it loads at once
  }
  seq.Start();

  i2s.setPins(PIN_I2S_BCK, PIN_I2S_WS, PIN_I2S_DOUT);
  if (!i2s.begin(I2S_MODE_STD, SAMPLE_RATE, I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO)) {
    Serial.println("CARROTS: I2S did not start, check the pins");
    for (;;) delay(1000);
  }

  xTaskCreatePinnedToCore(audio_task, "audio", 8192, nullptr, 10, nullptr, 1);
  Serial.println("CARROTS: singing. BOOT: tap for the next groove, hold for CHORUS.");
}

void loop() {
  static bool was_down = false;
  static uint32_t down_since = 0;
  static bool long_done = false;
  static uint32_t last_print = 0;

  // BOOT: a tap is the next groove, a hold steps CHORUS (once per hold)
  const bool down = digitalRead(PIN_BUTTON) == LOW;
  const uint32_t now = millis();
  if (down && !was_down) {
    down_since = now;
    long_done = false;
  } else if (down && !long_done && now - down_since > 800) {
    long_done = true;
    wanted_chorus = (wanted_chorus + 1) % oniongine::NUM_CHORUS_MODES;
  } else if (!down && was_down && !long_done && now - down_since > 30) {
    wanted_groove = (wanted_groove + 1) % oniongine::kNumFactoryGrooves;
  }
  was_down = down;

  if (now - last_print >= 1000) {
    last_print = now;
    const uint32_t n = blocks, total = busy_total_us, worst = busy_max_us;
    blocks = 0;
    busy_total_us = 0;
    busy_max_us = 0;
    if (n > 0) {
      Serial.printf("groove %d (%s), chorus %s: average %u%%, worst %u%% of the time budget\n",
                    wanted_groove + 1, oniongine::factory_groove_name(wanted_groove),
                    CHORUS_NAME[wanted_chorus],
                    (unsigned)(100 * total / n / BUDGET_US), (unsigned)(100 * worst / BUDGET_US));
    }
  }
  delay(10);
}
