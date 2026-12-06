// Stand-in for the I2C library, for running the SHT31 example on the host.
// requestFrom() answers with a fixed SHT31 reading: 25.00 C and 50.00 %, and
// at 0x20 like a PCF8574 port expander, with the byte in `expanderBits`.
#pragma once
#include <stdint.h>
#include <stddef.h>
class TwoWire {
    uint8_t data_[6] = { 0x66, 0x66, 0, 0x80, 0x00, 0 };
    uint8_t next_ = 6;
    bool expander_ = false;                       // the next read() is the expander's byte
public:
    uint8_t expanderBits = 0xFF;                  // the PCF8574's eight inputs, all high
    void begin() {}
    void setClock(uint32_t) {}
    void beginTransmission(uint8_t) {}
    size_t write(uint8_t) { return 1; }
    uint8_t endTransmission() { return 0; }
    uint8_t requestFrom(uint8_t addr, uint8_t n) {
        if (addr == 0x20) { expander_ = true; return 1; }
        next_ = 0; return n;
    }
    int read() {
        if (expander_) { expander_ = false; return expanderBits; }
        return next_ < 6 ? data_[next_++] : -1;
    }
};
extern TwoWire Wire;
