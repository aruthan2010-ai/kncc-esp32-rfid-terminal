// =====================================================================
// display_manager.cpp
// =====================================================================
#include "display_manager.h"
#include "pins.h"
#include "config.h"

#ifdef ENABLE_OLED
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#endif

namespace {
  unsigned long greenOffAt = 0;
  unsigned long redOffAt = 0;
  unsigned long yellowOffAt = 0;
  unsigned long buzzerOffAt = 0;

#ifdef ENABLE_OLED
  Adafruit_SSD1306 oled(128, 64, &Wire, -1);
  bool oledOk = false;
  unsigned long oledMessageUntil = 0;
#endif

  void pulseLed(uint8_t pin, unsigned long& offAtVar, unsigned long durationMs) {
    digitalWrite(pin, HIGH);
    offAtVar = millis() + durationMs;
  }

  void pulseBuzzer(unsigned long durationMs) {
    digitalWrite(PIN_BUZZER, HIGH);
    buzzerOffAt = millis() + durationMs;
  }

#ifdef ENABLE_OLED
  void showMessage(const String& line1, const String& line2) {
    if (!oledOk) return;
    oled.clearDisplay();
    oled.setTextSize(1);
    oled.setTextColor(SSD1306_WHITE);
    oled.setCursor(0, 0);
    oled.println("KNCC RFID Terminal");
    oled.drawLine(0, 10, 127, 10, SSD1306_WHITE);
    oled.setCursor(0, 20);
    oled.setTextSize(2);
    oled.println(line1);
    oled.setTextSize(1);
    oled.setCursor(0, 45);
    oled.println(line2);
    oled.display();
    oledMessageUntil = millis() + 2500;  // revert to idle status screen after this
  }
#endif
}

namespace DisplayManager {

void begin() {
  pinMode(PIN_LED_GREEN, OUTPUT);
  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_LED_YELLOW, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  digitalWrite(PIN_LED_GREEN, LOW);
  digitalWrite(PIN_LED_RED, LOW);
  digitalWrite(PIN_LED_YELLOW, LOW);
  digitalWrite(PIN_BUZZER, LOW);

#ifdef ENABLE_OLED
  // Wire.begin() may already have been called by rtc_manager; calling
  // it again with the same pins is harmless.
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  oledOk = oled.begin(SSD1306_SWITCHCAPVCC, 0x3C);
  if (oledOk) {
    oled.clearDisplay();
    oled.setTextColor(SSD1306_WHITE);
    oled.setTextSize(1);
    oled.setCursor(0, 0);
    oled.println("KNCC RFID Terminal");
    oled.println("Starting up...");
    oled.display();
    Serial.println("[Display] OLED detected and initialized.");
  } else {
    Serial.println("[Display] OLED not detected (ENABLE_OLED is set, but no response on I2C 0x3C). Continuing without it.");
  }
#endif
}

void loop() {
  unsigned long now = millis();
  if (greenOffAt && now >= greenOffAt) { digitalWrite(PIN_LED_GREEN, LOW); greenOffAt = 0; }
  if (redOffAt && now >= redOffAt) { digitalWrite(PIN_LED_RED, LOW); redOffAt = 0; }
  if (yellowOffAt && now >= yellowOffAt) { digitalWrite(PIN_LED_YELLOW, LOW); yellowOffAt = 0; }
  if (buzzerOffAt && now >= buzzerOffAt) { digitalWrite(PIN_BUZZER, LOW); buzzerOffAt = 0; }
}

void signalAccepted(const String& rfidUid, const String& detail) {
  pulseLed(PIN_LED_GREEN, greenOffAt, 150);
  pulseBuzzer(80);
  Serial.printf("[Display] ACCEPTED  uid=%s  %s\n", rfidUid.c_str(), detail.c_str());
#ifdef ENABLE_OLED
  showMessage("Accepted", detail.length() ? detail : rfidUid);
#endif
}

void signalError(const String& message) {
  pulseLed(PIN_LED_RED, redOffAt, 400);
  pulseBuzzer(400);
  Serial.printf("[Display] ERROR  %s\n", message.c_str());
#ifdef ENABLE_OLED
  showMessage("Error", message);
#endif
}

void signalOffline(const String& rfidUid) {
  pulseLed(PIN_LED_YELLOW, yellowOffAt, 300);
  Serial.printf("[Display] OFFLINE / QUEUED  uid=%s (saved to SD, will sync later)\n", rfidUid.c_str());
#ifdef ENABLE_OLED
  showMessage("Queued", "Saved offline: " + rfidUid);
#endif
}

void signalDuplicate(const String& rfidUid) {
  // Two short flashes on the yellow LED, no buzzer — deliberately brief
  // and quiet since duplicates happen whenever a student lingers near
  // the reader and are not an error condition.
  digitalWrite(PIN_LED_YELLOW, HIGH);
  delay(80);
  digitalWrite(PIN_LED_YELLOW, LOW);
  delay(80);
  digitalWrite(PIN_LED_YELLOW, HIGH);
  delay(80);
  digitalWrite(PIN_LED_YELLOW, LOW);
  Serial.printf("[Display] DUPLICATE  uid=%s (ignored, too soon after last scan)\n", rfidUid.c_str());
#ifdef ENABLE_OLED
  showMessage("Duplicate", "Already scanned: " + rfidUid);
#endif
}

void updateStatusScreen(bool wifiOk, bool sdOk, bool rtcOk, uint32_t pendingCount) {
#ifdef ENABLE_OLED
  if (!oledOk) return;
  if (millis() < oledMessageUntil) return;  // a result message is still showing

  oled.clearDisplay();
  oled.setTextColor(SSD1306_WHITE);
  oled.setTextSize(1);
  oled.setCursor(0, 0);
  oled.println("KNCC RFID Terminal");
  oled.print("Device: ");
  oled.println(DEVICE_CODE);
  oled.drawLine(0, 18, 127, 18, SSD1306_WHITE);

  oled.setCursor(0, 24);
  oled.print("WiFi: ");
  oled.println(wifiOk ? "Connected" : "Offline");

  oled.print("SD Card: ");
  oled.println(sdOk ? "OK" : "MISSING");

  oled.print("RTC: ");
  oled.println(rtcOk ? "OK" : "MISSING");

  oled.print("Pending: ");
  oled.println(pendingCount);

  oled.display();
#else
  (void)wifiOk;
  (void)sdOk;
  (void)rtcOk;
  (void)pendingCount;
#endif
}

}  // namespace DisplayManager
