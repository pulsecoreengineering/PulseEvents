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
#include <SignalSlot.h>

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
static_assert(SIG_COUNT <= SS_MAX_SIGNALS,
              "more signals than this board allows: raise SS_MAX_SIGNALS in SignalSlotSettings.h");

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // no LED_BUILTIN on this board: use your LED's pin
#endif

SignalSlot ss;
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
  Serial.print(F("SignalSlot problem "));
  Serial.print(code);
  Serial.print(F(" on signal "));
  Serial.println(id);
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  ss.setDiagnosticsCallback(onProblem);

  ss.connect(SIG_BLINK, onBlink);
  ss.connect(SIG_REPORT, onReport);
  ss.connect(SIG_RESET, onReset);

  ss.every(500, SIG_BLINK);              // toggle the LED every 0.5 s
  ss.every(2000, SIG_REPORT);            // print the count every 2 s
  ss.onKey(Serial, 'r', SIG_RESET);      // type r and press Enter to reset the count

  Serial.print(F("Signals used: "));
  Serial.print((int)SIG_COUNT);
  Serial.print(F(" of "));
  Serial.println((int)SS_MAX_SIGNALS);
}

void loop() {
  ss.update();
}
