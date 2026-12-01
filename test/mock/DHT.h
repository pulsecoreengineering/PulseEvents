// Stand-in for the Adafruit DHT library, for running the DHT22 example on the
// host. The test sets g_dhtTemp; NAN means the sensor did not answer.
#pragma once
#include <math.h>
#include <stdint.h>
#define DHT22 22
extern float g_dhtTemp;
class DHT {
public:
    DHT(uint8_t, uint8_t) {}
    void begin() {}
    float readTemperature() { return g_dhtTemp; }
    float readHumidity() { return isnan(g_dhtTemp) ? NAN : 45.0f; }
};
