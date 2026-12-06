/*
 * Dependencies - "run only after homing", from the Serial Monitor
 *
 * A machine may only run after it has been homed, and homing only counts
 * for 10 seconds. Open the Serial Monitor at 115200 baud, type a letter and
 * press Enter:
 *   h  home the machine
 *   r  run (ignored unless it was homed in the last 10 seconds)
 *   x  stop: the machine must be homed again before the next run
 * No wiring needed.
 */
#include <PulseEvents.h>

enum Sig : SignalId { SIG_HOME, SIG_RUN, SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;

void onHome() { Serial.println(F("Homed. You can run within the next 10 s.")); }
void onRun()  { Serial.println(F("Running.")); }

void onStop() {
  Serial.println(F("Stopped. Home again before the next run."));
  events.unsatisfyDependency(SIG_HOME);           // forget that homing happened
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_HOME, onHome);
  events.connect(SIG_RUN, onRun);
  events.connect(SIG_STOP, onStop);
  events.addEventDependency(SIG_RUN, SIG_HOME, 10000);   // SIG_RUN needs SIG_HOME in the last 10 s
  Serial.println(F("Type h, r or x"));
}

void loop() {
  if (Serial.available()) {
    switch (Serial.read()) {
      case 'h': events.emit(SIG_HOME); break;
      case 'r':
        if (!events.areDependenciesMet(SIG_RUN)) Serial.println(F("Not homed (or too long ago): run ignored."));
        events.emit(SIG_RUN);
        break;
      case 'x': events.emit(SIG_STOP); break;
      default: break;
    }
  }
  events.update();
}
