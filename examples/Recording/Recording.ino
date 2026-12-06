/*
 * Recording - record events and play them back
 *
 * Open the Serial Monitor at 115200 baud, type a letter and press Enter:
 *   r  start recording
 *   a  event A     b  event B   (both are recorded while recording is on)
 *   s  stop recording
 *   p  play back at normal speed
 *   f  play back at double speed
 * No wiring needed. Playback keeps the original timing between events, and
 * the rest of the sketch keeps running while it plays.
 *
 * Recording is off on small boards like the Uno to save memory, and this
 * sketch then only prints how to turn it on (see "Changing a setting" in the
 * README). It is on for the Mega, Nano Every and 32-bit boards.
 */
#include <PulseEvents.h>

enum Sig : SignalId { SIG_A, SIG_B, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;

void onA() { Serial.print(millis()); Serial.println(F(" ms: A")); }
void onB() { Serial.print(millis()); Serial.println(F(" ms: B")); }

void setup() {
  Serial.begin(115200);
  events.connect(SIG_A, onA);
  events.connect(SIG_B, onB);
#if PE_ENABLE_RECORDING
  Serial.println(F("Type r, then a and b a few times, then s, then p or f."));
#else
  Serial.println(F("Recording is turned off on this board (PE_ENABLE_RECORDING)."));
  Serial.println(F("To turn it on, put #define PE_ENABLE_RECORDING 1 in PulseEventsSettings.h"));
  Serial.println(F("(see \"Changing a setting\" in the README)."));
#endif
}

void loop() {
  if (Serial.available()) {
    switch (Serial.read()) {
      case 'a': events.emit(SIG_A); break;
      case 'b': events.emit(SIG_B); break;
#if PE_ENABLE_RECORDING
      case 'r': events.startRecording(); Serial.println(F("Recording...")); break;
      case 's':
        events.stopRecording();
        Serial.print(F("Recorded "));
        Serial.print(events.getRecordingCount());
        Serial.println(F(" events."));
        break;
      case 'p': if (events.startPlayback(1.0f)) Serial.println(F("Playing back...")); break;
      case 'f': if (events.startPlayback(2.0f)) Serial.println(F("Playing back at double speed...")); break;
#endif
      default: break;
    }
  }
  events.update();                           // playback runs here
}
