/*
 * Blink - blink an LED without delay(), using every() and after()
 *
 * The LED blinks every half second. after() stops the blinking once,
 * 10 seconds from the start. A second every() prints how long the board has
 * been running, every 2 seconds.
 *
 * No wiring needed. Open the Serial Monitor at 115200 baud.
 */
#include <PulseEvents.h>

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // this board has no LED_BUILTIN: use your LED's pin
#endif

enum Sig : SignalId { SIG_BLINK, SIG_STOP_BLINKING, SIG_REPORT, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
SchedHandle blinking;                    // remembers the blink timer so it can be stopped
bool ledOn = false;

void blink() {
  ledOn = !ledOn;
  digitalWrite(LED_PIN, ledOn ? HIGH : LOW);
}

void stopBlinking() {
  events.cancel(blinking);
  digitalWrite(LED_PIN, LOW);
  Serial.println(F("Stopped blinking."));
}

void report() {
  Serial.print(F("Running for "));
  Serial.print(millis() / 1000);
  Serial.println(F(" s"));
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  events.connect(SIG_BLINK, blink);
  events.connect(SIG_STOP_BLINKING, stopBlinking);
  events.connect(SIG_REPORT, report);

  blinking = events.every(500, SIG_BLINK);   // every 0.5 s
  events.after(10000, SIG_STOP_BLINKING);    // once, after 10 s
  events.every(2000, SIG_REPORT);            // every 2 s
}

void loop() {
  events.update();                           // the timers are checked here
}
