// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-in for Arduino-ESP32's Preferences.h (flash storage), for
// tools/check_sketch.sh. A type and syntax check only (see Arduino.h here).
#pragma once
#include <stdint.h>

class Preferences {
 public:
  bool begin(const char*, bool = false) { return true; }
  uint32_t getUInt(const char*, uint32_t default_value = 0) { return default_value; }
  size_t putUInt(const char*, uint32_t) { return 4; }
};
