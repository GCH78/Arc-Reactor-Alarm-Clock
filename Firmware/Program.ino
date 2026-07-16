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
const char* DEFAULT_MQTT_SERVER = "192.168.1.100";
char mqttServer[64] = "";
int MQTT_PORT = 1883;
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
const unsigned long LOOP_INTERVAL = 500;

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
<form method="post" action="/save">SSID:<br><input name="ssid"><br>Password:<br><input name="pass" type="password"><br>MQTT Server:<br><input name="mqtt"><br><button type="submit">Save &amp; Reboot</button></form>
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
// MQTT RECONNECT WITH EXPONENTIAL BACKOFF
// ******************************************************
void reconnectMQTT() {
  unsigned long delayMs = min(MQTT_RECONNECT_BASE_DELAY * (1UL << mqttReconnectAttempt), MQTT_RECONNECT_MAX_DELAY);
  mqttReconnectAttempt++;

  Serial.printf("MQTT reconnect attempt %lu (delay: %lums)\n", mqttReconnectAttempt, delayMs);

  bool connected = false;
  for (int retry = 0; retry < 3 && !connected; retry++) {
    if (mqtt.connect(DEVICE_NAME)) {
      mqtt.subscribe(TOPIC_ALARM_HOUR);
      mqtt.subscribe(TOPIC_ALARM_MINUTE);
      mqtt.subscribe(TOPIC_ENABLE);
      mqtt.subscribe(TOPIC_TIMEZONE);
      mqtt.subscribe(TOPIC_DISMISS);
      connected = true;
      mqttReconnectAttempt = 0;
    } else {
      if (retry < 2) delay(500);
    }
  }

  if (!connected) {
    delay(delayMs);
  }
}

// ******************************************************
// PUBLISH MQTT DISCOVERY CONFIGS TO HA
// ******************************************************
void publishDiscovery() {
  const char* discHourCfg = "{\"name\":\"Alarm Hour\",\"unique_id\":\"arc_alarm_hour\",\"stat_t\":\"home/alarm_clock/state/hour\",\"cmd_t\":\"home/alarm_clock/alarm_hour\",\"min\":0,\"max\":23,\"mode\":\"auto\"}";
  mqtt.publish((String(DISC_PREFIX) "/number/arc_reactor_alarm/alarm_hour/config").c_str(), discHourCfg, true);

  const char* discMinuteCfg = "{\"name\":\"Alarm Minute\",\"unique_id\":\"arc_alarm_minute\",\"stat_t\":\"home/alarm_clock/state/minute\",\"cmd_t\":\"home/alarm_clock/alarm_minute\",\"min\":0,\"max\":59,\"mode\":\"auto\"}";
  mqtt.publish((String(DISC_PREFIX) "/number/arc_reactor_alarm/alarm_minute/config").c_str(), discMinuteCfg, true);

  const char* discSwitchCfg = "{\"name\":\"Alarm Enabled\",\"unique_id\":\"arc_alarm_enabled\",\"stat_t\":\"home/alarm_clock/state/enabled\",\"cmd_t\":\"home/alarm_clock/enable\",\"payload_on\":\"on\",\"payload_off\":\"off\"}";
  mqtt.publish((String(DISC_PREFIX) "/switch/arc_reactor_alarm/enable/config").c_str(), discSwitchCfg, true);

  const char* discTimezoneCfg = "{\"name\":\"Timezone\",\"unique_id\":\"arc_timezone\",\"stat_t\":\"home/alarm_clock/state/timezone\",\"cmd_t\":\"home/alarm_clock/timezone\"}";
  mqtt.publish((String(DISC_PREFIX) "/text/arc_reactor_alarm/timezone/config").c_str(), discTimezoneCfg, true);

  const char* discAlarmStateCfg = "{\"name\":\"Alarm Triggered\",\"unique_id\":\"arc_alarm_triggered\",\"stat_t\":\"home/alarm_clock/state/alarm_triggered\",\"payload_on\":\"true\",\"payload_off\":\"false\"}";
  mqtt.publish((String(DISC_PREFIX) "/binary_sensor/arc_reactor_alarm/alarm_state/config").c_str(), discAlarmStateCfg, true);

  const char* discDismissCfg = "{\"name\":\"Dismiss Alarm\",\"unique_id\":\"arc_dismiss\",\"cmd_t\":\"home/alarm_clock/dismiss\",\"payload_press\":\"dismiss\"}";
  mqtt.publish((String(DISC_PREFIX) "/button/arc_reactor_alarm/dismiss/config").c_str(), discDismissCfg, true);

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
// DRAW CLOCK UI
// ******************************************************
void drawClock(struct tm& ti) {
  tft.fillScreen(TFT_BLACK);

  char timeStr[8];
  sprintf(timeStr, "%02d:%02d", ti.tm_hour, ti.tm_min);
  tft.setTextColor(TFT_WHITE);
  tft.setTextSize(4);
  tft.setCursor(60, 180);
  tft.print(timeStr);

  char dateStr[16];
  strftime(dateStr, sizeof(dateStr), "%d/%m/%Y", &ti);
  tft.setTextSize(2);
  tft.setCursor(75, 220);
  tft.print(dateStr);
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

  String req = client.readStringUntil('\r');

  if (req.indexOf("POST /save") != -1) {
    String ssidVal, passVal, mqttVal;

    int ssidStart = req.indexOf("&ssid=");
    int ssidEnd = req.indexOf("&", ssidStart + 6);
    ssidVal = req.substring(ssidStart + 6, ssidEnd);

    int passStart = req.indexOf("&pass=");
    int passEnd = req.indexOf("&", passStart + 6);
    passVal = req.substring(passStart + 6, passEnd);

    int mqttStart = req.indexOf("&mqtt=");
    String remainder = req.substring(mqttStart + 6);
    mqttVal = remainder.trim();

    strncpy(wifiSsid, ssidVal.c_str(), sizeof(wifiSsid) - 1);
    strncpy(wifiPass, passVal.c_str(), sizeof(wifiPass) - 1);
    strncpy(mqttServer, mqttVal.c_str(), sizeof(mqttServer) - 1);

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
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("ArcReactor-Setup", "");
  portalServer.begin();
  Serial.printf("\n=== CAPTIVE PORTAL ACTIVE ===\n");
  Serial.printf("Connect to: ArcReactor-Setup\n");
  Serial.printf("IP: %s\n", WiFi.softAPIP().toString().c_str());
}

// ******************************************************
// WIFI CONNECTION WITH TIMEOUT → FALLBACK TO PORTAL
// ******************************************************
void connectWifi() {
  strncpy(wifiSsid, DEFAULT_WIFI_SSID, sizeof(wifiSsid) - 1);
  strncpy(wifiPass, DEFAULT_WIFI_PASS, sizeof(wifiPass) - 1);
  strncpy(mqttServer, DEFAULT_MQTT_SERVER, sizeof(mqttServer) - 1);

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
  } else {
    Serial.printf("Connected! IP: %s\n", WiFi.localIP().toString().c_str());
  }
}

// ******************************************************
// SETUP
// ******************************************************
void setup() {
  Serial.begin(115200);

  pinMode(ALARM_BUTTON_PIN, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(ALARM_BUTTON_PIN), onButtonPress, FALLING);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  ring.begin();
  ring.show();

  connectWifi();

  if (WiFi.status() == WL_CONNECTED) {
    ArduinoOTA.setHostname(OTA_DEVICE_NAME);
    ArduinoOTA.onStart([](){ Serial.println("OTA update starting"); });
    ArduinoOTA.onEnd([](){ Serial.println("\nOTA update complete"); });
    ArduinoOTA.onError([](ota_error_t e){ Serial.printf("OTA error: %d\n", e); });
    ArduinoOTA.begin();
    MDNS.addService("tcp", "udp", OTA_PORT);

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

  configTzTime(currentTimezone, NTP1);
}

// ******************************************************
// LOOP (non-blocking)
// ******************************************************
void loop() {
  if (!portalActive && WiFi.status() != WL_CONNECTED) {
    if (millis() - lastWifiCheck >= WIFI_CHECK_INTERVAL) {
      lastWifiCheck = millis();
      Serial.println("WiFi disconnected, reconnecting...");
      connectWifi();
    }
  }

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
