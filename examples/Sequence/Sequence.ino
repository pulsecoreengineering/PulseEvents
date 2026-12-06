/*
 * Sequence - home an axis, written as steps that wait
 *
 * Homing finds the zero point of a machine axis: move toward the limit
 * switch until it closes, back off until it opens, then come back slowly so
 * the switch closes at the same spot every time. Each step waits for
 * something: a signal, some time, or a pin. A sequence writes these steps one
 * after the other, as plain code, and PulseEvents carries it on from one wait
 * to the next while loop() keeps running.
 *
 * Wiring: a limit switch between pin 3 and GND (on an ESP32 use pin 19, on an
 * ESP8266 pin 12). Without one, type l and press Enter each time the switch
 * should close.
 *
 * Open the Serial Monitor at 115200 baud and type h to home. Type x to stop
 * homing at any step. If the switch does not close within 5 seconds, homing
 * fails.
 *
 * Sequences are off on small boards like the Uno to save memory, and this
 * sketch then only says so; see "Changing a setting" in the README to turn
 * them on. They are on for the Mega, Nano Every and 32-bit boards.
 */
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t LIMIT_PIN = 19;
#elif defined(ESP8266)
const uint8_t LIMIT_PIN = 12;
#else
const uint8_t LIMIT_PIN = 3;
#endif

enum Sig : SignalId { SIG_HOME, SIG_ABORT, SIG_LIMIT_PIN, SIG_LIMIT, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
long position = 0;
bool homed = false;

void motor(int speed) {                  // below 0: toward the switch, 0: stop
  (void)speed;                           // drive your stepper or motor here
}

#if PE_ENABLE_SEQUENCES
// The steps. The function returns at every PE_ wait and is called again when
// the wait is over, so values that must last go in globals, not local
// variables.
void homingSteps(PESequence& seq) {
  PE_BEGIN(seq);
  Serial.println(F("Homing: moving toward the switch"));
  homed = false;
  motor(-200);
  PE_AWAIT(seq, 5000, SIG_LIMIT);        // the switch closes, or 5 s pass
  motor(0);
  if (seq.timedOut()) {
    Serial.println(F("Homing failed: the switch did not close within 5 s"));
    PE_EXIT(seq);
  }

  Serial.println(F("Switch closed: backing off"));
  motor(+50);
  PE_DELAY(seq, 300);
  PE_WAIT_UNTIL(seq, 2000, digitalRead(LIMIT_PIN) == HIGH);   // until it opens
  motor(0);
  if (seq.timedOut()) {
    Serial.println(F("Homing failed: the switch stays closed"));
    PE_EXIT(seq);
  }

  Serial.println(F("Coming back slowly"));
  motor(-20);
  PE_AWAIT(seq, 3000, SIG_LIMIT);
  motor(0);
  if (seq.timedOut()) {
    Serial.println(F("Homing failed on the slow pass"));
    PE_EXIT(seq);
  }

  position = 0;
  homed = true;
  Serial.println(F("Homed: position 0"));
  PE_END(seq);
}

PESequence homing(homingSteps);

void onHome() {
  if (homing.isRunning()) Serial.println(F("Already homing."));
  else events.startSequence(homing);
}

void onAbort() {
  if (!homing.isRunning()) return;
  events.stopSequence(homing);               // stops it at whatever step it is
  motor(0);
  Serial.println(F("Homing stopped."));
}

void onLimitPin(Arg level) {             // the switch pin changed: closed is LOW
  if (level.i == LOW) events.emit(SIG_LIMIT);
}
#endif

void setup() {
  Serial.begin(115200);
#if PE_ENABLE_SEQUENCES
  pinMode(LIMIT_PIN, INPUT_PULLUP);
  events.connect(SIG_HOME, onHome);
  events.connect(SIG_ABORT, onAbort);
  events.connect(SIG_LIMIT_PIN, onLimitPin);
  events.watchPin(LIMIT_PIN, SIG_LIMIT_PIN);
  events.onKey(Serial, 'h', SIG_HOME);
  events.onKey(Serial, 'x', SIG_ABORT);
  events.onKey(Serial, 'l', SIG_LIMIT);      // l: as if the switch closed
  Serial.println(F("Type h to home, x to stop."));
#else
  Serial.println(F("Sequences are turned off on this board: set PE_ENABLE_SEQUENCES to 1 (see the README)."));
#endif
}

void loop() {
  events.update();
}
