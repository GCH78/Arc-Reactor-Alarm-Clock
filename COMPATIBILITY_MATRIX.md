# Component Compatibility Matrix

## ESP32 Development Boards

| Board | WiFi | OTA | Notes |
|-------|------|-----|-------|
| ESP32 DevKit V1 | ✅ | ✅ | Default target, used in development |
| ESP32-WROOM-32 | ✅ | ✅ | Module variant, compatible |
| ESP32-S2 | ❌ | N/A | No BLE, different pin mapping |
| ESP32-C3 | ✅ | ✅ | RISC-V core, verify library support |
| ESP32-S3 | ✅ | ✅ | PSRAM available for larger displays |

## TFT Displays (SPI Interface)

| Display | Controller | Resolution | Library | Notes |
|---------|-----------|------------|---------|-------|
| 2.4" SPI TFT | ILI9341 | 320×240 | TFT_eSPI | **Default**, tested and working |
| 2.8" SPI TFT | ILI9341 | 320×240 | TFT_eSPI | Pin-compatible, same driver |
| 3.5" SPI TFT | ILI9481 | 480×320 | TFT_eSPI | Requires User_Setup.h change |
| 2.4" SPI TFT | ST7789 | 320×240 | TFT_eSPI | No chip select on some modules |
| 1.3" SPI OLED | SSD1306 | 128×64 | Adafruit_SSD1306 | Requires code changes, not drop-in |

## NeoPixel / WS2812 LED Rings

| Variant | LEDs | Library | Notes |
|---------|------|---------|-------|
| WS2812B Ring (40mm) | 12-60 | Adafruit_NeoPixel | **Default**, tested with 24 LED ring |
| SK6812 RGBW Ring | 12-60 | Adafruit_NeoPixel | Add `NEO_GRBW` instead of `NEO_GRB` |
| WS2813 (fail-safe) | 12-60 | Adafruit_NeoPixel | Drop-in replacement, better reliability |

## Required Libraries

| Library | Version | Install Command |
|---------|---------|-----------------|
| TFT_eSPI | ≥2.4.25 | Library Manager → `TFT_eSPI` |
| Adafruit_NeoPixel | ≥1.10.7 | Library Manager → `Adafruit NeoPixel` |
| PubSubClient | ≥2.8 | Library Manager → `PubSubClient` |

## TFT_eSPI Configuration

Edit `User_Setup.h` in the TFT_eSPI library folder:

```cpp
#define ILI9341_DRIVER  // Set driver to ILI9341

#define TFT_MOSI 23     // SPI data pin (GPIO 23)
#define TFT_SCLK 18     // SPI clock pin (GPIO 18)
#define TFT_CS    5     // Chip select pin (GPIO 5)
#define TFT_DC    16    // Data/command pin (GPIO 16)
#define TFT_RST   4     // Reset pin (GPIO 4)
#define TFT_MISO 19     // SPI MISO pin (GPIO 19)

#define LOAD_GLCD       // Font 1 (required)
#define SPI_FREQUENCY  27000000
```

See `Firmware/User_Setup.h` for the project-specific setup file. Copy it to your TFT_eSPI library directory.

## MQTT Broker Requirements

| Feature | Minimum Version | Notes |
|---------|----------------|-------|
| Mosquitto | ≥2.0 | Recommended, supports WebSockets |
| EMQX | ≥4.0 | Good for larger deployments |
| Home Assistant (built-in) | Any | Default option, no extra setup needed |

## Power Supply

| Source | Voltage | Current | Notes |
|--------|---------|---------|-------|
| USB 5V | 5V | ≥1A | **Recommended** for development |
| 5V/2A wall adapter | 5V | 2A | For production use |
| 3.3V direct | 3.3V | ≥800mA | Only if NeoPixel ring is level-shifted |
