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
inline void yield() {}
inline void delay(unsigned long ms) { g_millis += (uint32_t)ms; }   // time passes at once

#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define INPUT_PULLDOWN 3
#define A0 14
#define A1 15
#define A2 16
#define A3 17
extern uint8_t g_pinLevel[64];  // tests set pin levels by hand
extern uint8_t g_pinMode[64];
extern uint16_t g_analogLevel[64];
inline int  digitalRead(uint8_t p)        { return g_pinLevel[p & 63]; }
inline int  analogRead(uint8_t p)         { return g_analogLevel[p & 63]; }
inline void pinMode(uint8_t p, uint8_t m) { g_pinMode[p & 63] = m; }
inline void digitalWrite(uint8_t p, uint8_t v) { g_pinLevel[p & 63] = v; }
#define LED_BUILTIN 13
#define CHANGE 1
#define FALLING 2
#define RISING 3
inline void attachInterrupt(uint8_t, void (*)(), int) {}
inline void detachInterrupt(uint8_t) {}
#define digitalPinToInterrupt(p) (p)

#define F(x) (reinterpret_cast<const __FlashStringHelper*>(x))
#define PROGMEM

class Stream : public Print {
public:
    virtual int available() = 0;
    virtual int read() = 0;
    virtual int peek() = 0;
};

struct MockSerial : public Stream {              // examples can be "typed into"
    std::string in;
    void begin(unsigned long) {}
    void flush() {}
    int  available() override { return (int)in.size(); }
    int  read() override { if (in.empty()) return -1; int c = (unsigned char)in[0]; in.erase(0, 1); return c; }
    int  peek() override { return in.empty() ? -1 : (unsigned char)in[0]; }
    explicit operator bool() const { return true; }
};
extern MockSerial Serial;
