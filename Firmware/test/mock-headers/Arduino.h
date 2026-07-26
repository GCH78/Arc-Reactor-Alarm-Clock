#pragma once
#include <cstdint>
#include <cstring>
#include <cmath>
#include <string>

using byte = uint8_t;

#ifndef IRAM_ATTR
#define IRAM_ATTR
#endif

static unsigned long mockMillis = 0;
inline unsigned long millis() { return mockMillis; }
inline void setMockMillis(unsigned long v) { mockMillis = v; }

class HardwareSerial {
public:
    void begin(uint32_t) {}
    void print(const char* s) {}
    void println(const char* s) {}
    template<typename... Args>
    void printf(const char* fmt, Args... args) {}
};

extern HardwareSerial Serial;

class String {
public:
    std::string _s;
    String() : _s("") {}
    String(const char* c) : _s(c ? c : "") {}
    String(char c) : _s(1, c) {}
    const char* c_str() const { return _s.c_str(); }
    int length() const { return (int)_s.length(); }
    operator std::string() const { return _s; }
    String& operator+=(char c) { _s += c; return *this; }
    String& operator+=(const String& o) { _s += o._s; return *this; }
    bool operator==(const char* c) const { return _s == c; }
    int toInt() const { return atoi(_s.c_str()); }
    std::string substring(int start, int end) const { return _s.substr(start, end - start); }
};

inline void pinMode(uint8_t, uint8_t) {}
inline void attachInterrupt(uint8_t, void (*)(), int) {}
inline uint8_t digitalPinToInterrupt(uint8_t pin) { return pin; }
inline bool constrain(float v, float lo, float hi) { return fmaxf(lo, fminf(v, hi)); }

struct ESPNamespace { static void restart() {} };
static ESPNamespace espInstance;
#define ESP espInstance
