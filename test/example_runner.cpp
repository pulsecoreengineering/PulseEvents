// Runs one example sketch on the host: types keys into Serial and sets pins at
// given times, calls setup() and loop() with a millisecond clock, and prints
// what the sketch wrote to Serial. Built and checked by examples.sh.
#include <Arduino.h>
#include <stdio.h>
uint32_t g_millis, g_micros_step; uint8_t g_pinLevel[64], g_pinMode[64]; MockSerial Serial;
#include EXAMPLE
struct Step { uint32_t at; char key; int pin; int level; };   // key 0: set pin to level
int main() {
    memset(g_pinLevel, HIGH, sizeof(g_pinLevel));               // buttons idle high (pull-up)
    static const Step steps[] = { STEPS };
    size_t next = 0, n = sizeof(steps) / sizeof(steps[0]);
    setup();
    while (g_millis < RUN_MS) {
        while (next < n && steps[next].at <= g_millis) {
            if (steps[next].key) Serial.in += steps[next].key;
            else g_pinLevel[steps[next].pin] = (uint8_t)steps[next].level;
            next++;
        }
        uint32_t before = g_millis;
        loop();
        if (g_millis == before) g_millis++;                     // a loop() that did not sleep: 1 ms
    }
    fputs(Serial.buf.c_str(), stdout);
}
