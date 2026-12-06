/*
 * Channels - pass structs from an interrupt to the main loop
 *
 * An interrupt on pin 2 counts pulses: from a button, a reed switch, a flow
 * meter or a sensor output. For each pulse it copies a record (its number and
 * the time in microseconds) into a channel, a small queue of structs, and
 * emits a signal. The slot for that signal takes out every record waiting and
 * prints it. The interrupt also writes the count and the time between the
 * last two pulses into a mailbox, which keeps only the newest value, and a
 * timer reads that once a second.
 *
 * Both copy the data in and out, so the interrupt and the main loop never see
 * a struct the other one is halfway through writing.
 *
 * Wiring: a button or a sensor output between pin 2 and GND (on an ESP32 use
 * pin 18, on an ESP8266 pin 14). Without one, type p and press Enter for a
 * pulse. Open the Serial Monitor at 115200 baud.
 */
#include <PulseEvents.h>

#if defined(ESP32)
const uint8_t PULSE_PIN = 18;
#elif defined(ESP8266)
const uint8_t PULSE_PIN = 14;
#else
const uint8_t PULSE_PIN = 2;
#endif

enum Sig : SignalId { SIG_PULSE, SIG_REPORT, SIG_KEY, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

struct Pulse {
  uint16_t number;
  uint32_t atUs;                         // micros() when it came
};

struct Rate {
  uint32_t count;                        // pulses so far
  uint32_t gapUs;                        // time between the last two pulses
};

PulseEvents events;
PEChannel<Pulse, 8> pulses;              // up to 8 records waiting
PEMailbox<Rate> rate;                    // only the newest value

uint16_t pulseCount = 0;                 // used by recordPulse() only
uint32_t lastPulseUs = 0;

void PE_ISR_ATTR recordPulse() {         // PE_ISR_ATTR: IRAM on ESP32/ESP8266, empty elsewhere
  uint32_t now = micros();
  pulseCount++;
  Pulse p = { pulseCount, now };
  pulses.push(p);                        // a full channel refuses it: see dropped()
  Rate r = { pulseCount, now - lastPulseUs };
  rate.write(r);
  lastPulseUs = now;
  events.emitFromISR(SIG_PULSE);
}

void onPulse() {
  Pulse p;
  while (pulses.pop(p)) {                // everything waiting, oldest first
    Serial.print(F("Pulse "));
    Serial.print(p.number);
    Serial.print(F(" at "));
    Serial.print((unsigned long)p.atUs);
    Serial.println(F(" us"));
  }
}

void onReport() {
  Rate r;
  if (rate.read(r)) {                    // true only if it changed since the last read
    Serial.print(F("Pulses so far: "));
    Serial.print((unsigned long)r.count);
    Serial.print(F(", the last two "));
    Serial.print((unsigned long)(r.gapUs / 1000));
    Serial.println(F(" ms apart"));
  }
  if (pulses.dropped()) {
    Serial.print(F("Records lost because the channel was full: "));
    Serial.println(pulses.dropped());
  }
}

void onKey() {                           // p: the same as a pulse on the pin
  // A real pulse must not run recordPulse() at the same time, so its
  // interrupt is off for a moment. (noInterrupts() does nothing on ESP32.)
  detachInterrupt(digitalPinToInterrupt(PULSE_PIN));
  recordPulse();
  attachInterrupt(digitalPinToInterrupt(PULSE_PIN), recordPulse, FALLING);
}

void setup() {
  Serial.begin(115200);
  pinMode(PULSE_PIN, INPUT_PULLUP);
  events.connect(SIG_PULSE, onPulse);
  events.connect(SIG_REPORT, onReport);
  events.connect(SIG_KEY, onKey);
  events.setLatestOnly(SIG_PULSE);           // a burst of pulses waits as one event
  events.every(1000, SIG_REPORT);
  events.onKey(Serial, 'p', SIG_KEY);
  attachInterrupt(digitalPinToInterrupt(PULSE_PIN), recordPulse, FALLING);
  Serial.println(F("Waiting for pulses on the pin, or type p."));
}

void loop() {
  events.update();
}
