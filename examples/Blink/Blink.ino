/*
 * Blink - blink an LED without delay(), using schedules
 *
 * The LED blinks every half second. A second schedule, which runs only
 * once, stops the blinking after 10 seconds. A third prints how long the
 * board has been running, every 2 seconds.
 *
 * No wiring needed. Open the Serial Monitor at 115200 baud.
 */
#include <SignalSlot.h>

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // this board has no LED_BUILTIN: use your LED's pin
#endif

enum Sig : SignalId { SIG_BLINK, SIG_STOP_BLINKING, SIG_REPORT, SIG_COUNT };

SignalSlot ss;
SchedHandle blinking;                    // remembers the blink schedule so it can be stopped
bool ledOn = false;

void blink() {
  ledOn = !ledOn;
  digitalWrite(LED_PIN, ledOn ? HIGH : LOW);
}

void stopBlinking() {
  ss.cancel(blinking);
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
  ss.connect(SIG_BLINK, blink);
  ss.connect(SIG_STOP_BLINKING, stopBlinking);
  ss.connect(SIG_REPORT, report);

  blinking = ss.schedule(SIG_BLINK, 500, Arg(), true, 500);   // in 0.5 s, then every 0.5 s
  ss.schedule(SIG_STOP_BLINKING, 10000);                       // once, after 10 s
  ss.schedule(SIG_REPORT, 2000, Arg(), true, 2000);            // every 2 s
}

void loop() {
  ss.update();                           // the schedules are checked here
}
