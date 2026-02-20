/******************************************************
 * Arc Reactor Smart Alarm Clock – ESP32 + ILI9341 + NeoPixel
 * MQTT + Home Assistant Integration
 *****************************************************/

#include <WiFi.h>
#include <PubSubClient.h>
#include <time.h>
#include <TFT_eSPI.h>
#include <Adafruit_NeoPixel.h>

// -------- WIFI --------
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";

// -------- MQTT --------
const char* MQTT_SERVER = "192.168.1.100"; // IP de Home Assistant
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

int SUNRISE_MINUTES = 10;

// -------- TIMEZONE FRANCE --------
const char* TZ_FR = "CET-1CEST,M3.5.0/2,M10.5.0/3";
const char* NTP1 = "pool.ntp.org";

// **********************************************
// MQTT CALLBACK : Reçoit les commandes de HA
// **********************************************
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (int i = 0; i < length; i++) msg += (char)payload[i];

  if (String(topic) == "home/alarm_clock/alarm_hour") {
    alarmHour = msg.toInt();
  }
  if (String(topic) == "home/alarm_clock/alarm_minute") {
    alarmMinute = msg.toInt();
  }
  if (String(topic) == "home/alarm_clock/enable") {
    alarmEnabled = (msg == "on" || msg == "1");
  }
}

// **********************************
// MQTT RECONNECT
// **********************************
void reconnectMQTT() {
  while (!mqtt.connected()) {
    mqtt.connect("arc_reactor_clock");
    mqtt.subscribe("home/alarm_clock/alarm_hour");
    mqtt.subscribe("home/alarm_clock/alarm_minute");
    mqtt.subscribe("home/alarm_clock/enable");
  }
}

// **********************************
// NEO PIXEL LIGHTING EFFECTS
// **********************************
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

// **********************************
// DRAW CLOCK UI
// **********************************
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

// **********************************
// ALARM HANDLING
// **********************************
void checkAlarm(struct tm& ti) {
  int nowMin = ti.tm_hour * 60 + ti.tm_min;
  int alarmMin = alarmHour * 60 + alarmMinute;
  int startSunrise = alarmMin - SUNRISE_MINUTES;

  // Lever de soleil
  if (alarmEnabled && nowMin >= startSunrise && nowMin < alarmMin) {
    float p = float(nowMin - startSunrise) / SUNRISE_MINUTES;
    sunrise(p);
    return;
  }

  // Heure exacte de l’alarme
  if (alarmEnabled && nowMin == alarmMin) {
    sunrise(1.0);
    return;
  }

  // Sinon, glow en idle
  idleGlow();
}

// **********************************
// SETUP
// **********************************
void setup() {
  Serial.begin(115200);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  ring.begin();
  ring.show();

  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) delay(300);

  mqtt.setServer(MQTT_SERVER, MQTT_PORT);
  mqtt.setCallback(mqttCallback);

  configTzTime(TZ_FR, NTP1);
}

// **********************************
// LOOP
// **********************************
void loop() {
  if (!mqtt.connected()) reconnectMQTT();
  mqtt.loop();

  struct tm ti;
  if (getLocalTime(&ti)) {
    drawClock(ti);
    checkAlarm(ti);
  }

  delay(500);
}