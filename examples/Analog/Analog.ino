/*
 * Analog - react to a knob, a light sensor or a water sensor
 *
 * Wiring: a potentiometer (knob) with its middle leg on A0 and its outer legs
 * on GND and 5 V (3.3 V on a 3.3 V board). A light or water sensor with an
 * analog output works the same way: connect its output to A0.
 *
 * Turn the knob past three quarters and the LED comes on. Turn it back below
 * half and the LED goes off. Between the two nothing changes, so a reading
 * that wobbles near one level does not make the LED flicker. Open the Serial
 * Monitor at 115200 baud to see the reading each time it moves by 20 or more.
 */
#include <PulseEvents.h>

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // this board has no LED_BUILTIN: use your LED's pin
#endif
const uint8_t KNOB_PIN = A0;

enum Sig : SignalId { SIG_HIGH, SIG_LOW, SIG_KNOB, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;

// Each event carries the reading, 0 to 1023.
void onHigh(Arg reading) {
  digitalWrite(LED_PIN, HIGH);
  Serial.print(F("Above 768: LED on ("));
  Serial.print(reading.u);
  Serial.println(')');
}

void onLow(Arg reading) {
  digitalWrite(LED_PIN, LOW);
  Serial.print(F("Below 512: LED off ("));
  Serial.print(reading.u);
  Serial.println(')');
}

void onKnob(Arg reading) {
  Serial.print(F("Knob: "));
  Serial.println(reading.u);
}

void setup() {
  Serial.begin(115200);
#if defined(ARDUINO_ARCH_ESP32)
  analogReadResolution(10);              // 0..1023 like an Uno (the ESP32 reads 0..4095 by default)
#endif
  pinMode(LED_PIN, OUTPUT);
  events.connect(SIG_HIGH, onHigh);
  events.connect(SIG_LOW, onLow);
  events.connect(SIG_KNOB, onKnob);
  events.watchAnalog(KNOB_PIN, SIG_HIGH, 768, SIG_LOW, 512);   // on above 768, off below 512
  events.trackAnalog(KNOB_PIN, SIG_KNOB, 20);                  // report moves of 20 or more
}

void loop() {
  events.update();                           // the pin is read here, every 10 ms
}
