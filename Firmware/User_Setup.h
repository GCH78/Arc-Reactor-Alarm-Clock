// User_Setup.h — TFT_eSPI configuration for Arc Reactor Alarm Clock
// Copy this file to your TFT_eSPI library directory:
//   ~/.arduino15/packages/esp32/hardware/esp32/<version>/libraries/TFT_eSPI/User_Setup.h
// Or place in project and set build flag: -I<path>/Firmware

#ifndef USER_SETUP_LOADED
#define USER_SETUP_LOADED

// ------------------
// Display Driver
// ------------------
#define ILI9341_DRIVER

// ------------------
// SPI Pin Mapping (ESP32 DevKit V1)
// ------------------
#define TFT_MOSI  23   // GPIO 23 → SDI / MOSI
#define TFT_SCLK  18   // GPIO 18 → SCK / Clock
#define TFT_CS     5   // GPIO  5 → CS  (Chip Select)
#define TFT_DC    16   // GPIO 16 → DC  (Data/Command, also known as RS/A0)
#define TFT_RST    4   // GPIO  4 → RST (Reset)
#define TFT_MISO  19   // GPIO 19 → SDO / MISO

// ------------------
// Optional: Touch SPI (XPT2046, if used)
// ------------------
// #define TOUCH_CS  15   // Chip select for XPT2046 touch controller
// #define TFT_BL     2   // Backlight control pin (PWM capable)

// ------------------
// Font Selection
// ------------------
#define LOAD_GLCD       // Font 1 — Adafruit GLCD font (always needed)
#define LOAD_FONT2      // Font 2 — Small font (~7×10 pixels)
#define LOAD_FONT4      // Font 4 — Medium font (~13×20 pixels)
#define LOAD_FONT6      // Font 6 — Large font with numbers only
#define LOAD_FONT7      // Font 7 — 7-segment display style
#define LOAD_FONT8      // Font 8 — Large font (~24×32 pixels)

// ------------------
// SPI Speed
// ------------------
#define SPI_FREQUENCY   27000000  // 27MHz (max reliably tested with ILI9341)
//#define SPI_FREQUENCY   40000000  // 40MHz (may work, reduce if artifacts appear)

// ------------------
// Display Orientation
// ------------------
#define TFT_INVERSION_ON  // Enable display inversion for correct colors

#endif // USER_SETUP_LOADED
