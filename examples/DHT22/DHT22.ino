/*
 * DHT22 - a slow, blocking sensor read, done the PulseEvents way
 *
 * Reading a DHT22 takes about 5 ms, and the Adafruit library switches
 * interrupts off for most of it. So the sensor is read in one slot only, on a
 * timer every 2.5 s (it needs 2 s between reads), and that slot sends the
 * results as events. Everything else connects to SIG_TEMP and SIG_HUMIDITY
 * and never waits for the sensor. A failed read becomes SIG_DHT_ERROR, and a
 * watchdog reports a sensor that has not given a good reading for 10 s.
 *
 * On a machine whose motors run from timer interrupts, interrupts must not be
 * off in the middle of a move: set machineBusy while it moves, and the
 * condition on SIG_READ_DHT skips those reads. An I2C sensor avoids the
 * problem altogether (see the SHT31 example).
 *
 * Needs the "DHT sensor library" by Adafruit (Library Manager; it also
 * installs "Adafruit Unified Sensor"). Wiring: the DHT22's data pin to pin 4,
 * with a 10k resistor from data to VCC (modules usually have it), VCC to
 * 3.3 V or 5 V, GND to GND. Open the Serial Monitor at 115200 baud.
 */
#include <PulseEvents.h>
#include <DHT.h>                       // "DHT sensor library" by Adafruit

enum Sig : SignalId { SIG_READ_DHT, SIG_TEMP, SIG_HUMIDITY, SIG_DHT_ERROR, SIG_SENSOR_FAULT, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t DHT_PIN = 4;

PulseEvents events;
DHT dht(DHT_PIN, DHT22);
bool machineBusy = false;              // set this while the machine is moving

// The only slot that touches the sensor. It blocks for about 5 ms, once
// every 2.5 s, and turns the result into events.
void readDht() {
  float t = dht.readTemperature();
  float h = dht.readHumidity();        // no second read: the library returns the same sample
  if (isnan(t) || isnan(h)) {
    events.emit(SIG_DHT_ERROR);
    return;
  }
  events.emit(SIG_TEMP, Arg::Float(t));
  events.emit(SIG_HUMIDITY, Arg::Float(h));
}

// Everything else reacts to the values and never waits for the sensor.
void showTemp(Arg a)     { Serial.print("temperature: "); Serial.println(a.f); }
void showHumidity(Arg a) { Serial.print("humidity: ");    Serial.println(a.f); }
void readFailed()        { Serial.println("DHT22: no answer this time"); }
void sensorDead(Arg)     { Serial.println("DHT22: no reading for 10 s, check the wiring"); }

bool okToRead() { return !machineBusy; }   // never block while the machine moves

void setup() {
  Serial.begin(115200);
  dht.begin();
  events.connect(SIG_READ_DHT, readDht);
  events.connect(SIG_TEMP, showTemp);
  events.connect(SIG_HUMIDITY, showHumidity);
  events.connect(SIG_DHT_ERROR, readFailed);
  events.connect(SIG_SENSOR_FAULT, sensorDead);

  events.every(2500, SIG_READ_DHT);                        // the DHT22 needs 2 s between reads
  events.setCondition(SIG_READ_DHT, okToRead);             // skip a read while the machine is busy
  events.addWatchdog(SIG_TEMP, SIG_TEMP, 10000, SIG_SENSOR_FAULT);   // a good reading at least every 10 s
  events.armWatchdog(SIG_TEMP);                            // count from now, so a sensor dead at boot is caught too
}

void loop() {
  events.update();
}
