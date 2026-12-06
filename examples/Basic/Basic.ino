/*
 * Basic - machine + sensors demo
 *
 * Signals are plain enum ids. Rules (throttle, dependency, schedule) are set
 * up once; loop() just calls events.update().
 *
 * Serial commands (115200):  s start   x stop   i idle   t read temperature   ? info
 */
#include <PulseEvents.h>

enum Sig : SignalId {
    SIG_START, SIG_STOP, SIG_IDLE,
    SIG_READ_TEMP, SIG_READ_HUM, SIG_SHOW_TEMP, SIG_SHOW_HUM,
    SIG_COUNT
};
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;

#ifdef LED_BUILTIN
const uint8_t LED_PIN = LED_BUILTIN;
#else
const uint8_t LED_PIN = 13;              // board defines no built-in LED (e.g. generic ESP32): use yours
#endif

// ---------- slots ----------
void startMachine() { Serial.println(F("  ** Machine STARTED")); }
void idleMachine()  { Serial.println(F("  ** Machine IDLE")); }
void stopMachine()  {
    Serial.println(F("  ** Machine STOPPED"));
    digitalWrite(LED_PIN, LOW);
    events.unsatisfyDependency(SIG_START);       // idle is blocked again until the next start
}

void readTemp() { events.emit(SIG_SHOW_TEMP, Arg::Float(random(100, 350) / 10.0f)); }
void readHum()  { events.emit(SIG_SHOW_HUM,  Arg::Float(random(300, 900) / 10.0f)); }
void showTemp(Arg a) { Serial.print(F("    Temperature: ")); Serial.print(a.f, 1); Serial.println(F(" C")); }
void showHum(Arg a)  { Serial.print(F("    Humidity: "));    Serial.print(a.f, 1); Serial.println(F(" %")); }

// ---------- diagnostics (codes, not strings: zero RAM) ----------
void onDiag(uint8_t code, SignalId id, uint8_t detail) {
    Serial.print(F("[events] diag code=")); Serial.print(code);
    Serial.print(F(" signal=")); Serial.print(id);
    Serial.print(F(" detail=")); Serial.println(detail);
}

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);

    events.setDiagnosticsCallback(onDiag);

    events.connect(SIG_START, startMachine);
    events.connect(SIG_STOP,  stopMachine);
    events.connect(SIG_IDLE,  idleMachine);
    events.connect(SIG_READ_TEMP, readTemp);
    events.connect(SIG_READ_HUM,  readHum);
    events.connect(SIG_SHOW_TEMP, showTemp);
    events.connect(SIG_SHOW_HUM,  showHum);

    // idle may only fire after start has fired
    events.addEventDependency(SIG_IDLE, SIG_START);
    // no rapid start/stop cycling
    events.setThrottle(SIG_START, 1000);
    events.setThrottle(SIG_STOP, 1000);
    // idle ping every second; sensors every 3 s / 3.5 s
    events.schedule(SIG_IDLE, 1000, Arg(), true, 1000);
    events.schedule(SIG_READ_TEMP, 2000, Arg(), true, 3000);
    events.schedule(SIG_READ_HUM,  2500, Arg(), true, 3500);
    events.setThrottle(SIG_READ_TEMP, 500);      // manual 't' presses can't spam the sensor

    Serial.println(F("PulseEvents ready. s/x/i/t/?"));
}

void loop() {
    events.update();                             // scheduler + debounce + event dispatch

    if (Serial.available()) {
        switch (Serial.read()) {
            case 's': events.emit(SIG_START);     break;
            case 'x': events.emit(SIG_STOP);      break;
            case 'i': events.emit(SIG_IDLE);      break;
            case 't': events.emit(SIG_READ_TEMP); break;
            case '?': events.printSystemState();  break;
            default: break;
        }
    }
}
