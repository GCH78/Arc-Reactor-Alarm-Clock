#pragma once
#include <cstdint>
#include <string>
using byte = uint8_t;

typedef void (*mqtt_callback_fn)(char*, byte*, unsigned int);

class PubSubClient {
public:
    bool _connected = false;
    std::string _lastPublishedTopic;
    std::string _lastPayload;
    mqtt_callback_fn _callback = nullptr;

    PubSubClient() {}
    void setServer(const char*, uint16_t) {}
    void setCallback(mqtt_callback_fn cb) { _callback = cb; }
    bool connect(const char*) { _connected = true; return true; }
    bool connected() const { return _connected; }
    void subscribe(const char* topic) {}
    void publish(const char* topic, const char* payload, bool retain=false) {
        _lastPublishedTopic = topic; _lastPayload = payload;
    }
    void loop() {}
};
