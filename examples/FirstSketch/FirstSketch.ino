/*
 * FirstSketch - the smallest SignalSlot sketch
 *
 * Type t in the Serial Monitor (115200 baud) and press Enter: the LED turns
 * on or off. No wiring needed.
 *
 * It shows the four steps of every SignalSlot sketch: name the events, create
 * the bus, connect a function to an event, and report the event when it
 * happens. ss.update() in loop() then runs the connected functions.
 */
#include <SignalSlot.h>

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // this board has no LED_BUILTIN: use your LED's pin
#endif

// 1. Give each event a name. SIG_COUNT is not an event: it stays last, so it
//    equals the number of events, and the line below it stops the build if
//    there are more than this board allows (8 on an Uno).
enum Sig : SignalId { SIG_TOGGLE, SIG_COUNT };
static_assert(SIG_COUNT <= SS_MAX_SIGNALS, "more signals than this board allows: raise SS_MAX_SIGNALS (see Settings in the README)");

// 2. Create the event bus. One is enough for the whole sketch.
SignalSlot ss;

// 3. A slot: a normal function that runs when its signal happens.
bool ledOn = false;
void toggleLed() {
  ledOn = !ledOn;
  digitalWrite(LED_PIN, ledOn ? HIGH : LOW);
  Serial.println(ledOn ? F("LED on") : F("LED off"));
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  ss.connect(SIG_TOGGLE, toggleLed);     // 4. When SIG_TOGGLE happens, run toggleLed()
  Serial.println(F("Type t and press Enter."));
}

void loop() {
  if (Serial.available() && Serial.read() == 't') {
    ss.emit(SIG_TOGGLE);                 // 5. Report that it happened
  }
  ss.update();                           // 6. Run the slots for everything that happened
}
