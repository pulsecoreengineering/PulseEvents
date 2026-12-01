// Minimal Print mock for host-side tests (captures output in a std::string)
#pragma once
#include <string>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

class __FlashStringHelper;

class Print {
public:
    std::string buf;
    virtual ~Print() {}
    size_t print(const char* s)                   { buf += s; return 0; }
    size_t print(const __FlashStringHelper* s)    { buf += reinterpret_cast<const char*>(s); return 0; }
    size_t print(char c)                          { buf += c; return 1; }
    size_t print(int v)                           { buf += std::to_string(v); return 0; }
    size_t print(unsigned int v)                  { buf += std::to_string(v); return 0; }
    size_t print(long v)                          { buf += std::to_string(v); return 0; }
    size_t print(unsigned long v)                 { buf += std::to_string(v); return 0; }
    size_t print(double v, int digits = 2)        { char b[40]; snprintf(b, sizeof b, "%.*f", digits, v); buf += b; return 0; }
    size_t println()                              { buf += '\n'; return 0; }
    template <class T> size_t println(T v)        { print(v); buf += '\n'; return 0; }
};
