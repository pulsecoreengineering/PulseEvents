/*
 * Rules - throttle, condition and debounce, from the Serial Monitor
 *
 * Open the Serial Monitor at 115200 baud, type a letter and press Enter:
 *   r  ask for a report. Reports are throttled: at most one every 2 seconds.
 *   e  switch reports on or off. A condition blocks them while they are off.
 *   s  save. Type it several times quickly: saving is debounced, so it
 *      happens once, 1 second after the last s.
 *   ?  show how many events the rules have blocked so far.
 * No wiring needed.
 */
#include <SignalSlot.h>

enum Sig : SignalId { SIG_REPORT, SIG_SAVE, SIG_COUNT };
static_assert(SIG_COUNT <= SS_MAX_SIGNALS, "more signals than this board allows: raise SS_MAX_SIGNALS (see Settings in the README)");

SignalSlot ss;
bool reportsOn = true;
unsigned long saves = 0;

bool reportsAllowed() { return reportsOn; }   // the condition for SIG_REPORT

void report() {
  Serial.print(F("Report at "));
  Serial.print(millis());
  Serial.println(F(" ms"));
}

void save() {
  saves++;
  Serial.print(F("Saved ("));
  Serial.print(saves);
  Serial.println(F(" so far)"));
}

void setup() {
  Serial.begin(115200);
  ss.connect(SIG_REPORT, report);
  ss.connect(SIG_SAVE, save);
  ss.setThrottle(SIG_REPORT, 2000);           // at most once every 2 s
  ss.setCondition(SIG_REPORT, reportsAllowed);// only while reportsAllowed() is true
  ss.setDebounce(SIG_SAVE, 1000);             // once, 1 s after the last request
  Serial.println(F("Type r, e, s or ?"));
}

void loop() {
  if (Serial.available()) {
    switch (Serial.read()) {
      case 'r': ss.emit(SIG_REPORT); break;
      case 'e':
        reportsOn = !reportsOn;
        Serial.println(reportsOn ? F("Reports on") : F("Reports off"));
        break;
      case 's': ss.emit(SIG_SAVE); Serial.println(F("save requested")); break;
      case '?':
        Serial.print(F("Blocked reports: "));
        Serial.print(ss.getBlockedCount(SIG_REPORT));
        Serial.print(F("   merged saves: "));
        Serial.println(ss.getBlockedCount(SIG_SAVE));
        break;
      default: break;
    }
  }
  ss.update();
}
