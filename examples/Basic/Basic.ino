/*
 * Basic - machine + sensors demo
 *
 * Signals are plain enum ids. Rules (throttle, dependency, schedule) are set
 * up once; loop() just calls ss.update().
 *
 * Serial commands (115200):  s start   x stop   i idle   t read temperature   ? info
 */
#include <SignalSlot.h>

enum Sig : SignalId {
    SIG_START, SIG_STOP, SIG_IDLE,
    SIG_READ_TEMP, SIG_READ_HUM, SIG_SHOW_TEMP, SIG_SHOW_HUM,
    SIG_COUNT
};
static_assert(SIG_COUNT <= SS_MAX_SIGNALS, "more signals than this board allows: raise SS_MAX_SIGNALS (see Settings in the README)");

SignalSlot ss;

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
    ss.unsatisfyDependency(SIG_START);       // idle is blocked again until the next start
}

void readTemp() { ss.emit(SIG_SHOW_TEMP, Arg::Float(random(100, 350) / 10.0f)); }
void readHum()  { ss.emit(SIG_SHOW_HUM,  Arg::Float(random(300, 900) / 10.0f)); }
void showTemp(Arg a) { Serial.print(F("    Temperature: ")); Serial.print(a.f, 1); Serial.println(F(" C")); }
void showHum(Arg a)  { Serial.print(F("    Humidity: "));    Serial.print(a.f, 1); Serial.println(F(" %")); }

// ---------- diagnostics (codes, not strings: zero RAM) ----------
void onDiag(uint8_t code, SignalId id, uint8_t detail) {
    Serial.print(F("[ss] diag code=")); Serial.print(code);
    Serial.print(F(" signal=")); Serial.print(id);
    Serial.print(F(" detail=")); Serial.println(detail);
}

void setup() {
    Serial.begin(115200);
    pinMode(LED_PIN, OUTPUT);

    ss.setDiagnosticsCallback(onDiag);

    ss.connect(SIG_START, startMachine);
    ss.connect(SIG_STOP,  stopMachine);
    ss.connect(SIG_IDLE,  idleMachine);
    ss.connect(SIG_READ_TEMP, readTemp);
    ss.connect(SIG_READ_HUM,  readHum);
    ss.connect(SIG_SHOW_TEMP, showTemp);
    ss.connect(SIG_SHOW_HUM,  showHum);

    // idle may only fire after start has fired
    ss.addEventDependency(SIG_IDLE, SIG_START);
    // no rapid start/stop cycling
    ss.setThrottle(SIG_START, 1000);
    ss.setThrottle(SIG_STOP, 1000);
    // idle ping every second; sensors every 3 s / 3.5 s
    ss.schedule(SIG_IDLE, 1000, Arg(), true, 1000);
    ss.schedule(SIG_READ_TEMP, 2000, Arg(), true, 3000);
    ss.schedule(SIG_READ_HUM,  2500, Arg(), true, 3500);
    ss.setThrottle(SIG_READ_TEMP, 500);      // manual 't' presses can't spam the sensor

    Serial.println(F("SignalSlot ready. s/x/i/t/?"));
}

void loop() {
    ss.update();                             // scheduler + debounce + event dispatch

    if (Serial.available()) {
        switch (Serial.read()) {
            case 's': ss.emit(SIG_START);     break;
            case 'x': ss.emit(SIG_STOP);      break;
            case 'i': ss.emit(SIG_IDLE);      break;
            case 't': ss.emit(SIG_READ_TEMP); break;
            case '?': ss.printSystemState();  break;
            default: break;
        }
    }
}
