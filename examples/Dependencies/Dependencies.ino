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
#include <SignalSlot.h>

enum Sig : SignalId { SIG_HOME, SIG_RUN, SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= SS_MAX_SIGNALS, "more signals than this board allows: raise SS_MAX_SIGNALS (see Settings in the README)");

SignalSlot ss;

void onHome() { Serial.println(F("Homed. You can run within the next 10 s.")); }
void onRun()  { Serial.println(F("Running.")); }

void onStop() {
  Serial.println(F("Stopped. Home again before the next run."));
  ss.unsatisfyDependency(SIG_HOME);           // forget that homing happened
}

void setup() {
  Serial.begin(115200);
  ss.connect(SIG_HOME, onHome);
  ss.connect(SIG_RUN, onRun);
  ss.connect(SIG_STOP, onStop);
  ss.addEventDependency(SIG_RUN, SIG_HOME, 10000);   // SIG_RUN needs SIG_HOME in the last 10 s
  Serial.println(F("Type h, r or x"));
}

void loop() {
  if (Serial.available()) {
    switch (Serial.read()) {
      case 'h': ss.emit(SIG_HOME); break;
      case 'r':
        if (!ss.areDependenciesMet(SIG_RUN)) Serial.println(F("Not homed (or too long ago): run ignored."));
        ss.emit(SIG_RUN);
        break;
      case 'x': ss.emit(SIG_STOP); break;
      default: break;
    }
  }
  ss.update();
}
