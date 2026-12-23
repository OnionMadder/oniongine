// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Stand-ins for the Arduino-ESP32 and FreeRTOS calls the sketch uses, so
// tools/check_sketch.sh can compile it on a PC. A TYPE AND SYNTAX CHECK
// ONLY: nothing here behaves like the ESP32, and passing it does not mean
// the sketch builds with the real core or works on a board.
#pragma once
#include <math.h>
#include <stdint.h>
#include <stddef.h>

#define IRAM_ATTR
#define HIGH 1
#define LOW 0
#define INPUT 0x01
#define INPUT_PULLUP 0x05
#define OUTPUT 0x03
#define ANALOG 0xC0   // the real core takes this name (so a sketch cannot)
#define RISING 0x01
#define FALLING 0x02
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)

typedef void* QueueHandle_t;
typedef void (*TaskFunction_t)(void*);

inline void pinMode(int, int) {}
inline int digitalRead(int) { return LOW; }
inline void digitalWrite(int, int) {}
inline uint16_t analogRead(int) { return 0; }
inline uint32_t analogReadMilliVolts(int) { return 0; }
inline void analogReadResolution(int) {}
inline uint32_t micros() { return 0; }
inline uint32_t millis() { return 0; }
inline uint32_t esp_random() { return 4; }
inline void delay(uint32_t) {}
inline int digitalPinToInterrupt(int pin) { return pin; }
inline void attachInterrupt(int, void (*)(), int) {}

inline QueueHandle_t xQueueCreate(int, size_t) { return nullptr; }
inline int xQueueReceive(QueueHandle_t, void*, int) { return 0; }
inline int xQueueSend(QueueHandle_t, const void*, int) { return 1; }
inline void vTaskDelay(int) {}
inline int xTaskCreatePinnedToCore(TaskFunction_t, const char*, uint32_t, void*, int, void*, int) { return 1; }
inline void rgbLedWrite(uint8_t, uint8_t, uint8_t, uint8_t) {}

struct SerialStub {
  void begin(int) {}
  void println(const char*) {}
  int printf(const char*, ...) { return 0; }
};
inline SerialStub Serial;

void setup();
void loop();
