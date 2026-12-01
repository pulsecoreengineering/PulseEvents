// Stand-in for the I2C library, for running the SHT31 example on the host.
// requestFrom() answers with a fixed SHT31 reading: 25.00 C and 50.00 %.
#pragma once
#include <stdint.h>
#include <stddef.h>
class TwoWire {
    uint8_t data_[6] = { 0x66, 0x66, 0, 0x80, 0x00, 0 };
    uint8_t next_ = 6;
public:
    void begin() {}
    void beginTransmission(uint8_t) {}
    size_t write(uint8_t) { return 1; }
    uint8_t endTransmission() { return 0; }
    uint8_t requestFrom(uint8_t, uint8_t n) { next_ = 0; return n; }
    int read() { return next_ < 6 ? data_[next_++] : -1; }
};
extern TwoWire Wire;
