// =====================================================================
// wifi_manager.cpp
// =====================================================================
#include "wifi_manager.h"
#include <WiFi.h>
#include "config.h"

namespace {
  bool connectedLastCheck = false;
  unsigned long lastReconnectAttempt = 0;
  const unsigned long kReconnectBackoffMs = 10000;
}

namespace WifiManager {

bool begin() {
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.persistent(false);

  Serial.printf("[WiFi] Connecting to \"%s\"...\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < WIFI_CONNECT_TIMEOUT_MS) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  connectedLastCheck = (WiFi.status() == WL_CONNECTED);
  if (connectedLastCheck) {
    Serial.printf("[WiFi] Connected. IP: %s  RSSI: %d dBm\n", WiFi.localIP().toString().c_str(), WiFi.RSSI());
  } else {
    Serial.println("[WiFi] Could not connect within timeout. Will keep retrying in the background.");
  }
  return connectedLastCheck;
}

void loop() {
  bool nowConnected = (WiFi.status() == WL_CONNECTED);

  if (nowConnected && !connectedLastCheck) {
    Serial.printf("[WiFi] Reconnected. IP: %s\n", WiFi.localIP().toString().c_str());
  }
  if (!nowConnected && connectedLastCheck) {
    Serial.println("[WiFi] Connection lost. Will attempt to reconnect.");
  }
  connectedLastCheck = nowConnected;

  if (!nowConnected) {
    unsigned long now = millis();
    if (now - lastReconnectAttempt >= kReconnectBackoffMs) {
      lastReconnectAttempt = now;
      Serial.println("[WiFi] Attempting reconnect...");
      WiFi.disconnect();
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    }
  }
}

bool isConnected() {
  return WiFi.status() == WL_CONNECTED;
}

String localIp() {
  if (!isConnected()) return "0.0.0.0";
  return WiFi.localIP().toString();
}

}  // namespace WifiManager
