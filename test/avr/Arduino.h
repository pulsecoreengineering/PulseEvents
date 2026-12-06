#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <avr/io.h>
#include <avr/interrupt.h>
#include <avr/pgmspace.h>
#include "Print.h"
uint32_t millis(); uint32_t micros();
#define F(s) (reinterpret_cast<const __FlashStringHelper*>(PSTR(s)))
inline void noInterrupts() { cli(); }
inline void interrupts() { sei(); }
class Stream : public Print {
public: virtual int available() = 0; virtual int read() = 0; virtual int peek() = 0;
};
class HardwareSerial : public Stream {
public: void begin(unsigned long); int available() override; int read() override; int peek() override;
        operator bool() const { return true; }
};
extern HardwareSerial Serial;
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#define FALLING 2
#define CHANGE 1
#define INPUT 0
#define LED_BUILTIN 13
void pinMode(uint8_t, uint8_t); void digitalWrite(uint8_t, uint8_t);
void attachInterrupt(uint8_t, void (*)(), int); void detachInterrupt(uint8_t);
int digitalRead(uint8_t); int analogRead(uint8_t); void analogWrite(uint8_t, int); void delay(unsigned long); void yield(void);
void delayMicroseconds(unsigned int);
#define digitalPinToInterrupt(p) (p)
long random(long, long);
