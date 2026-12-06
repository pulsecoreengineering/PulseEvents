/*
 * Diagnostics - see what the library is doing
 *
 * Shows the diagnostics callback, signal names that stay in flash, the
 * printSystemState() overview, the peaks that tell you how big the queue and
 * the pools need to be, and the trace that prints every event.
 *
 * Open the Serial Monitor at 115200 baud, type a letter and press Enter:
 *   f  flood: emit more events at once than the queue can hold
 *   b  emit a signal number that does not exist
 *   p  print the overview and the peaks
 *   t  turn the trace on or off
 * No wiring needed.
 */
#include <PulseEvents.h>

enum Sig : SignalId { SIG_TICK, SIG_DATA, SIG_FLOOD, SIG_BAD, SIG_PRINT, SIG_TRACE, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
unsigned long ticks = 0;
bool tracing = false;

// Names for printSystemState(). F("...") keeps them in flash on AVR boards.
const __FlashStringHelper* signalName(SignalId id) {
  switch (id) {
    case SIG_TICK:  return F("tick");
    case SIG_DATA:  return F("data");
    case SIG_TRACE: return F("trace");
    default:       return nullptr;
  }
}

// Called whenever the library meets a problem. The codes are listed in the README.
void onProblem(uint8_t code, SignalId id, uint8_t detail) {
  (void)detail;
  Serial.print(F("Problem "));
  Serial.print(code);
  switch (code) {
    case PE_DIAG_QUEUE_FULL: Serial.print(F(" (queue full, event dropped)")); break;
    case PE_DIAG_BAD_SIGNAL: Serial.print(F(" (no such signal)")); break;
    default: break;
  }
  Serial.print(F(" on signal "));
  Serial.println(id);
}

void onTick()       { ticks++; }
void onData(Arg a)  { (void)a; }

void flood() {
  for (uint8_t i = 0; i < PE_QUEUE_SIZE + 3; i++) events.emit(SIG_DATA, Arg::Uint(i));
  Serial.print(F("Dropped so far: "));
  Serial.println(events.droppedEvents());
}

void emitBadSignal() { events.emit(PE_MAX_SIGNALS); }

void toggleTrace() {
  tracing = !tracing;
  if (tracing) events.traceTo(Serial);       // a line for every event from now on
  else events.traceOff();
  Serial.println(tracing ? F("Trace on") : F("Trace off"));
}

void printOverview() {
  events.printSystemState();                 // slots, queue, schedules... in use now and at most
  Serial.print(F("Peak queue use: "));
  Serial.print((int)events.peakQueued());
  Serial.print(F(" of "));
  Serial.println((int)PE_QUEUE_SIZE);
  Serial.print(F("Ticks so far: "));
  Serial.println(ticks);
}

void setup() {
  Serial.begin(115200);
  events.setDiagnosticsCallback(onProblem);
  events.setNameResolver(signalName);
  events.connect(SIG_TICK, onTick);
  events.connect(SIG_DATA, onData);
  events.connect(SIG_FLOOD, flood);
  events.connect(SIG_BAD, emitBadSignal);
  events.connect(SIG_PRINT, printOverview);
  events.connect(SIG_TRACE, toggleTrace);
  events.onKey(Serial, 'f', SIG_FLOOD);
  events.onKey(Serial, 'b', SIG_BAD);
  events.onKey(Serial, 'p', SIG_PRINT);
  events.onKey(Serial, 't', SIG_TRACE);
  events.every(1000, SIG_TICK);
  printOverview();
  Serial.println(F("Type f, b, p or t"));
}

void loop() {
  events.update();                           // keys are read here too
}
