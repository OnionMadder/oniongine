#!/usr/bin/env bash
# Copyright (C) 2026 Onion Madder
# SPDX-License-Identifier: GPL-3.0-or-later
# Compiles the ESP32 sketch on a PC against stand-in Arduino headers
# (tools/esp32_stub/). A TYPE AND SYNTAX CHECK ONLY: it catches typos, wrong
# names and wrong types, not anything about the real ESP32 core or board.
# Run in WSL after tools/sync_esp32.py.
set -euo pipefail
cd "$(dirname "$0")/.."
for SK in esp32/*/; do
  SK=${SK%/}
  NAME=$(basename "$SK")
  [ -f "$SK/$NAME.ino" ] || continue
  for f in "$SK/$NAME.ino" "$SK"/src/oniongine/*.cpp; do
    g++ -std=gnu++17 -Wall -Wextra -Wno-unused-parameter -Wdouble-promotion \
      -Itools/esp32_stub -include Arduino.h -x c++ "$f" -c -o /dev/null
  done
  echo "$NAME compiles against the stand-in headers"
done
