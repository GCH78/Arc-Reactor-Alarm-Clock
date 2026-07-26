#pragma once
#include <cstdint>
#include <string>
#include <cstring>

enum wl_status_t { WL_CONNECTED = 3, WL_NO_SSID_AVAIL = 1, WL_DISCONNECTED = 6 };
enum wifi_mode_t { WIFI_AP_STA = 4 };

class IPAddress {
public:
    uint8_t _bytes[4] = {192, 168, 4, 1};
    IPAddress() = default;
    IPAddress(uint8_t a, uint8_t b, uint8_t c, uint8_t d) { _bytes[0]=a; _bytes[1]=b; _bytes[2]=c; _bytes[3]=d; }
    std::string toString() const { return "192.168.4.1"; }
};

class WiFiClient {
public:
    bool _connected = false;
    std::string _buffer;
    bool connected() const { return _connected; }
    void connect(const char*, uint16_t) { _connected = true; }
    void stop() { _connected = false; }
    size_t write(const char* data, size_t len) { return len; }
    size_t write(uint8_t) { return 1; }
    int available() { return (int)_buffer.length(); }
    int read() { if (!_buffer.empty()) { int c = (unsigned char)_buffer[0]; _buffer.erase(0, 1); return c; } return -1; }
    void flush() {}
};

class WiFiServer {
public:
    uint16_t _port;
    bool _started = false;
    WiFiClient _client;
    WiFiServer(uint16_t port) : _port(port) {}
    void begin() { _started = true; }
    WiFiClient available() { return _client; }
};

class WiFiClass {
public:
    wl_status_t _status = WL_DISCONNECTED;
    void mode(wifi_mode_t) {}
    void begin(const char* ssid, const char* pass) { _status = WL_CONNECTED; }
    wl_status_t status() const { return _status; }
    static void softAP(const char*, const char*) {}
    static IPAddress localIP() { return IPAddress(192,168,1,10); }
    static IPAddress softAPIP() { return IPAddress(192,168,4,1); }
};

extern WiFiClass WiFi;
