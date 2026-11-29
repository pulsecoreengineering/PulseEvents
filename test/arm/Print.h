// Compile-only stub so the library/examples can be checked with plain avr-gcc (no Arduino core needed)
#pragma once
#include <stddef.h>
#include <stdint.h>
class __FlashStringHelper;
class Print {
public:
    size_t print(const char*); size_t print(const __FlashStringHelper*); size_t print(char);
    size_t print(int); size_t print(unsigned int); size_t print(long); size_t print(unsigned long);
    size_t print(double, int = 2);
    size_t println(); size_t println(const char*); size_t println(const __FlashStringHelper*); size_t println(char);
    size_t println(int); size_t println(unsigned int); size_t println(long); size_t println(unsigned long);
    size_t println(double, int = 2);
};
