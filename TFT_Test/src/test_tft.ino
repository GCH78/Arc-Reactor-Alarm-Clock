#include <SPI.h>
#include <TFT_eSPI.h>

#define TFT_BL_PIN 21

TFT_eSPI tft = TFT_eSPI();

void setup() {
  Serial.begin(115200);
  delay(1000);
  Serial.println("\n====================================");
  Serial.println("   TFT TEST — ILI9341");
  Serial.println("   DC=16 RST=2 BLK=21 NO CS");
  Serial.println("   MOSI=23 SCLK=18 MISO=19");
  Serial.println("====================================\n");

  pinMode(TFT_BL_PIN, OUTPUT);
  digitalWrite(TFT_BL_PIN, HIGH);

  tft.init();
  Serial.println("tft.init() done\n");

  tft.fillScreen(TFT_RED);
  Serial.println("RED (2s)...");
  delay(2000);

  tft.fillScreen(TFT_GREEN);
  Serial.println("GREEN (2s)...");
  delay(2000);

  tft.fillScreen(TFT_BLUE);
  Serial.println("BLUE (2s)...");
  delay(2000);

  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  tft.drawRect(0, 0, 319, 239, TFT_WHITE);
  tft.drawRect(5, 5, 309, 229, TFT_CYAN);

  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.setTextSize(4);
  tft.setCursor(55, 40);
  tft.println("TFT WORKS!");

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(30, 100);
  tft.println("ILI9341 DollaTek");

  tft.setTextColor(TFT_GREEN, TFT_BLACK);
  tft.setTextSize(2);
  tft.setCursor(65, 130);
  tft.println("DC=16 RST=2");
  tft.setCursor(45, 160);
  tft.println("MOSI=23 SCLK=18");

  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  tft.setTextSize(3);
  tft.setCursor(70, 200);
  tft.println("OK");

  Serial.println("\n=== Test complete ===");
}

void loop() {}
