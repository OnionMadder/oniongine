// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-in for Arduino-ESP32 3.x's ESP_I2S.h, for tools/check_sketch.sh.
// A type and syntax check only (see Arduino.h here).
#pragma once
#include <stddef.h>
#include <stdint.h>

enum i2s_mode_t { I2S_MODE_STD };
enum i2s_data_bit_width_t { I2S_DATA_BIT_WIDTH_16BIT = 16 };
enum i2s_slot_mode_t { I2S_SLOT_MODE_MONO = 1, I2S_SLOT_MODE_STEREO = 2 };

class I2SClass {
 public:
  void setPins(int8_t, int8_t, int8_t, int8_t = -1, int8_t = -1) {}
  bool begin(i2s_mode_t, uint32_t, i2s_data_bit_width_t, i2s_slot_mode_t, int8_t = -1) { return true; }
  size_t write(uint8_t*, size_t n) { return n; }
};
