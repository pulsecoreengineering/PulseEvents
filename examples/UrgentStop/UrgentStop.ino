/*
 * UrgentStop - an emergency stop that goes ahead of everything waiting
 *
 * Wiring: a stop button between pin 2 and GND (on an ESP32 use pin 18, on an
 * ESP8266 pin 14). Without a button, touch a wire from that pin to GND.
 *
 * Open the Serial Monitor at 115200 baud, type g and press Enter: five moves
 * are queued, and each takes half a second. Press the stop button while they
 * run. The stop is handled as soon as the move that is running ends, before
 * the moves still waiting, and those are then skipped. Type r to clear the
 * stop.
 *
 * SIG_STOP is marked urgent, so it has a queue of its own that update()
 * empties first: no number of waiting events can hold it back or crowd it
 * out. Comment out the setUrgent() line to see the difference: the stop then
 * waits until every move has run.
 *
 * Urgent signals are off on small boards like the Uno to save memory. The
 * sketch then says so and runs without them; see "Changing a setting" in the
 * README to turn them on. They are on for the Mega, Nano Every and 32-bit
 * boards.
 */
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t STOP_PIN = 18;
#elif defined(ESP8266)
const uint8_t STOP_PIN = 14;
#else
const uint8_t STOP_PIN = 2;
#endif

enum Sig : SignalId { SIG_GO, SIG_MOVE, SIG_STOP, SIG_RESET, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
bool stopped = false;

void PE_ISR_ATTR stopPressed() {         // PE_ISR_ATTR: IRAM on ESP32/ESP8266, empty elsewhere
  events.emitFromISR(SIG_STOP);
}

void onGo() {
  if (stopped) {
    Serial.println(F("Stopped: type r first."));
    return;
  }
  Serial.println(F("Job started: 5 moves"));
  for (int i = 1; i <= 5; i++) events.emit(SIG_MOVE, Arg::Int(i));   // they wait in the queue
}

void onMove(Arg a) {
  Serial.print(F("  move "));
  Serial.print((long)a.i);
  if (stopped) {
    Serial.println(F(" skipped"));
    return;
  }
  Serial.println();
  delay(500);                            // the motor runs; the stop button can be pressed now
}

void onStop() {
  if (stopped) return;                   // a bouncing contact can fire it more than once
  stopped = true;
  // Switch the motor drivers off here.
  Serial.println(F("EMERGENCY STOP"));
}

void onReset() {
  stopped = false;
  Serial.println(F("Stop cleared."));
}

void setup() {
  Serial.begin(115200);
  pinMode(STOP_PIN, INPUT_PULLUP);
  events.connect(SIG_GO, onGo);
  events.connect(SIG_MOVE, onMove);
  events.connect(SIG_STOP, onStop);
  events.connect(SIG_RESET, onReset);

#if PE_ENABLE_URGENT
  events.setUrgent(SIG_STOP);                // handled before every normal event waiting
#else
  Serial.println(F("Urgent signals are turned off on this board: the stop waits behind the moves."));
#endif
  events.setLatestOnly(SIG_STOP);            // a bouncing contact queues it only once

  events.onKey(Serial, 'g', SIG_GO);
  events.onKey(Serial, 'r', SIG_RESET);
  attachInterrupt(digitalPinToInterrupt(STOP_PIN), stopPressed, FALLING);
  Serial.println(F("Type g to start a job, then press the stop button."));
}

void loop() {
  events.update();
}
