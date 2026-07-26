#pragma once
#include <cstdint>

#define TFT_BLACK   0x0000
#define TFT_WHITE   0xFFFF
#define TFT_RED     0xF800
#define TFT_GREEN   0x07E0
#define TFT_BLUE    0x001F
#define TFT_YELLOW  0xFFE0

class TFT_eSPI {
public:
    uint16_t _bgColor = TFT_BLACK;
    int _textSize = 2;
    std::string _lastText;
    void init() {}
    void setRotation(int) {}
    void fillScreen(uint16_t color) { _bgColor = color; }
    void setTextColor(uint16_t) {}
    void setTextSize(int s) { _textSize = s; }
    void setCursor(int, int) {}
    void print(const char* s) { _lastText = s; }
    void print(const String& s) { _lastText = s.c_str(); }
};
