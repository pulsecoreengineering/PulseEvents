/*
 * Diagnostics - see what the library is doing
 *
 * Shows the diagnostics callback, signal names that stay in flash, the
 * printSystemState() overview, and the peaks that tell you how big the queue
 * and the pools need to be.
 *
 * Open the Serial Monitor at 115200 baud, type a letter and press Enter:
 *   f  flood: emit more events at once than the queue can hold
 *   b  emit a signal number that does not exist
 *   p  print the overview and the peaks
 * No wiring needed.
 */
#include <SignalSlot.h>

enum Sig : SignalId { SIG_TICK, SIG_DATA, SIG_COUNT };

SignalSlot ss;
unsigned long ticks = 0;

// Names for printSystemState(). F("...") keeps them in flash on AVR boards.
const __FlashStringHelper* signalName(SignalId id) {
  switch (id) {
    case SIG_TICK: return F("tick");
    case SIG_DATA: return F("data");
    default:       return nullptr;
  }
}

// Called whenever the library meets a problem. The codes are listed in the README.
void onProblem(uint8_t code, SignalId id, uint8_t detail) {
  (void)detail;
  Serial.print(F("Problem "));
  Serial.print(code);
  switch (code) {
    case SS_DIAG_QUEUE_FULL: Serial.print(F(" (queue full, event dropped)")); break;
    case SS_DIAG_BAD_SIGNAL: Serial.print(F(" (no such signal)")); break;
    default: break;
  }
  Serial.print(F(" on signal "));
  Serial.println(id);
}

void onTick()       { ticks++; }
void onData(Arg a)  { (void)a; }

void printOverview() {
  ss.printSystemState();                 // slots, queue, schedules... in use now and at most
  Serial.print(F("Peak queue use: "));
  Serial.print((int)ss.peakQueued());
  Serial.print(F(" of "));
  Serial.println((int)SS_QUEUE_SIZE);
  Serial.print(F("Ticks so far: "));
  Serial.println(ticks);
}

void setup() {
  Serial.begin(115200);
  ss.setDiagnosticsCallback(onProblem);
  ss.setNameResolver(signalName);
  ss.connect(SIG_TICK, onTick);
  ss.connect(SIG_DATA, onData);
  ss.schedule(SIG_TICK, 1000, Arg(), true, 1000);
  printOverview();
  Serial.println(F("Type f, b or p"));
}

void loop() {
  if (Serial.available()) {
    switch (Serial.read()) {
      case 'f':
        for (uint8_t i = 0; i < SS_QUEUE_SIZE + 3; i++) ss.emit(SIG_DATA, Arg::Uint(i));
        Serial.print(F("Dropped so far: "));
        Serial.println(ss.droppedEvents());
        break;
      case 'b': ss.emit(SS_MAX_SIGNALS); break;
      case 'p': printOverview(); break;
      default: break;
    }
  }
  ss.update();
}
