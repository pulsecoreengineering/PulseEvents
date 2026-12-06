#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "Print.h"
uint32_t millis(); uint32_t micros();
#define F(s) (reinterpret_cast<const __FlashStringHelper*>(s))
inline void noInterrupts() {}
inline void interrupts() {}
#define HIGH 1
#define LOW 0
#define INPUT 0
#define INPUT_PULLUP 2
#define OUTPUT 1
int digitalRead(uint8_t); int analogRead(uint8_t); void pinMode(uint8_t, uint8_t);
void digitalWrite(uint8_t, uint8_t); void delayMicroseconds(unsigned int);
class Stream : public Print {
public: virtual int available() = 0; virtual int read() = 0; virtual int peek() = 0;
};
class HardwareSerial : public Stream {};
extern HardwareSerial Serial;
