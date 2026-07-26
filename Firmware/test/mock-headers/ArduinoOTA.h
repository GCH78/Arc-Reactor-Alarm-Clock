#pragma once
#include <functional>

class ArduinoOTAClass {
public:
    void setHostname(const char*) {}
    void begin() {}
    void handle() {}
    void onStart(std::function<void()> f) {}
    void onEnd(std::function<void()> f) {}
    void onError(std::function<void(int)> f) {}
};

extern ArduinoOTAClass ArduinoOTA;
