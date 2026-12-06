/*
 * SignalCount - why every signal list ends with SIG_COUNT
 *
 * SIG_COUNT is not an event. It stays last in the list, so it equals the
 * number of signals, and the static_assert under the list stops the build
 * when there are more than this board allows (8 on an Uno, 16 on a Mega, 32
 * on an ESP32 or STM32). Without that check the sketch would still compile,
 * but connect() would fail for the extra signals and they would never fire.
 *
 * The LED blinks, the number of blinks is printed every 2 seconds, and typing
 * r (then Enter) in the Serial Monitor at 115200 baud resets the count.
 * No wiring needed.
 *
 * Try it: add eight more signals above SIG_COUNT and compile for an Uno.
 */
#include <PulseEvents.h>

// Every event the sketch knows about. SIG_COUNT must stay LAST: it is not an
// event. The compiler numbers the names from 0, so SIG_COUNT gets the number
// of signals above it (here 3). Add new signals above SIG_COUNT, never below.
enum Sig : SignalId {
  SIG_BLINK,      // 0
  SIG_REPORT,     // 1
  SIG_RESET,      // 2
  SIG_COUNT       // 3 = how many signals there are
};

// Stops the build if this board cannot hold that many signals
// (8 on an Uno, 16 on a Mega, 32 on an ESP32 or STM32).
static_assert(SIG_COUNT <= PE_MAX_SIGNALS,
              "more signals than this board allows: raise PE_MAX_SIGNALS in PulseEventsSettings.h");

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // no LED_BUILTIN on this board: use your LED's pin
#endif

PulseEvents events;
bool ledOn = false;
unsigned long blinks = 0;

void onBlink() {
  ledOn = !ledOn;
  digitalWrite(LED_PIN, ledOn ? HIGH : LOW);
  blinks++;
}

void onReport() {
  Serial.print(F("Blinks so far: "));
  Serial.println(blinks);
}

void onReset() {
  blinks = 0;
  Serial.println(F("Count reset."));
}

// Runs if something goes wrong while the sketch runs. Code 4 means a signal
// number was too big: the mistake the static_assert above catches earlier.
void onProblem(uint8_t code, SignalId id, uint8_t detail) {
  (void)detail;
  Serial.print(F("PulseEvents problem "));
  Serial.print(code);
  Serial.print(F(" on signal "));
  Serial.println(id);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  events.setDiagnosticsCallback(onProblem);

  events.connect(SIG_BLINK, onBlink);
  events.connect(SIG_REPORT, onReport);
  events.connect(SIG_RESET, onReset);

  events.every(500, SIG_BLINK);              // toggle the LED every 0.5 s
  events.every(2000, SIG_REPORT);            // print the count every 2 s
  events.onKey(Serial, 'r', SIG_RESET);      // type r and press Enter to reset the count

  Serial.print(F("Signals used: "));
  Serial.print((int)SIG_COUNT);
  Serial.print(F(" of "));
  Serial.println((int)PE_MAX_SIGNALS);
}

void loop() {
  events.update();
}
