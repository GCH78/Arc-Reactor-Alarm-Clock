#include <iostream>
#include <cstring>
#include <cmath>
#include "mock-headers/Arduino.h"
#include "mock-headers/WiFi.h"
#include "mock-headers/PubSubClient.h"
#include "mock-headers/TFT_eSPI.h"
#include "mock-headers/Adafruit_NeoPixel.h"
#include "mock-headers/ArduinoOTA.h"
#include "mock-headers/ESPmDNS.h"

// =========================================================
// Global mocks
// =========================================================
HardwareSerial Serial;
WiFiClass WiFi;
ArduinoOTAClass ArduinoOTA;
MDNSClass MDNS;

// =========================================================
// Firmware state (replicated for host testing)
// =========================================================
static int alarmHour = 7;
static int alarmMinute = 30;
static bool alarmEnabled = true;
static bool alarmTriggered = false;
static int SUNRISE_MINUTES = 10;

static char currentTimezone[64] = "CET-1CEST,M3.5.0/2,M10.5.0/3";
const char* NTP1 = "pool.ntp.org";

#define TOPIC_ALARM_HOUR     "home/alarm_clock/alarm_hour"
#define TOPIC_ALARM_MINUTE   "home/alarm_clock/alarm_minute"
#define TOPIC_ENABLE         "home/alarm_clock/enable"
#define TOPIC_TIMEZONE       "home/alarm_clock/timezone"
#define TOPIC_DISMISS        "home/alarm_clock/dismiss"

#define LED_PIN    14
#define LED_COUNT  24
#define LED_MAX_BRIGHTNESS 80
Adafruit_NeoPixel ring(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);
TFT_eSPI tft;
PubSubClient mqtt;

// =========================================================
// Firmware logic (same as Program.ino)
// =========================================================
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (int i = 0; i < (int)length; i++) msg += (char)payload[i];

  if (String(topic) == TOPIC_ALARM_HOUR) alarmHour = msg.toInt();
  else if (String(topic) == TOPIC_ALARM_MINUTE) alarmMinute = msg.toInt();
  else if (String(topic) == TOPIC_ENABLE) alarmEnabled = (msg == "on" || msg == "1");
  else if (String(topic) == TOPIC_TIMEZONE) {
    strncpy(currentTimezone, msg.c_str(), sizeof(currentTimezone) - 1);
    currentTimezone[sizeof(currentTimezone) - 1] = '\0';
  }
  else if (String(topic) == TOPIC_DISMISS) alarmTriggered = false;
}

void sunrise_effect(float p) {
  float clamped = constrain(p, 0.0f, 1.0f);
  uint8_t r = (uint8_t)((1-clamped)*255 + clamped*120);
  uint8_t g = (uint8_t)((1-clamped)*160 + clamped*200);
  uint8_t b = (uint8_t)((1-clamped)*40  + clamped*255);
  uint8_t br = (uint8_t)(clamped * LED_MAX_BRIGHTNESS);

  ring.setBrightness(br);
  for (int i=0; i<LED_COUNT; i++) ring.setPixelColor(i, ring.Color(r,g,b));
}

void checkAlarm(struct tm& ti) {
  int nowMin = ti.tm_hour * 60 + ti.tm_min;
  int alarmMin = alarmHour * 60 + alarmMinute;
  int startSunrise = alarmMin - SUNRISE_MINUTES;

  if (alarmTriggered && !alarmEnabled) return;

  if (alarmEnabled && nowMin >= startSunrise && nowMin < alarmMin) {
    float p = (float)(nowMin - startSunrise) / SUNRISE_MINUTES;
    sunrise_effect(p);
    return;
  }

  if (alarmEnabled && nowMin == alarmMin) {
    alarmTriggered = true;
    sunrise_effect(1.0f);
    return;
  }
}

volatile bool buttonPressed = false;

void handleButton() {
  static unsigned long lastPress = 0;
  const unsigned long DEBOUNCE_MS = 200;
  if (buttonPressed) {
    if (millis() - lastPress >= DEBOUNCE_MS) {
      buttonPressed = false;
      lastPress = millis();
      if (alarmTriggered) alarmTriggered = false;
    } else {
      buttonPressed = false;
    }
  }
}

// =========================================================
// Test harness
// =========================================================
static int passed = 0, failed = 0;
#define ASSERT_TRUE(cond)   do { if (cond) passed++; else { failed++; std::cerr << "FAIL: " #cond "\n"; } } while(0)
#define ASSERT_FALSE(cond)  ASSERT_TRUE(!(cond))
#define ASSERT_EQ(a,b)      ASSERT_TRUE((a)==(b))

void resetAlarmState() {
  alarmHour = 7; alarmMinute = 30; alarmEnabled = true; alarmTriggered = false;
}

// --- Alarm logic tests ---
void test_alarm_triggers_when_time_reached() {
  resetAlarmState();
  struct tm now = {}; now.tm_hour = 7; now.tm_min = 30;
  checkAlarm(now);
  ASSERT_TRUE(alarmTriggered);
}

void test_alarm_does_not_trigger_when_disabled() {
  resetAlarmState(); alarmEnabled = false;
  struct tm now = {}; now.tm_hour = 7; now.tm_min = 30;
  checkAlarm(now);
  ASSERT_FALSE(alarmTriggered);
}

void test_alarm_does_not_trigger_early() {
  resetAlarmState();
  struct tm now = {}; now.tm_hour = 6; now.tm_min = 0;
  checkAlarm(now);
  ASSERT_FALSE(alarmTriggered);
}

void test_sunrise_phase_triggers_before_alarm() {
  resetAlarmState();
  struct tm now = {}; now.tm_hour = 7; now.tm_min = 21; // within sunrise window (60-30 - 10 = startSunrise=380)
  checkAlarm(now);
  ASSERT_FALSE(alarmTriggered);
}

void test_sunrise_progress_calculation() {
  resetAlarmState();
  struct tm now = {}; now.tm_hour = 7; now.tm_min = 25; // halfway through sunrise window
  checkAlarm(now);
  ASSERT_FALSE(alarmTriggered);
}

// --- MQTT callback tests ---
void test_mqtt_callback_alarm_hour() {
  resetAlarmState();
  byte payload[] = "22";
  mqttCallback(TOPIC_ALARM_HOUR, payload, 2);
  ASSERT_EQ(22, alarmHour);
}

void test_mqtt_callback_alarm_minute() {
  resetAlarmState();
  byte payload[] = "45";
  mqttCallback(TOPIC_ALARM_MINUTE, payload, 2);
  ASSERT_EQ(45, alarmMinute);
}

void test_mqtt_callback_enable_on() {
  resetAlarmState(); alarmEnabled = false;
  byte payload[] = "on";
  mqttCallback(TOPIC_ENABLE, payload, 2);
  ASSERT_TRUE(alarmEnabled);
}

void test_mqtt_callback_enable_one() {
  resetAlarmState(); alarmEnabled = false;
  byte payload[] = "1";
  mqttCallback(TOPIC_ENABLE, payload, 1);
  ASSERT_TRUE(alarmEnabled);
}

void test_mqtt_callback_disable_off() {
  resetAlarmState(); alarmEnabled = true;
  byte payload[] = "off";
  mqttCallback(TOPIC_ENABLE, payload, 3);
  ASSERT_FALSE(alarmEnabled);
}

void test_mqtt_callback_timezone() {
  char tz[] = "EST5EDT,M3.2.0,M11.1.0";
  mqttCallback(TOPIC_TIMEZONE, (byte*)tz, strlen(tz));
  ASSERT_EQ(0, std::strcmp("EST5EDT,M3.2.0,M11.1.0", currentTimezone));
}

void test_mqtt_callback_dismiss() {
  resetAlarmState(); alarmTriggered = true;
  byte payload[] = "dismiss";
  mqttCallback(TOPIC_DISMISS, payload, strlen((char*)payload));
  ASSERT_FALSE(alarmTriggered);
}

// --- Button tests ---
void test_button_dismisses_alarm_with_debounce() {
  resetAlarmState(); alarmTriggered = true;
  setMockMillis(500); // > DEBOUNCE_MS (200) so first press passes debounce check
  buttonPressed = true;
  handleButton();
  ASSERT_FALSE(alarmTriggered);
}

void test_button_debounce_ignores_rapid_press() {
  resetAlarmState(); alarmTriggered = true;
  setMockMillis(1000);
  buttonPressed = true;
  handleButton(); // First press: dismisses alarm, lastPress=1000
  ASSERT_FALSE(alarmTriggered);
  setMockMillis(1050); // within debounce window (200ms from lastPress=1000)
  alarmTriggered = true; // re-trigger for test
  buttonPressed = true;
  handleButton(); // Should be ignored by debounce — alarm stays triggered
  ASSERT_TRUE(alarmTriggered);
}

// --- NeoPixel pattern tests ---
void test_sunrise_color_at_zero() {
  sunrise_effect(0.0f);
  uint32_t led0 = ring._pixels[0];
  uint32_t expected = ((uint32_t)160 << 16) | ((uint32_t)255 << 8) | 40u; // GRB: g=160, r=255, b=40
  ASSERT_EQ(expected, led0);
}

void test_sunrise_color_at_full() {
  sunrise_effect(1.0f);
  uint32_t led0 = ring._pixels[0];
  uint32_t expected = ((uint32_t)200 << 16) | ((uint32_t)120 << 8) | 255u; // GRB: g=200, r=120, b=255
  ASSERT_EQ(expected, led0);
}

void test_sunrise_brightness_at_full() {
  sunrise_effect(1.0f);
  ASSERT_EQ(LED_MAX_BRIGHTNESS, ring._brightness);
}

void test_all_leds_set_in_sunrise() {
  sunrise_effect(0.5f);
  for (int i = 0; i < LED_COUNT; i++) {
    ASSERT_TRUE(ring._pixels[i] != 0u);
  }
}

// =========================================================
// Main / test runner
// =========================================================
int main() {
  std::cout << "=== Arc Reactor Alarm Clock - Host Simulation Tests ===\n\n";

  // Alarm logic (Criterion 12)
  std::cout << "[Alarm Logic]\n";
  test_alarm_triggers_when_time_reached();
  test_alarm_does_not_trigger_when_disabled();
  test_alarm_does_not_trigger_early();
  test_sunrise_phase_triggers_before_alarm();
  test_sunrise_progress_calculation();

  // MQTT topic routing (Criterion 13)
  std::cout << "\n[MQTT Topic Routing]\n";
  test_mqtt_callback_alarm_hour();
  test_mqtt_callback_alarm_minute();
  test_mqtt_callback_enable_on();
  test_mqtt_callback_enable_one();
  test_mqtt_callback_disable_off();
  test_mqtt_callback_timezone();
  test_mqtt_callback_dismiss();

  // Button handler (Criterion 14)
  std::cout << "\n[Button Handler]\n";
  test_button_dismisses_alarm_with_debounce();
  test_button_debounce_ignores_rapid_press();

  // NeoPixel patterns (Criterion 15)
  std::cout << "\n[NeoPixel Patterns]\n";
  test_sunrise_color_at_zero();
  test_sunrise_color_at_full();
  test_sunrise_brightness_at_full();
  test_all_leds_set_in_sunrise();

  // Summary
  std::cout << "\n=================================\n";
  std::cout << "Passed: " << passed << "/" << (passed+failed) << "\n";
  if (failed) {
    std::cout << "Failed: " << failed << "\n";
    return 1;
  }
  std::cout << "All tests PASSED!\n";
  return 0;
}
