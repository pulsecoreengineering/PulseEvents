/*
 * Commands - a small serial console: commands with numbers after them
 *
 * Open the Serial Monitor at 115200 baud, choose "Newline" at the bottom of
 * the window, and type:
 *
 *   help            the list of commands
 *   led on          switch the LED on (led off: off)
 *   blink 200       blink the LED every 200 ms (blink 0: stop)
 *   move 10 -2.5    show how the two numbers are read
 *
 * No wiring needed: it uses the built-in LED.
 *
 * Commands are off on small boards like the Uno to save memory, and this
 * sketch then only says so; see "Changing a setting" in the README to turn
 * them on. They are on for the Mega, Nano Every and 32-bit boards.
 */
#include <PulseEvents.h>

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // the board names no built-in LED: use yours
#endif

enum Sig : SignalId { SIG_HELP, SIG_LED, SIG_BLINK, SIG_MOVE, SIG_UNKNOWN, SIG_TOGGLE, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;

#if PE_ENABLE_COMMANDS
SchedHandle blinkTimer = PE_INVALID_HANDLE;
bool ledOn = false;

void setLed(bool on) {
  ledOn = on;
  digitalWrite(LED_PIN, on ? HIGH : LOW);
}

void stopBlinking() {
  events.cancel(blinkTimer);
  blinkTimer = PE_INVALID_HANDLE;
}

void onHelp(const char*) {
  events.printCommands();
}

void onLed(const char* args) {           // args: what was typed after the name
  char word[4] = "";                    // stays empty if nothing was typed
  PulseEvents::argWord(args, 0, word, sizeof(word));
  if (strcmp(word, "on") == 0 || strcmp(word, "off") == 0) {
    stopBlinking();
    setLed(strcmp(word, "on") == 0);
    Serial.println(ledOn ? F("LED on") : F("LED off"));
  } else {
    Serial.println(F("Type led on or led off."));
  }
}

void onBlink(const char* args) {
  long ms = PulseEvents::argInt(args, 0, -1);      // -1 if missing or not a number
  if (ms < 0 || ms > 60000) {
    Serial.println(F("Type blink and a time from 0 to 60000 ms, such as blink 200."));
    return;
  }
  if (ms == 0) {
    stopBlinking();
    Serial.println(F("Blinking stopped."));
    return;
  }
  if (!events.setPeriod(blinkTimer, (uint32_t)ms))    // a running timer takes the new time
    blinkTimer = events.every((uint32_t)ms, SIG_TOGGLE);
  Serial.print(F("Blinking every "));
  Serial.print(ms);
  Serial.println(F(" ms"));
}

void onMove(const char* args) {
  float x = PulseEvents::argFloat(args, 0, NAN);
  float y = PulseEvents::argFloat(args, 1, NAN);
  if (PulseEvents::argCount(args) != 2 || isnan(x) || isnan(y)) {
    Serial.println(F("Type move and two numbers, such as move 10 -2.5."));
    return;
  }
  Serial.print(F("Moving by x "));
  Serial.print(x);
  Serial.print(F(", y "));
  Serial.println(y);
}

void onUnknown(const char* line) {       // the whole line
  Serial.print(F("Unknown command: "));
  Serial.println(line);
  Serial.println(F("Type help for the list."));
}

void onToggle() {
  setLed(!ledOn);
}
#endif

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
#if PE_ENABLE_COMMANDS
  events.connectString(SIG_HELP, onHelp);
  events.connectString(SIG_LED, onLed);
  events.connectString(SIG_BLINK, onBlink);
  events.connectString(SIG_MOVE, onMove);
  events.connectString(SIG_UNKNOWN, onUnknown);
  events.connect(SIG_TOGGLE, onToggle);

  events.onCommand(Serial, F("help"), SIG_HELP, F("this list"));
  events.onCommand(Serial, F("led"), SIG_LED, F("on | off: switch the LED"));
  events.onCommand(Serial, F("blink"), SIG_BLINK, F("<ms>: blink the LED, 0 stops"));
  events.onCommand(Serial, F("move"), SIG_MOVE, F("<x> <y>: two numbers, such as 10 -2.5"));
  events.onUnknownCommand(SIG_UNKNOWN);
  Serial.println(F("Type help and press Enter."));
#else
  Serial.println(F("Commands are turned off on this board: set PE_ENABLE_COMMANDS to 1 (see the README)."));
#endif
}

void loop() {
  events.update();                           // typed characters are read here
}
