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
struct Step { uint32_t at; char key; int pin; int level; };   // key 0: set pin to level, 1: analog pin
static void apply(const Step& st) {
    if (st.key == 1) g_analogLevel[st.pin] = (uint16_t)st.level;
    else if (st.key) Serial.in += st.key;
    else g_pinLevel[st.pin] = (uint8_t)st.level;
}
int main() {
    memset(g_pinLevel, HIGH, sizeof(g_pinLevel));               // buttons idle high (pull-up)
    static const Step steps[] = { STEPS };
    size_t next = 0, n = sizeof(steps) / sizeof(steps[0]);
    while (next < n && steps[next].at == 0) apply(steps[next++]);   // the state at power-on
    setup();
    while (g_millis < RUN_MS) {
        while (next < n && steps[next].at <= g_millis) apply(steps[next++]);
        uint32_t before = g_millis;
        loop();
        if (g_millis == before) g_millis++;                     // a loop() that did not sleep: 1 ms
    }
    fputs(Serial.buf.c_str(), stdout);
}
