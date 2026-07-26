/******************************************************
 * Arc Reactor Smart Alarm Clock – ESP32 + ILI9341 + NeoPixel
 * MQTT + Home Assistant Integration
 ******************************************************/

#include <WiFi.h>
#include <PubSubClient.h>
#include <time.h>
#include <TFT_eSPI.h>
#include <Adafruit_NeoPixel.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <math.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846f
#endif

// -------- WIFI --------
const char* DEFAULT_WIFI_SSID = "YOUR_WIFI_SSID";
const char* DEFAULT_WIFI_PASS = "YOUR_WIFI_PASSWORD";
char wifiSsid[32] = "";
char wifiPass[64] = "";
bool portalActive = false;
WiFiServer portalServer(80);

// -------- OTA --------
#define OTA_PORT 8266
#define OTA_DEVICE_NAME "arc-reactor-clock"

// -------- MQTT --------
const char* DEFAULT_MQTT_SERVER = "192.168.68.75";
char mqttServer[64] = "";
int MQTT_PORT = 1883;
const char* DEFAULT_MQTT_USER = "mqtt_user";
const char* DEFAULT_MQTT_PASSWORD = "MySecureMQTTPassword";
char mqttUser[64] = "";
char mqttPassword[64] = "";
WiFiClient espClient;
PubSubClient mqtt(espClient);

// -------- NEO PIXEL --------
#define LED_PIN    14
#define LED_COUNT  24
Adafruit_NeoPixel ring(LED_COUNT, LED_PIN, NEO_GRB + NEO_KHZ800);

#define LED_MAX_BRIGHTNESS 80

// -------- TFT ILI9341 via TFT_eSPI --------
TFT_eSPI tft = TFT_eSPI();

// -------- ALARME --------
int alarmHour = 7;
int alarmMinute = 30;
bool alarmEnabled = true;
bool alarmTriggered = false;

int SUNRISE_MINUTES = 10;

// -------- TIMEZONE CONFIGURABLE VIA MQTT --------
char currentTimezone[64] = "CET-1CEST,M3.5.0/2,M10.5.0/3";
const char* NTP1 = "pool.ntp.org";

// -------- BUTTON (GPIO 0 - BOOT button) --------
#define ALARM_BUTTON_PIN 0
volatile bool buttonPressed = false;

void IRAM_ATTR onButtonPress() {
  buttonPressed = true;
}

// -------- NON-BLOCKING TIMING --------
unsigned long lastLoopTime = 0;
const unsigned long LOOP_INTERVAL = 250;

unsigned long lastTelemetrySend = 0;
const unsigned long TELEMETRY_INTERVAL = 10000;

unsigned long lastWifiCheck = 0;
const unsigned long WIFI_CHECK_INTERVAL = 2000;

// -------- MQTT RECONNECT WITH BACKOFF --------
unsigned long mqttReconnectAttempt = 0;
const unsigned long MQTT_RECONNECT_BASE_DELAY = 1000;
const unsigned long MQTT_RECONNECT_MAX_DELAY = 30000;

// -------- MQTT DISCOVERY TOPICS --------
const char* DISC_PREFIX = "homeassistant";
const char* DEVICE_NAME = "arc_reactor_alarm_clock";
const char* DEVICE_MODEL = "ESP32-Arc-Reactor";
const char* DEVICE_SW_VER = "1.0.0";

// -------- MQTT STATE TOPICS (HA → ESP32) --------
#define TOPIC_ALARM_HOUR     "home/alarm_clock/alarm_hour"
#define TOPIC_ALARM_MINUTE   "home/alarm_clock/alarm_minute"
#define TOPIC_ENABLE         "home/alarm_clock/enable"
#define TOPIC_TIMEZONE       "home/alarm_clock/timezone"
#define TOPIC_DISMISS        "home/alarm_clock/dismiss"

// -------- MQTT STATE TOPICS (ESP32 → HA) --------
#define STATE_TOPIC_HOUR     "home/alarm_clock/state/hour"
#define STATE_TOPIC_MINUTE   "home/alarm_clock/state/minute"
#define STATE_TOPIC_ENABLED  "home/alarm_clock/state/enabled"
#define STATE_TOPIC_TIMEZONE "home/alarm_clock/state/timezone"
#define STATE_TOPIC_ALARM    "home/alarm_clock/state/alarm_triggered"

// -------- WIFI CAPTIVE PORTAL HTML --------
const char* portalHTML = R"rawliteral(
<!DOCTYPE html>
<html><head><meta name="viewport" content="width=device-width">
<title>Arc Reactor Clock - WiFi Setup</title>
<style>
body{background:#0a0e27;color:#8ac4ff;font-family:sans-serif;text-align:center;padding:40px}
h1{color:#60b0ff}input{padding:8px;margin:5px;width:200px;border-radius:4px;border:none}
button{background:#3a8eff;color:#fff;padding:10px 20px;border:none;border-radius:4px;margin-top:10px;cursor:pointer}
</style></head><body>
<h1>Arc Reactor Clock</h1><p>Configure WiFi</p>
<form method="post" action="/save">SSID:<br><input name="ssid"><br>Password:<br><input name="pass" type="password"><br>MQTT Server:<br><input name="mqtt"><br>MQTT User:<br><input name="mqttUser"><br>MQTT Password:<br><input name="mqttPass" type="password"><br><button type="submit">Save &amp; Reboot</button></form>
</body></html>
)rawliteral";

// ******************************************************
// MQTT CALLBACK : Reçoit les commandes de HA
// ******************************************************
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (int i = 0; i < length; i++) msg += (char)payload[i];

  if (String(topic) == TOPIC_ALARM_HOUR) {
    alarmHour = msg.toInt();
  } else if (String(topic) == TOPIC_ALARM_MINUTE) {
    alarmMinute = msg.toInt();
  } else if (String(topic) == TOPIC_ENABLE) {
    alarmEnabled = (msg == "on" || msg == "1");
  } else if (String(topic) == TOPIC_TIMEZONE) {
    strncpy(currentTimezone, msg.c_str(), sizeof(currentTimezone) - 1);
    currentTimezone[sizeof(currentTimezone) - 1] = '\0';
    configTzTime(currentTimezone, NTP1);
  } else if (String(topic) == TOPIC_DISMISS) {
    alarmTriggered = false;
  }
}

// ******************************************************
// MQTT RECONNECT WITH EXPONENTIAL BACKOFF (non-blocking)
// ******************************************************
static unsigned long mqttReconnectTimeout = 0;
static int mqttRetryCount = 0;
static bool mqttGaveUp = false;

void reconnectMQTT() {
  if (mqtt.connected()) return;
  unsigned long now = millis();

  // After giving up, try once per minute silently
  if (mqttGaveUp) {
    if (now - mqttReconnectTimeout >= 60000) {
      mqttReconnectTimeout = now;
      if (mqtt.connect(DEVICE_NAME, mqttUser, mqttPassword)) {
        mqtt.subscribe(TOPIC_ALARM_HOUR);
        mqtt.subscribe(TOPIC_ALARM_MINUTE);
        mqtt.subscribe(TOPIC_ENABLE);
        mqtt.subscribe(TOPIC_TIMEZONE);
        mqtt.subscribe(TOPIC_DISMISS);
        mqttRetryCount = 0;
        mqttReconnectAttempt = 0;
        mqttGaveUp = false;
      }
    }
    return;
  }

  // Wait until backoff delay has elapsed since last attempt
  if (now - mqttReconnectTimeout < MQTT_RECONNECT_BASE_DELAY) return;

  mqttRetryCount++;
  Serial.printf("MQTT reconnect attempt %lu\n", mqttRetryCount);

  if (mqtt.connect(DEVICE_NAME, mqttUser, mqttPassword)) {
    mqtt.subscribe(TOPIC_ALARM_HOUR);
    mqtt.subscribe(TOPIC_ALARM_MINUTE);
    mqtt.subscribe(TOPIC_ENABLE);
    mqtt.subscribe(TOPIC_TIMEZONE);
    mqtt.subscribe(TOPIC_DISMISS);
    mqttRetryCount = 0;
    mqttReconnectAttempt = 0;
  } else {
    // Compute exponential backoff for next attempt (1s → 30s max)
    unsigned long delayMs = min(MQTT_RECONNECT_BASE_DELAY * (1UL << mqttReconnectAttempt), MQTT_RECONNECT_MAX_DELAY);
    mqttReconnectTimeout = now + delayMs;
    mqttReconnectAttempt++;

    // Stop retrying after 60 attempts — keep clock working without MQTT
    if (mqttRetryCount >= 60) {
      Serial.println("MQTT: giving up after 60 attempts. Clock will run without MQTT.");
      mqttGaveUp = true;
    }
  }
}

// ******************************************************
// PUBLISH MQTT DISCOVERY CONFIGS TO HA
// ******************************************************
void publishDiscovery() {
  const char* discHourCfg = "{\"name\":\"Alarm Hour\",\"unique_id\":\"arc_alarm_hour\",\"stat_t\":\"home/alarm_clock/state/hour\",\"cmd_t\":\"home/alarm_clock/alarm_hour\",\"min\":0,\"max\":23,\"mode\":\"auto\"}";
  mqtt.publish((String(DISC_PREFIX) + "/number/arc_reactor_alarm/alarm_hour/config").c_str(), discHourCfg, true);

  const char* discMinuteCfg = "{\"name\":\"Alarm Minute\",\"unique_id\":\"arc_alarm_minute\",\"stat_t\":\"home/alarm_clock/state/minute\",\"cmd_t\":\"home/alarm_clock/alarm_minute\",\"min\":0,\"max\":59,\"mode\":\"auto\"}";
  mqtt.publish((String(DISC_PREFIX) + "/number/arc_reactor_alarm/alarm_minute/config").c_str(), discMinuteCfg, true);

  const char* discSwitchCfg = "{\"name\":\"Alarm Enabled\",\"unique_id\":\"arc_alarm_enabled\",\"stat_t\":\"home/alarm_clock/state/enabled\",\"cmd_t\":\"home/alarm_clock/enable\",\"payload_on\":\"on\",\"payload_off\":\"off\"}";
  mqtt.publish((String(DISC_PREFIX) + "/switch/arc_reactor_alarm/enable/config").c_str(), discSwitchCfg, true);

  const char* discTimezoneCfg = "{\"name\":\"Timezone\",\"unique_id\":\"arc_timezone\",\"stat_t\":\"home/alarm_clock/state/timezone\",\"cmd_t\":\"home/alarm_clock/timezone\"}";
  mqtt.publish((String(DISC_PREFIX) + "/text/arc_reactor_alarm/timezone/config").c_str(), discTimezoneCfg, true);

  const char* discAlarmStateCfg = "{\"name\":\"Alarm Triggered\",\"unique_id\":\"arc_alarm_triggered\",\"stat_t\":\"home/alarm_clock/state/alarm_triggered\",\"payload_on\":\"true\",\"payload_off\":\"false\"}";
  mqtt.publish((String(DISC_PREFIX) + "/binary_sensor/arc_reactor_alarm/alarm_state/config").c_str(), discAlarmStateCfg, true);

  const char* discDismissCfg = "{\"name\":\"Dismiss Alarm\",\"unique_id\":\"arc_dismiss\",\"cmd_t\":\"home/alarm_clock/dismiss\",\"payload_press\":\"dismiss\"}";
  mqtt.publish((String(DISC_PREFIX) + "/button/arc_reactor_alarm/dismiss/config").c_str(), discDismissCfg, true);

  Serial.println("MQTT discovery configs published");
}

// ******************************************************
// PUBLISH STATE TELEMETRY TO HA
// ******************************************************
void publishState() {
  char buf[16];

  snprintf(buf, sizeof(buf), "%d", alarmHour);
  mqtt.publish(STATE_TOPIC_HOUR, buf, true);

  snprintf(buf, sizeof(buf), "%d", alarmMinute);
  mqtt.publish(STATE_TOPIC_MINUTE, buf, true);

  mqtt.publish(STATE_TOPIC_ENABLED, alarmEnabled ? "on" : "off", true);
  mqtt.publish(STATE_TOPIC_TIMEZONE, currentTimezone, true);
  mqtt.publish(STATE_TOPIC_ALARM, alarmTriggered ? "true" : "false", true);
}

// ******************************************************
// NEO PIXEL LIGHTING EFFECTS
// ******************************************************
void sunrise(float p) {
  p = constrain(p, 0, 1);
  uint8_t r = (1-p)*255 + p*120;
  uint8_t g = (1-p)*160 + p*200;
  uint8_t b = (1-p)*40  + p*255;
  uint8_t br = p * LED_MAX_BRIGHTNESS;

  ring.setBrightness(br);
  for (int i=0; i<LED_COUNT; i++) ring.setPixelColor(i, ring.Color(r,g,b));
  ring.show();
}

void idleGlow() {
  float p = (sin(millis()/1200.0) + 1) / 2.0;
  uint8_t br = 10 + p * 20;
  ring.setBrightness(br);
  for (int i=0;i<LED_COUNT;i++) ring.setPixelColor(i, ring.Color(100,150,255));
  ring.show();
}

// ******************************************************
// ARC REACTOR CLOCK UI — flicker-free, Iron Man themed
// ******************************************************

#define CX 160        // Screen center X
#define CY 120        // Screen center Y
#define OUTER_R 85    // Outer ring radius
#define INNER_R 35    // Inner reactor core radius
#define MID_R   60    // Mid blade ring radius

// Iron Man palette
#define ARC_BG       0x3810    // Deep Red (#790d0d)
#define ARC_CYAN     0x45F79   // Cyan-Blue (#8bd3fb)
#define ARC_WHITE    0x0F8D    // Dim white for text bg erase
#define ARC_METAL    0xFBC3A   // Gold (#beba46)
#define ARC_RED      0x45F79   // Cyan-Blue (#8bd3fb) — alarm glow
#define ARC_GREEN    0xFBE20   // Dark Gold (#bcb841) — armed status
#define ARC_BLUE_DIM 0x3828    // Dark Red (#771414)

static int prevHour = -1;
static int prevMin = -1;
static int prevSec = -1;
static int prevDay = -1;
static bool prevAlarmTriggered = false;
static bool prevAlarmEnabled = false;

// Draw static arc reactor face — called once on boot
void drawReactorFace() {
  tft.fillScreen(ARC_BG);

  // Outer ring (thick cyan circle)
  tft.drawCircle(CX, CY, OUTER_R, ARC_CYAN);
  tft.drawCircle(CX, CY, OUTER_R - 3, ARC_CYAN);

  // Inner core circle
  tft.drawCircle(CX, CY, INNER_R, ARC_CYAN);
  tft.fillCircle(CX, CY, INNER_R - 2, ARC_BLUE_DIM);

  // 6 reactor blades radiating from center to mid ring
  for (int i = 0; i < 6; i++) {
    float angle = i * M_PI / 3.0 - M_PI / 2; // Start from top
    float x1 = CX + cos(angle) * INNER_R;
    float y1 = CY + sin(angle) * INNER_R;
    float x2 = CX + cos(angle) * MID_R;
    float y2 = CY + sin(angle) * MID_R;

    // Blade body (thick line)
    tft.drawLine(x1, y1, x2, y2, ARC_CYAN);
    float perp = angle + M_PI / 2;
    int bladeW = 4;
    tft.drawLine(
      CX + cos(angle) * INNER_R + cos(perp) * bladeW,
      CY + sin(angle) * INNER_R + sin(perp) * bladeW,
      CX + cos(angle) * MID_R + cos(perp) * bladeW,
      CY + sin(angle) * MID_R + sin(perp) * bladeW,
      ARC_BLUE_DIM);
    tft.drawLine(
      CX + cos(angle) * INNER_R - cos(perp) * bladeW,
      CY + sin(angle) * INNER_R - sin(perp) * bladeW,
      CX + cos(angle) * MID_R - cos(perp) * bladeW,
      CY + sin(angle) * MID_R - sin(perp) * bladeW,
      ARC_BLUE_DIM);
  }

  // Tick marks around outer ring (every 10 seconds = 36 ticks)
  for (int i = 0; i < 60; i += 5) {
    float angle = i * M_PI / 30.0 - M_PI / 2;
    int rOuter = OUTER_R - 6;
    int rInner = i % 15 == 0 ? OUTER_R - 16 : OUTER_R - 12; // Longer marks at 0,15,30,45
    tft.drawLine(
      CX + cos(angle) * rOuter, CY + sin(angle) * rOuter,
      CX + cos(angle) * rInner, CY + sin(angle) * rInner,
      i % 15 == 0 ? ARC_CYAN : ARC_METAL);
  }

  // Date label area (top center) — background box
  tft.fillRect(80, 6, 160, 24, ARC_BG);
  tft.setTextColor(ARC_METAL, ARC_BG);
  tft.setTextSize(2);
  tft.setCursor(130, 14);
  tft.print("No Signal");

  // Alarm status area (bottom center) — background box
  tft.fillRect(80, 218, 160, 20, ARC_BG);
}

// Draw/update time in reactor core — region-based redraw
void updateTimeDisplay(int hour, int min) {
  char buf[9];
  sprintf(buf, "%02d:%02d", hour, min);

  // Erase old time with background
  tft.fillRect(CX - 48, CY - 18, 96, 36, ARC_BLUE_DIM);

  // Draw new time in cyan-white glow — centered in core
  tft.setTextColor(ARC_CYAN, ARC_BLUE_DIM);
  tft.setTextSize(4);
  tft.setCursor(CX - 40, CY - 15);
  tft.print(buf);
}

// Draw seconds dot orbiting between blades and inner ring — no text redraw
void drawSecondsDot(int sec) {
  float angle = sec * M_PI / 30.0 - M_PI / 2;
  const int SEC_DOT_R = INNER_R + 15; // Radius 50 — between inner ring (r=35) and mid blades (r=60)

  // Clear previous second position (larger erase covers artifacts)
  int prevAngle_sec = (sec > 0 ? sec - 1 : 59);
  float pAng = prevAngle_sec * M_PI / 30.0 - M_PI / 2;
  tft.fillCircle(
    CX + cos(pAng) * SEC_DOT_R,
    CY + sin(pAng) * SEC_DOT_R,
    5, ARC_BG);

  // Draw current second dot in bright cyan
  tft.fillCircle(
    CX + cos(angle) * SEC_DOT_R,
    CY + sin(angle) * SEC_DOT_R,
    3, ARC_CYAN);
}

// Update date at top — only on day change
void updateDate(struct tm& ti) {
  char buf[16];
  strftime(buf, sizeof(buf), "%d/%m/%Y", &ti);

  tft.fillRect(80, 6, 160, 24, ARC_BG);
  tft.setTextColor(ARC_METAL, ARC_BG);
  tft.setTextSize(2);
  tft.setCursor(CX - 45, 14);
  tft.print(buf);
}

// Update alarm status below reactor — only on state change
void updateAlarmStatus() {
  tft.fillRect(80, 218, 160, 20, ARC_BG);

  if (alarmTriggered) {
    // Red pulsing dot + "ALARM" text
    tft.fillCircle(95, 228, 4, ARC_RED);
    tft.setTextColor(ARC_RED, ARC_BG);
    tft.setTextSize(2);
    tft.setCursor(CX - 30, 226);
    tft.print("ALARM!");
  } else if (alarmEnabled) {
    // Green dot + alarm time
    tft.fillCircle(95, 228, 4, ARC_GREEN);
    char buf[16];
    sprintf(buf, "Alarm: %02d:%02d", alarmHour, alarmMinute);
    tft.setTextColor(ARC_GREEN, ARC_BG);
    tft.setTextSize(1);
    tft.setCursor(CX - 48, 226);
    tft.print(buf);
  } else {
    // Gray dot + "Off"
    tft.fillCircle(95, 228, 4, ARC_METAL);
    tft.setTextColor(ARC_METAL, ARC_BG);
    tft.setTextSize(1);
    tft.setCursor(CX - 12, 226);
    tft.print("Off");
  }
}

// Main draw function — called each loop tick
void drawClock(struct tm& ti) {
  bool timeChanged = (ti.tm_hour != prevHour || ti.tm_min != prevMin);
  bool secChanged = (ti.tm_sec != prevSec);
  bool dayChanged = (ti.tm_mday != prevDay);
  bool alarmStateChanged = (alarmTriggered != prevAlarmTriggered || alarmEnabled != prevAlarmEnabled) || (prevHour < 0);

  if (!timeChanged && !secChanged && !dayChanged && !alarmStateChanged) return;

  if (timeChanged) updateTimeDisplay(ti.tm_hour, ti.tm_min);
  if (secChanged) drawSecondsDot(ti.tm_sec);
  if (dayChanged) updateDate(ti);
  if (alarmStateChanged) updateAlarmStatus();

  prevHour = ti.tm_hour;
  prevMin = ti.tm_min;
  prevSec = ti.tm_sec;
  prevDay = ti.tm_mday;
  prevAlarmTriggered = alarmTriggered;
  prevAlarmEnabled = alarmEnabled;
}

// ******************************************************
// ALARM HANDLING
// ******************************************************
void checkAlarm(struct tm& ti) {
  int nowMin = ti.tm_hour * 60 + ti.tm_min;
  int alarmMin = alarmHour * 60 + alarmMinute;
  int startSunrise = alarmMin - SUNRISE_MINUTES;

  if (alarmTriggered && !alarmEnabled) {
    idleGlow();
    return;
  }

  // Lever de soleil
  if (alarmEnabled && nowMin >= startSunrise && nowMin < alarmMin) {
    float p = float(nowMin - startSunrise) / SUNRISE_MINUTES;
    sunrise(p);
    return;
  }

  // Heure exacte de l'alarme
  if (alarmEnabled && nowMin == alarmMin) {
    alarmTriggered = true;
    sunrise(1.0);
    return;
  }

  // Sinon, glow en idle
  idleGlow();
}

// ******************************************************
// BUTTON HANDLING WITH DEBOUNCE
// ******************************************************
void handleButton() {
  if (buttonPressed) {
    buttonPressed = false;
    if (alarmTriggered) {
      alarmTriggered = false;
      Serial.println("Alarm dismissed via button");
      idleGlow();
    }
  }
}

// ******************************************************
// WIFI CAPTIVE PORTAL & CONFIG SERVER
// ******************************************************
void handlePortalRequest() {
  WiFiClient client = portalServer.available();
  if (!client) return;

  String reqLine = client.readStringUntil('\n');

  if (reqLine.indexOf("POST /save") != -1) {
    int contentLen = 0;
    String hline;
    while ((hline = client.readStringUntil('\n')).length() > 1) {
      if (hline.startsWith("Content-Length:")) {
        contentLen = hline.substring(15).toInt();
      }
    }

    Serial.printf("[PORTAL] Content-Length: %d\n", contentLen);

    String body;
    for (int i = 0; i < contentLen && client.connected(); i++) {
      while (!client.available() && client.connected()) delay(1);
      if (client.available()) body += (char)client.read();
    }

    auto urlDecode = [](String& s) {
      for (int i = 0; i < s.length(); i++) {
        if (s.charAt(i) == '+' && i > 0 && i + 1 < s.length() && s[i - 1] != '=' && s[i + 1] != '=') {
          s[i] = ' ';
        } else if (s.charAt(i) == '%' && i + 2 < s.length()) {
          int hi = s.charAt(i + 1), lo = s.charAt(i + 2);
          auto hex = [](char c) -> char {
            return isdigit(c) ? c - '0' : toupper(c) - 'A' + 10;
          };
          s[i] = (hex(hi) << 4) | hex(lo);
          s.remove(i + 1, 2);
        }
      }
    };

    auto extractField = [&urlDecode](const String& body, const char* key) -> String {
      int klen = strlen(key);
      int start = body.indexOf(key);
      if (start == -1) return "";
      start += klen;
      int end = body.indexOf('&', start);
      String val = body.substring(start, end >= 0 ? end : body.length());
      urlDecode(val);
      return val;
    };

    String ssidVal = extractField(body, "ssid=");
    String passVal = extractField(body, "pass=");
    String mqttVal = extractField(body, "mqtt=");
    String mqttUserVal = extractField(body, "mqttUser=");
    String mqttPassVal = extractField(body, "mqttPass=");

    strncpy(wifiSsid, ssidVal.c_str(), sizeof(wifiSsid) - 1);
    strncpy(wifiPass, passVal.c_str(), sizeof(wifiPass) - 1);
    strncpy(mqttServer, mqttVal.c_str(), sizeof(mqttServer) - 1);
    strncpy(mqttUser, mqttUserVal.c_str(), sizeof(mqttUser) - 1);
    strncpy(mqttPassword, mqttPassVal.c_str(), sizeof(mqttPassword) - 1);
    saveCredentials();

    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.println();
    client.println("<html><body><h1>Saved! Rebooting...</h1></body></html>");
    client.stop();

    delay(500);
    ESP.restart();
  } else {
    IPAddress ip = WiFi.softAPIP();
    client.println("HTTP/1.1 200 OK");
    client.println("Content-Type: text/html");
    client.println();
    client.print(portalHTML);
    client.stop();
  }
}

void startPortal() {
  portalActive = true;

  // Full cleanup before AP mode to prevent DMA/SPI conflicts with TFT
  WiFi.disconnect(true);
  delay(500);
  WiFi.mode(WIFI_OFF);
  delay(200);
  WiFi.mode(WIFI_AP);
  delay(200);

  WiFi.softAP("ArcReactor-Setup", NULL);
  portalServer.begin();

  Serial.printf("\n=== CAPTIVE PORTAL ACTIVE ===\n");
  Serial.printf("Connect to: ArcReactor-Setup\n");
  char portalIP[16];
  snprintf(portalIP, sizeof(portalIP), "%d.%d.%d.%d",
    WiFi.softAPIP()[0], WiFi.softAPIP()[1], WiFi.softAPIP()[2], WiFi.softAPIP()[3]);
  Serial.printf("IP: %s\n", portalIP);

  drawReactorFace();
  tft.fillRect(60, 95, 200, 58, ARC_BG);
  tft.setTextColor(TFT_YELLOW, ARC_BG);
  tft.setTextSize(2);
  tft.setCursor(70, 107);
  tft.print("WiFi Setup Mode");
  tft.setCursor(90, 131);
  tft.print("Connect to AP");

  ring.setBrightness(50);
  for (int i = 0; i < LED_COUNT; i++) ring.setPixelColor(i, ring.Color(255, 160, 40));
  ring.show();
}

// ******************************************************
// NVS CREDENTIAL STORAGE
// ******************************************************
Preferences prefs;

void saveCredentials() {
  if (strlen(wifiSsid) == 0 || strlen(wifiPass) == 0) {
    Serial.println("[NVS] Skipping save — SSID or password is empty");
    return;
  }
  prefs.begin("arcclock", false);
  prefs.putString("ssid", wifiSsid);
  prefs.putString("pass", wifiPass);
  prefs.putString("mqtt", mqttServer);
  prefs.putString("mqttUser", mqttUser);
  prefs.putString("mqttPass", mqttPassword);
  prefs.end();
  Serial.printf("[NVS] Credentials saved — SSID: %s\n", wifiSsid);
}

void loadCredentials() {
  prefs.begin("arcclock", true);
  if (prefs.isKey("ssid")) {
    prefs.getString("ssid", wifiSsid, sizeof(wifiSsid));
    prefs.getString("pass", wifiPass, sizeof(wifiPass));
    prefs.getString("mqtt", mqttServer, sizeof(mqttServer));
    prefs.getString("mqttUser", mqttUser, sizeof(mqttUser));
    prefs.getString("mqttPass", mqttPassword, sizeof(mqttPassword));
    Serial.printf("[NVS] Loaded SSID: %s\n", wifiSsid);
    if (strlen(wifiSsid) == 0) {
      Serial.println("[NVS] Empty SSID in NVS — clearing and using defaults");
      prefs.end();
      prefs.begin("arcclock", false);
      prefs.clear();
      prefs.end();
      strncpy(wifiSsid, DEFAULT_WIFI_SSID, sizeof(wifiSsid) - 1);
      strncpy(wifiPass, DEFAULT_WIFI_PASS, sizeof(wifiPass) - 1);
      strncpy(mqttServer, DEFAULT_MQTT_SERVER, sizeof(mqttServer) - 1);
      strncpy(mqttUser, DEFAULT_MQTT_USER, sizeof(mqttUser) - 1);
      strncpy(mqttPassword, DEFAULT_MQTT_PASSWORD, sizeof(mqttPassword) - 1);
    }
  } else {
    strncpy(wifiSsid, DEFAULT_WIFI_SSID, sizeof(wifiSsid) - 1);
    strncpy(wifiPass, DEFAULT_WIFI_PASS, sizeof(wifiPass) - 1);
    strncpy(mqttServer, DEFAULT_MQTT_SERVER, sizeof(mqttServer) - 1);
    strncpy(mqttUser, DEFAULT_MQTT_USER, sizeof(mqttUser) - 1);
    strncpy(mqttPassword, DEFAULT_MQTT_PASSWORD, sizeof(mqttPassword) - 1);
    Serial.println("[NVS] No saved credentials — using defaults");
  }
  prefs.end();
}

// ******************************************************
// WIFI CONNECTION WITH TIMEOUT → FALLBACK TO PORTAL
// ******************************************************
void connectWifi() {
  loadCredentials();

  if (WiFi.status() == WL_CONNECTED) return;

  WiFi.begin(wifiSsid, wifiPass);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 30000) {
    delay(200);
    Serial.print(".");
  }
  Serial.println("");

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi connection failed — starting captive portal...");
    startPortal();
    return;
  }

  char ipBuf[16];
  snprintf(ipBuf, sizeof(ipBuf), "%d.%d.%d.%d",
    WiFi.localIP()[0], WiFi.localIP()[1], WiFi.localIP()[2], WiFi.localIP()[3]);
  Serial.printf("Connected! IP: %s\n", ipBuf);
}

// ******************************************************
// NON-BLOCKING WIFI CHECK (called from loop)
// ******************************************************
static unsigned long wifiConnectStart = 0;
static bool wifiConnecting = false;

void checkWifiConnection() {
  if (!portalActive && WiFi.status() != WL_CONNECTED) {
    if (!wifiConnecting) {
      loadCredentials();
      WiFi.begin(wifiSsid, wifiPass);
      wifiConnectStart = millis();
      wifiConnecting = true;
      Serial.println("WiFi reconnecting...");

      tft.fillRect(60, 100, 200, 48, ARC_BG);
      tft.setTextColor(TFT_YELLOW, ARC_BG);
      tft.setTextSize(2);
      tft.setCursor(75, 112);
      tft.print("Reconnecting...");
      tft.setCursor(90, 136);
      tft.print("WiFi lost");

      ring.setBrightness(50);
      for (int i = 0; i < LED_COUNT; i++) ring.setPixelColor(i, ring.Color(255, 160, 40));
      ring.show();
    }

    if (millis() - wifiConnectStart >= 30000) {
      wifiConnecting = false;
      if (WiFi.status() != WL_CONNECTED) {
        Serial.println("WiFi reconnect failed — starting captive portal...");
        startPortal();
      } else {
        String ipStr = WiFi.localIP().toString();
        Serial.printf("Connected! IP: %s\n", ipStr.c_str());
        configTzTime(currentTimezone, NTP1);
        drawReactorFace();
        ring.setBrightness(10);
        for (int i = 0; i < LED_COUNT; i++) ring.setPixelColor(i, ring.Color(100, 150, 255));
        ring.show();
      }
    }
  } else if (WiFi.status() == WL_CONNECTED) {
    wifiConnecting = false;
  }
}

// ******************************************************
// SETUP
// ******************************************************
void setup() {
  Serial.begin(115200);

  pinMode(ALARM_BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ALARM_BUTTON_PIN), onButtonPress, FALLING);

  pinMode(21, OUTPUT);
  digitalWrite(21, HIGH); // DollaTek backlight on GPIO21

  tft.init();
  tft.setRotation(1);
  drawReactorFace();

  ring.begin();
  ring.show();

  connectWifi();

  if (WiFi.status() == WL_CONNECTED) {
    ArduinoOTA.setHostname(OTA_DEVICE_NAME);
    ArduinoOTA.onStart([](){ Serial.println("OTA update starting"); });
    ArduinoOTA.onEnd([](){ Serial.println("\nOTA update complete"); });
    ArduinoOTA.onError([](ota_error_t e){ Serial.printf("OTA error: %d\n", e); });
    ArduinoOTA.begin();
    MDNS.begin(OTA_DEVICE_NAME);
    MDNS.addService("_arduino", "_tcp", OTA_PORT);

    mqtt.setServer(mqttServer, MQTT_PORT);
    mqtt.setCallback(mqttCallback);
  } else {
    tft.setTextColor(TFT_YELLOW);
    tft.setTextSize(2);
    tft.setCursor(30, 100);
    tft.print("WiFi Setup Mode");
    tft.setCursor(40, 140);
    tft.print("Connect to AP");
  }

  if (!portalActive) {
    configTzTime(currentTimezone, NTP1);
  }
}

// ******************************************************
// LOOP (non-blocking)
// ******************************************************
void loop() {
  checkWifiConnection();

  if (portalActive) {
    handlePortalRequest();
    ArduinoOTA.handle();
    return;
  }

  ArduinoOTA.handle();

  unsigned long now = millis();

  // Non-blocking loop interval
  if (now - lastLoopTime >= LOOP_INTERVAL) {
    lastLoopTime = now;

    if (!mqtt.connected()) reconnectMQTT();
    mqtt.loop();

    struct tm ti;
    if (getLocalTime(&ti)) {
      drawClock(ti);
      checkAlarm(ti);
    }

    handleButton();
  }

  // Publish state telemetry periodically
  if (mqtt.connected() && now - lastTelemetrySend >= TELEMETRY_INTERVAL) {
    lastTelemetrySend = now;
    publishState();
  }

  // Publish discovery on first successful connect
  static bool discoveryPublished = false;
  if (!discoveryPublished && mqtt.connected()) {
    publishDiscovery();
    discoveryPublished = true;
  }
}
