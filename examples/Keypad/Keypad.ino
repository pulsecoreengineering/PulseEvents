/*
 * Keypad - enter a code on a 4x4 keypad to unlock
 *
 * Type the code 1234 and press # to unlock; * clears what was typed. Each key
 * press arrives as a signal carrying the key's character, the same way a key
 * typed in the Serial Monitor does, so one slot takes both: without a keypad,
 * type the keys in the Serial Monitor (115200 baud) and press Enter.
 *
 * Wiring: a 4x4 membrane keypad. Its 8 wires, from the left with the keys
 * facing you, are the rows 1 to 4, then the columns 1 to 4. Rows to pins 9, 8,
 * 7 and 6, columns to pins 5, 4, 3 and 2. On an ESP32 use 13, 12, 14 and 27
 * for the rows and 26, 25, 33 and 32 for the columns; on an ESP8266 14, 12, 13
 * and 5 for the rows and 4, 0, 2 and 16 for the columns. A 3x4 keypad works
 * the same with three columns and the key list "123456789*0#".
 *
 * Keypads are on for every board except the smallest ones, such as the ATtiny85.
 */
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t ROW_PINS[4] = { 13, 12, 14, 27 };
const uint8_t COL_PINS[4] = { 26, 25, 33, 32 };
#elif defined(ESP8266)
const uint8_t ROW_PINS[4] = { 14, 12, 13, 5 };
const uint8_t COL_PINS[4] = { 4, 0, 2, 16 };
#else
const uint8_t ROW_PINS[4] = { 9, 8, 7, 6 };
const uint8_t COL_PINS[4] = { 5, 4, 3, 2 };
#endif
const char KEYS[] = "123A"
                    "456B"
                    "789C"
                    "*0#D";             // the keys row by row, as printed on the keypad
const char CODE[] = "1234";

enum Sig : SignalId { SIG_KEY, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
char typed[8];
uint8_t typedLen = 0;

void onKeyPress(Arg a) {
  char key = (char)a.i;
  if (key == '*') {
    typedLen = 0;
    Serial.println(F("Cleared."));
  } else if (key == '#') {
    typed[typedLen] = 0;
    Serial.println(strcmp(typed, CODE) == 0 ? F("Unlocked.") : F("Wrong code."));
    typedLen = 0;
  } else if (typedLen < sizeof(typed) - 1) {
    typed[typedLen++] = key;
    Serial.print('*');                   // show that a key arrived, not which
    if (typedLen == 1) Serial.println(F("  (# to enter, * to clear)"));
    else Serial.println();
  }
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_KEY, onKeyPress);
#if PE_ENABLE_KEYPADS
  events.addKeypad(ROW_PINS, 4, COL_PINS, 4, KEYS, SIG_KEY);
#else
  Serial.println(F("Keypads are turned off on this board: set PE_ENABLE_KEYPADS to 1 (see the README)."));
#endif
  events.onKey(Serial, 0, SIG_KEY);          // every key typed in the Serial Monitor too
  Serial.println(F("Enter the code."));
}

void loop() {
  events.update();
}
