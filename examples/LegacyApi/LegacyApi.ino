/*
 * LegacyApi - the v3 string-name API running on the v4 core
 *
 * This is your original sketch's flow with the three v3 problems fixed:
 *   - addEventDependency() no longer takes a bogus "ready" string argument
 *   - no licence key / LicenseAuth
 *   - signal names are plain literals, no PROGMEM juggling (see SignalSlotCompat.h
 *     for SS_LEGACY_NAMES_IN_FLASH if you want names in flash on AVR)
 *
 * New code should use SignalSlot with an enum (see the Basic example): it is
 * smaller and faster. This exists so old code keeps working while you migrate.
 */
#include <SignalSlotCompat.h>

AdvancedSignalSlot ss;

void startMachine() { Serial.println(F("  ** Machine STARTED")); }
void idleMachine()  { Serial.println(F("  ** Machine IDLE")); }
void stopMachine()  { Serial.println(F("  ** Machine STOPPED")); digitalWrite(LED_BUILTIN, LOW); }

void readTemp() {
    char buf[8];
    dtostrf(random(100, 350) / 10.0, 4, 1, buf);
    SS.emitWithParameters("display", buf);   // buf only needs to live for this synchronous call
}
void displayTemp(const char* v) { Serial.print(F("    Temperature: ")); Serial.print(v); Serial.println(F(" C")); }

void setup() {
    Serial.begin(115200);
    pinMode(LED_BUILTIN, OUTPUT);
    SignalSlotManager::initialize(&ss);

    SS.connect("start", startMachine);
    SS.connect("stop", stopMachine);
    SS.connect("idle", idleMachine);
    SS.connect("read-temp", readTemp);
    SS.connectParameterized("display", displayTemp);

    SS.addEventDependency("idle", "start");
    SS.setSignalConstraints("stop", 1000);
    SS.setSignalConstraints("start", 1000);
    SS.scheduleEmission("idle", 1000, true, 1000);
    SS.scheduleEmission("read-temp", 2000, true, 3000);
}

void loop() {
    SS.processScheduledEmissions();          // = update()
    if (Serial.available()) {
        switch (Serial.read()) {
            case 's': SS.emit("start");     break;
            case 'x': SS.emit("stop");      break;
            case 't': SS.emit("read-temp"); break;
            default: break;
        }
    }
}
