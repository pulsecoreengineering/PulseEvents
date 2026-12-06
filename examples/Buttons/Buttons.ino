/*
 * Buttons - click, long press and double click from one push button
 *
 * Wiring: a push button between pin 2 and GND. No resistor is needed: the
 * library switches on the pin's internal pull-up.
 *
 * Click: the LED turns on or off. Long press (hold for 0.8 s): the LED turns
 * off. Double click: the LED blinks three times. Open the Serial Monitor at
 * 115200 baud to see each event.
 */
#include <PulseEvents.h>

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // this board has no LED_BUILTIN: use your LED's pin
#endif
const uint8_t BUTTON_PIN = 2;

enum Sig : SignalId { SIG_CLICK, SIG_LONG_PRESS, SIG_DOUBLE_CLICK, SIG_BLINK, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
bool ledOn = false;
uint8_t blinksLeft = 0;

void setLed(bool on) {
  ledOn = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
}

void onClick()     { Serial.println(F("click"));      setLed(!ledOn); }
void onLongPress() { Serial.println(F("long press")); setLed(false); }

void onDoubleClick() {
  Serial.println(F("double click"));
  blinksLeft = 6;                        // 6 changes = 3 blinks
  events.schedule(SIG_BLINK, 0);             // start right away
}

void blinkStep() {
  setLed(!ledOn);
  blinksLeft--;
  if (blinksLeft > 0) events.schedule(SIG_BLINK, 150);   // next change in 150 ms
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  events.connect(SIG_CLICK, onClick);
  events.connect(SIG_LONG_PRESS, onLongPress);
  events.connect(SIG_DOUBLE_CLICK, onDoubleClick);
  events.connect(SIG_BLINK, blinkStep);
  events.addButton(BUTTON_PIN, SIG_CLICK, SIG_LONG_PRESS, SIG_DOUBLE_CLICK);
  Serial.println(F("Click, hold or double-click the button on pin 2."));
}

void loop() {
  events.update();                           // the button is read here
}
