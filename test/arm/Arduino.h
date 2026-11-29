#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "Print.h"
uint32_t millis(); uint32_t micros();
#define F(s) (reinterpret_cast<const __FlashStringHelper*>(s))
inline void noInterrupts() {}
inline void interrupts() {}
class HardwareSerial : public Print {};
extern HardwareSerial Serial;
