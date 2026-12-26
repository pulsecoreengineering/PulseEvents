/*
 * AnalogKeypad - a 4x4 keypad on one analog pin, with keys that repeat and a key to hold
 *
 * A setpoint you change from the keypad: A and B step it up and down, and keep
 * stepping while you hold them; type a number and press # to set it, * clears
 * what you typed, and holding D for a second saves the setpoint. Without a
 * keypad, type the keys in the Serial Monitor (115200 baud) and press Enter:
 * they arrive the same way, but cannot be held.
 *
 * Wiring: a resistor ladder gives every key its own voltage on A0.
 *   5V to keypad pin 1 (row 1)
 *   rows:    pin 1 -4.7k- pin 2 -4.7k- pin 3 -4.7k- pin 4
 *   columns: pin 5 -1k-   pin 6 -1k-   pin 7 -1k-   pin 8
 *   keypad pin 8 (column 4) to A0, and 10k from A0 to GND
 * LEVELS below are the readings these resistors give on a 5 V board. Resistors
 * are never exact, so on your board print the readings first: uncomment the
 * trackAnalog() line, press each key and put the numbers you see in LEVELS.
 *
 * Keypads are on for every board except the smallest ones, such as the ATtiny85.
 */
#include <PulseEvents.h>

const char KEYS[] = "123A"
                    "456B"
                    "789C"
                    "*0#D";             // the keys row by row, as printed on the keypad
const uint16_t LEVELS[16] = {           // what A0 reads for each key, in the same order
  787, 852, 930, 1023,
  578, 613, 652, 696,
  457, 478, 501, 527,
  377, 392, 408, 424
};
const uint16_t NO_KEY = 0;              // the 10k pull-down holds A0 at 0 with no key down

enum Sig : SignalId { SIG_KEY, SIG_HOLD, SIG_READING, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
int setpoint = 50;
int typed = -1;                         // -1: nothing typed

void show() {
  Serial.print(F("Setpoint: "));
  Serial.println(setpoint);
}

void onKeyPress(Arg a) {
  char key = (char)a.i;
  if (key == 'A' && setpoint < 100) { setpoint++; show(); }
  else if (key == 'B' && setpoint > 0) { setpoint--; show(); }
  else if (key >= '0' && key <= '9') {
    typed = (typed < 0 ? 0 : typed) * 10 + (key - '0');
    if (typed > 100) typed = 100;
    Serial.print(F("Typed: "));
    Serial.println(typed);
  } else if (key == '#' && typed >= 0) { setpoint = typed; typed = -1; show(); }
  else if (key == '*') { typed = -1; Serial.println(F("Cleared.")); }
}

void onKeyHold(Arg a) {
  if ((char)a.i == 'D') {
    Serial.print(F("Saved setpoint "));
    Serial.println(setpoint);
  }
}

void onReading(Arg a) {
  Serial.print(F("A0 reads "));
  Serial.println(a.u);
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_KEY, onKeyPress);
  events.connect(SIG_HOLD, onKeyHold);
  events.connect(SIG_READING, onReading);
#if PE_ENABLE_KEYPADS
  events.addAnalogKeypad(A0, KEYS, LEVELS, NO_KEY, SIG_KEY, PE_NONE, SIG_HOLD);
  events.setKeypadRepeat(SIG_KEY, "AB");   // A and B repeat while held
  // events.trackAnalog(A0, SIG_READING, 5);  // uncomment to see the reading of each key
#else
  Serial.println(F("Keypads are turned off on this board: set PE_ENABLE_KEYPADS to 1 (see the README)."));
#endif
  events.onKey(Serial, 0, SIG_KEY);        // every key typed in the Serial Monitor too
  Serial.println(F("A and B change the setpoint, digits and # set it, hold D to save."));
  show();
}

void loop() {
  events.update();
}
