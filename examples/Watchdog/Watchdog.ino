/*
 * Watchdog - notice when something does not happen in time
 *
 * Two watchdogs, from the Serial Monitor (115200 baud). Type a letter and
 * press Enter:
 *   o  open the valve. Its limit switch must report within 2 seconds, or a
 *      fault is reported.
 *   l  the limit switch reports "valve is open" (type it within 2 s of o)
 *   k  stop the sensor. It normally sends data every second; the second
 *      watchdog reports a fault when nothing arrives for 3 seconds.
 *   s  start the sensor again
 * No wiring needed.
 *
 * The signals here are an enum class, which works without any casts.
 */
#include <PulseEvents.h>

enum class Sig : SignalId { ValveOpen, ValveIsOpen, SensorData, Fault, Count };
static_assert((int)Sig::Count <= PE_MAX_SIGNALS, "more signals than this board allows: raise PE_MAX_SIGNALS (see Settings in the README)");

PulseEvents events;
SchedHandle sensor = PE_INVALID_HANDLE;

// The fault carries the signal that never came, so one slot handles both watchdogs.
void onFault(Arg a) {
  Serial.print(F("FAULT: no "));
  switch (static_cast<Sig>(a.u)) {
    case Sig::ValveIsOpen: Serial.println(F("limit switch report within 2 s")); break;
    case Sig::SensorData:  Serial.println(F("sensor data for 3 s")); break;
    default:               Serial.println(F("event in time")); break;
  }
}

void onValveOpen()   { Serial.println(F("Valve opening...")); }
void onValveIsOpen() { Serial.println(F("Limit switch: the valve is open.")); }

void startSensor() {
  events.cancel(sensor);                                              // never run two at once
  sensor = events.schedule(Sig::SensorData, 1000, Arg(), true, 1000);  // data every second
  Serial.println(F("Sensor on."));
}

void setup() {
  Serial.begin(115200);
  events.connect(Sig::Fault, onFault);
  events.connect(Sig::ValveOpen, onValveOpen);
  events.connect(Sig::ValveIsOpen, onValveIsOpen);

  // After ValveOpen, ValveIsOpen must follow within 2 s, or Fault is emitted.
  events.addWatchdog(Sig::ValveOpen, Sig::ValveIsOpen, 2000, Sig::Fault);
  // Heartbeat: SensorData must keep coming at least every 3 s.
  events.addWatchdog(Sig::SensorData, Sig::SensorData, 3000, Sig::Fault);
  events.armWatchdog(Sig::SensorData);          // also expect the first reading after start-up

  startSensor();
  Serial.println(F("Type o, l, k or s"));
}

void loop() {
  if (Serial.available()) {
    switch (Serial.read()) {
      case 'o': events.emit(Sig::ValveOpen); break;
      case 'l': events.emit(Sig::ValveIsOpen); break;
      case 'k': events.cancel(sensor); Serial.println(F("Sensor off.")); break;
      case 's': startSensor(); break;
      default: break;
    }
  }
  events.update();
}
