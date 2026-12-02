// Runs one example sketch on the host: types keys into Serial and sets pins at
// given times, calls setup() and loop() with a millisecond clock, and prints
// what the sketch wrote to Serial. Built and checked by examples.sh.
#include <Arduino.h>
#include <stdio.h>
uint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; uint16_t g_analogLevel[64]; MockSerial Serial;
// Stand-ins for the sensor libraries the DHT22 and SHT31 examples use
#include <DHT.h>
#include <Wire.h>
#ifdef DHT_FAIL
float g_dhtTemp = NAN;                                       // the sensor never answers
#else
float g_dhtTemp = 23.4f;
#endif
TwoWire Wire;
#include EXAMPLE

// One step: at `at` ms, key > 2 is typed; key 0 sets `pin` to `level` (pins 100
// to 107 are the PCF8574 expander's), key 1 sets analog `pin`, key 2 types `text`,
// key 3 presses the keypad key joining row pin `pin` to column pin `level`, key 4 lets it go.
struct RunStep { uint32_t at; char key; int pin; int level; const char* text; };
#pragma GCC diagnostic ignored "-Wmissing-field-initializers"   // most steps have no text
static const RunStep runSteps[] = { STEPS };
static size_t runNext = 0;
static const size_t runCount = sizeof(runSteps) / sizeof(runSteps[0]);

static void runSetPin(int pin, int level) {
    if (pin >= 100) {                                        // an input of the expander
        uint8_t bit = (uint8_t)(1u << (pin - 100));
        Wire.expanderBits = (uint8_t)(level ? (Wire.expanderBits | bit) : (Wire.expanderBits & ~bit));
        return;
    }
    int was = g_pinLevel[pin];
    g_pinLevel[pin] = (uint8_t)level;
    const MockIsr& isr = mockIsrs()[pin];                    // an interrupt on that pin runs now
    if (isr.fn && was != level &&
        (isr.mode == CHANGE || (isr.mode == FALLING && !level) || (isr.mode == RISING && level))) isr.fn();
}

static void runApply(const RunStep& st) {
    if (st.key == 1) g_analogLevel[st.pin] = (uint16_t)st.level;
    else if (st.key == 2) Serial.in += st.text;
    else if (st.key == 3 || st.key == 4) mockKeypad((uint8_t)st.pin, (uint8_t)st.level, st.key == 3);
    else if (st.key) Serial.in += st.key;
    else runSetPin(st.pin, st.level);
}

static void runApplyDue() {
    while (runNext < runCount && runSteps[runNext].at <= g_millis) runApply(runSteps[runNext++]);
}

static void runDelay(uint32_t ms) {                          // pins can change during delay()
    while (ms--) { g_millis++; runApplyDue(); }
}

int main() {
    memset(g_pinLevel, HIGH, sizeof(g_pinLevel));               // buttons idle high (pull-up)
    runApplyDue();                                              // the state at power-on
    mockDelayHook() = runDelay;
    setup();
    while (g_millis < RUN_MS) {
        runApplyDue();
        uint32_t before = g_millis;
        loop();
        if (g_millis == before) g_millis++;                     // a loop() that did not sleep: 1 ms
    }
    if (mockEndHook()) mockEndHook()();                         // what a display shows at the end
    fputs(Serial.buf.c_str(), stdout);
}
