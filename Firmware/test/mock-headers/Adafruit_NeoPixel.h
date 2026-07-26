#pragma once
#include <cstdint>

#define NEO_GRB 0x00
#define NEO_KHZ800 0x01

class Adafruit_NeoPixel {
public:
    uint16_t _numLEDs;
    uint32_t _pixels[256] = {};
    uint8_t _brightness = 255;
    Adafruit_NeoPixel(uint16_t n, uint8_t pin, int type) : _numLEDs(n) {}
    void begin() {}
    void show() {}
    void setBrightness(uint8_t b) { _brightness = b; }
    void setPixelColor(int i, uint32_t c) { if (i < 256) _pixels[i] = c; }
    uint32_t Color(uint8_t r, uint8_t g, uint8_t b) { return ((uint32_t)g << 16) | ((uint32_t)r << 8) | b; }
};
