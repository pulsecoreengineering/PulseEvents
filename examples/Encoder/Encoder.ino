/*
 * Encoder - set a number with a rotary encoder, two buttons or the keyboard
 *
 * Wiring (any of these, or none at all):
 *   - a rotary encoder module (KY-040): CLK to pin 2, DT to pin 3, + to 5 V
 *     and GND to GND
 *   - two push buttons, one from pin 4 to GND (down) and one from pin 5 to GND
 *     (up). Hold one and the number keeps changing.
 * On an ESP32 use pins 18, 19, 21 and 22 instead, on an ESP8266 14, 12, 13
 * and 5 (D5, D6, D7 and D1).
 *
 * Open the Serial Monitor at 115200 baud. Without any wiring, type + or - and
 * press Enter. Type 0 to go back to zero. The number stays between 0 and 100.
 */
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t ENC_CLK = 18, ENC_DT = 19, DOWN_PIN = 21, UP_PIN = 22;
#elif defined(ESP8266)
const uint8_t ENC_CLK = 14, ENC_DT = 12, DOWN_PIN = 13, UP_PIN = 5;
#else
const uint8_t ENC_CLK = 2, ENC_DT = 3, DOWN_PIN = 4, UP_PIN = 5;
#endif

enum Sig : SignalId { SIG_TURN, SIG_UP, SIG_DOWN, SIG_ZERO, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
int value = 50;

void show() {
  Serial.print(F("Value: "));
  Serial.println(value);
}

void change(int by) {
  value += by;
  if (value < 0) value = 0;
  if (value > 100) value = 100;
  show();
}

void onTurn(Arg a) { change(a.i); }      // +1 or -1 for each click of the encoder
void onUp()        { change(+1); }
void onDown()      { change(-1); }
void onZero()      { value = 0; show(); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_TURN, onTurn);
  events.connect(SIG_UP, onUp);
  events.connect(SIG_DOWN, onDown);
  events.connect(SIG_ZERO, onZero);

  events.addEncoder(ENC_CLK, ENC_DT, SIG_TURN);   // swap the two pins if it counts the wrong way
  events.addRepeatButton(UP_PIN, SIG_UP);
  events.addRepeatButton(DOWN_PIN, SIG_DOWN);
  // A button module or touch sensor whose output goes HIGH when pressed:
  //   events.setPressedLevel(UP_PIN, HIGH);
  events.onKey(Serial, '+', SIG_UP);
  events.onKey(Serial, '-', SIG_DOWN);
  events.onKey(Serial, '0', SIG_ZERO);
  show();
}

void loop() {
  events.update();                           // the encoder, buttons and keys are read here
}
