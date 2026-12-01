/*
 * Sensor - read a sensor on a timer and act only when the reading changes
 *
 * A reading is taken every second. It goes out as an event, but
 * setChangesOnly() drops the event when the reading is the same as the last
 * one, so the slot runs only for new values. Type ? and press Enter in the
 * Serial Monitor (115200 baud) to see the last reading and how long ago it
 * changed.
 *
 * The sensor here is pin A0 divided into 16 steps, so a knob on A0 works
 * (wired as in the Analog example). Put your own sensor in readSensor().
 */
#include <SignalSlot.h>

const uint8_t SENSOR_PIN = A0;

enum Sig : SignalId { SIG_READ, SIG_READING, SIG_ASK, SIG_COUNT };
static_assert(SIG_COUNT <= SS_MAX_SIGNALS, "more signals than this board allows: raise SS_MAX_SIGNALS (see Settings in the README)");

SignalSlot ss;

int readSensor() {
  return analogRead(SENSOR_PIN) / 64;    // 0..15
}

void takeReading() {
  ss.emit(SIG_READING, Arg::Int(readSensor()));
}

void onNewReading(Arg a) {
  Serial.print(F("Reading changed to "));
  Serial.println(a.i);
}

void onAsk() {
  Serial.print(F("Last reading "));
  Serial.print(ss.lastValue(SIG_READING).i);
  Serial.print(F(", changed "));
  Serial.print(ss.msSince(SIG_READING));
  Serial.println(F(" ms ago"));
}

void setup() {
  Serial.begin(115200);
#if defined(ARDUINO_ARCH_ESP32)
  analogReadResolution(10);              // 0..1023 like an Uno
#endif
  ss.connect(SIG_READ, takeReading);
  ss.connect(SIG_READING, onNewReading);
  ss.connect(SIG_ASK, onAsk);
  ss.setChangesOnly(SIG_READING);        // the same reading again is dropped
  ss.every(1000, SIG_READ);
  ss.onKey(Serial, '?', SIG_ASK);
}

void loop() {
  ss.update();
}
