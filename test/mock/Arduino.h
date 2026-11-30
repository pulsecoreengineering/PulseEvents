// Minimal Arduino mock: controllable clock, no-op interrupt control
#pragma once
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include "Print.h"

extern uint32_t g_millis;       // tests drive time by hand
extern uint32_t g_micros_step;  // extra microseconds added on every micros() call

inline uint32_t millis()  { return g_millis; }
inline uint32_t micros()  { static uint32_t extra = 0; extra += g_micros_step; return g_millis * 1000u + extra; }
inline void noInterrupts() {}
inline void interrupts()   {}

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
extern uint8_t g_pinLevel[64];  // tests set pin levels by hand
extern uint8_t g_pinMode[64];
inline int  digitalRead(uint8_t p)        { return g_pinLevel[p & 63]; }
inline void pinMode(uint8_t p, uint8_t m) { g_pinMode[p & 63] = m; }

#define F(x) (reinterpret_cast<const __FlashStringHelper*>(x))
#define PROGMEM

struct MockSerial : public Print {};
extern MockSerial Serial;
