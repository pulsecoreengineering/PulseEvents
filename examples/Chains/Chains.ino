/*
 * Chains - one event starts a timed sequence
 *
 * Type g in the Serial Monitor (115200 baud) and press Enter: the valve opens
 * at once, the pump starts 2 seconds later and the mixer 3 seconds later.
 * Type x to stop. No wiring needed.
 *
 * Chains are off on small boards like the Uno to save memory, and this
 * sketch then only prints how to turn them on (see "Changing a setting" in
 * the README). They are on for the Mega, Nano Every and 32-bit boards.
 */
#include <PulseEvents.h>

enum Sig : SignalId { SIG_GO, SIG_VALVE_OPEN, SIG_PUMP_ON, SIG_MIXER_ON, SIG_STOP, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;

void onGo()        { Serial.println(F("Sequence started.")); }
void onValveOpen() { Serial.println(F("  valve open")); }
void onPumpOn()    { Serial.println(F("  pump on (2 s later)")); }
void onMixerOn()   { Serial.println(F("  mixer on (3 s later)")); }

void onStop() {
#if PE_ENABLE_SCHEDULING
  events.cancelAll(SIG_PUMP_ON);             // steps still waiting are cancelled
  events.cancelAll(SIG_MIXER_ON);
#endif
  Serial.println(F("Stopped."));
}

void setup() {
  Serial.begin(115200);
  events.connect(SIG_GO, onGo);
  events.connect(SIG_VALVE_OPEN, onValveOpen);
  events.connect(SIG_PUMP_ON, onPumpOn);
  events.connect(SIG_MIXER_ON, onMixerOn);
  events.connect(SIG_STOP, onStop);

#if PE_ENABLE_CHAINS
  SignalId steps[]  = { SIG_VALVE_OPEN, SIG_PUMP_ON, SIG_MIXER_ON };
  uint16_t delays[] = { 0, 2000, 3000 };   // ms after SIG_GO
  events.addChain(SIG_GO, steps, delays, 3);   // the arrays are copied, so they can be local
  Serial.println(F("Type g to start, x to stop."));
#else
  Serial.println(F("Chains are turned off on this board (PE_ENABLE_CHAINS)."));
  Serial.println(F("To turn them on, put #define PE_ENABLE_CHAINS 1 in PulseEventsSettings.h"));
  Serial.println(F("(see \"Changing a setting\" in the README)."));
#endif
}

void loop() {
  if (Serial.available()) {
    switch (Serial.read()) {
      case 'g': events.emit(SIG_GO); break;
      case 'x': events.emit(SIG_STOP); break;
      default: break;
    }
  }
  events.update();
}
