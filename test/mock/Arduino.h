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
// delay(): time passes at once, unless the example runner sets a hook that
// lets pins change and interrupts run during the wait, as on a real board
typedef void (*MockDelayFn)(uint32_t ms);
inline MockDelayFn& mockDelayHook() { static MockDelayFn hook = nullptr; return hook; }
inline void delayMicroseconds(unsigned int) {}
inline void delay(unsigned long ms) { if (mockDelayHook()) mockDelayHook()((uint32_t)ms); else g_millis += (uint32_t)ms; }

#define constrain(x, low, high) ((x) < (low) ? (low) : ((x) > (high) ? (high) : (x)))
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
// A keypad on the test bench: a key that is down joins a row pin to a column
// pin, and the row then reads LOW while that column is driven LOW.
struct MockKey { uint8_t row; uint8_t col; };
inline MockKey* mockKeys() { static MockKey k[8] = {}; return k; }
inline uint8_t& mockKeyCount() { static uint8_t n = 0; return n; }
inline void mockKeypad(uint8_t row, uint8_t col, bool down) {
    MockKey* k = mockKeys(); uint8_t& n = mockKeyCount();
    for (uint8_t i = 0; i < n; i++) if (k[i].row == row && k[i].col == col) { if (!down) k[i] = k[--n]; return; }
    if (down && n < 8) { k[n].row = row; k[n].col = col; n++; }
}
inline int  digitalRead(uint8_t p) {
    for (uint8_t i = 0; i < mockKeyCount(); i++) {
        const MockKey& k = mockKeys()[i];
        if (k.row == p && g_pinMode[k.col & 63] == 1 && g_pinLevel[k.col & 63] == 0) return 0;   // OUTPUT, LOW
    }
    return g_pinLevel[p & 63];
}
inline int  analogRead(uint8_t p)         { return g_analogLevel[p & 63]; }
inline void pinMode(uint8_t p, uint8_t m) { g_pinMode[p & 63] = m; }
inline void digitalWrite(uint8_t p, uint8_t v) { g_pinLevel[p & 63] = v; }
#define LED_BUILTIN 13
#define CHANGE 1
#define FALLING 2
#define RISING 3
// Called by the example runner when the sketch ends: the display stand-ins use
// it to print what is on the screen
typedef void (*MockEndFn)();
inline MockEndFn& mockEndHook() { static MockEndFn hook = nullptr; return hook; }

// Interrupts attached to pins: the example runner calls them when it changes a pin
struct MockIsr { void (*fn)(); int mode; };
inline MockIsr* mockIsrs() { static MockIsr isr[64] = {}; return isr; }
inline void attachInterrupt(uint8_t p, void (*fn)(), int mode) { mockIsrs()[p & 63].fn = fn; mockIsrs()[p & 63].mode = mode; }
inline void detachInterrupt(uint8_t p) { mockIsrs()[p & 63].fn = nullptr; }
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
