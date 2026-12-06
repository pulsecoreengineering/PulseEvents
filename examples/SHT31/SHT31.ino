/*
 * SHT31 - a sensor read in two steps, so nothing waits
 *
 * An SHT31 needs up to 15.5 ms to measure. Instead of waiting, one slot asks
 * it to measure and returns at once, and after() brings the second slot back
 * 20 ms later to collect the result. loop() keeps running in between. The
 * same split works for any device you have to wait for: start the job, use
 * after() for the waiting time, collect the result in a second slot.
 *
 * The sensor talks I2C, so the bits are moved by the chip's I2C hardware and
 * interrupts stay on, which a DHT22 cannot offer.
 *
 * Wiring: the SHT31's SDA and SCL to the board's SDA and SCL pins (A4 and A5
 * on an Uno, 21 and 22 on an ESP32), VCC to 3.3 V, GND to GND, ADDR to GND
 * (address 0x44). Open the Serial Monitor at 115200 baud.
 */
#include <PulseEvents.h>
#include <Wire.h>

enum Sig : SignalId { SIG_START_MEASURE, SIG_RESULT_READY, SIG_TEMP, SIG_HUMIDITY, SIG_COUNT };
static_assert(SIG_COUNT <= PE_MAX_SIGNALS, "more signals than this board allows");

const uint8_t SHT31_ADDR = 0x44;

PulseEvents events;

// Step 1: ask the sensor to measure. Takes well under 1 ms, then returns.
void startMeasure() {
  Wire.beginTransmission(SHT31_ADDR);
  Wire.write((uint8_t)0x24);           // single shot, high repeatability,
  Wire.write((uint8_t)0x00);           // no clock stretching
  Wire.endTransmission();
  events.after(20, SIG_RESULT_READY);      // the sensor needs up to 15.5 ms: come back in 20
}

// Step 2, 20 ms later: collect the result. loop() kept running meanwhile.
void readResult() {
  if (Wire.requestFrom(SHT31_ADDR, (uint8_t)6) != 6) return;   // no answer: try again next time
  uint16_t rawT = (uint16_t)(Wire.read() << 8); rawT |= (uint16_t)Wire.read(); Wire.read();   // skip CRC
  uint16_t rawH = (uint16_t)(Wire.read() << 8); rawH |= (uint16_t)Wire.read(); Wire.read();
  events.emit(SIG_TEMP, Arg::Float(-45.0f + 175.0f * rawT / 65535.0f));
  events.emit(SIG_HUMIDITY, Arg::Float(100.0f * rawH / 65535.0f));
}

void showTemp(Arg a)     { Serial.print("temperature: "); Serial.println(a.f); }
void showHumidity(Arg a) { Serial.print("humidity: ");    Serial.println(a.f); }

void setup() {
  Serial.begin(115200);
  Wire.begin();
  events.connect(SIG_START_MEASURE, startMeasure);
  events.connect(SIG_RESULT_READY, readResult);
  events.connect(SIG_TEMP, showTemp);
  events.connect(SIG_HUMIDITY, showHumidity);
  events.every(2000, SIG_START_MEASURE);
}

void loop() {
  events.update();
}
