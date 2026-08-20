// =====================================================================
// rtc_manager.cpp
// =====================================================================
#include "rtc_manager.h"
#include <Wire.h>
#include <RTClib.h>
#include <time.h>
#include "pins.h"
#include "config.h"
#include "wifi_manager.h"

namespace {
  RTC_DS3231 rtc;
  bool available = false;

  // Formats a DateTime as ISO 8601 with the configured fixed UTC
  // offset. DS3231 has no timezone concept of its own, so we always
  // store/interpret it as local time per TIMEZONE and just append the
  // offset string for clarity to the API.
  String formatIso8601(const DateTime& dt) {
    char buf[40];
    snprintf(buf, sizeof(buf), "%04d-%02d-%02dT%02d:%02d:%02d%s",
             dt.year(), dt.month(), dt.day(),
             dt.hour(), dt.minute(), dt.second(),
             "+05:30");  // matches TIMEZONE in config.h (UTC+5:30, no DST)
    return String(buf);
  }
}

namespace RtcManager {

bool begin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);

  if (!rtc.begin()) {
    Serial.println("[RTC] DS3231 not detected on I2C bus. Check wiring/address.");
    available = false;
    return false;
  }

  available = true;

  if (rtc.lostPower()) {
    Serial.println("[RTC] DS3231 reports power was lost (backup battery low/missing).");
    Serial.println("[RTC] Time is unset until the first successful NTP sync over Wi-Fi.");
  } else {
    Serial.printf("[RTC] DS3231 detected. Current time: %s\n", nowIso8601().c_str());
  }

  return true;
}

bool isAvailable() {
  return available;
}

String nowIso8601() {
  if (!available) return "";
  DateTime now = rtc.now();
  return formatIso8601(now);
}

bool syncFromNtp() {
  if (!WifiManager::isConnected()) {
    return false;
  }

  Serial.printf("[RTC] Syncing time from NTP server \"%s\"...\n", NTP_SERVER);
  configTzTime(TIMEZONE, NTP_SERVER);

  struct tm timeinfo;
  // Give NTP a few seconds to respond.
  if (!getLocalTime(&timeinfo, 8000)) {
    Serial.println("[RTC] NTP sync failed (no response in time).");
    return false;
  }

  if (available) {
    rtc.adjust(DateTime(
        timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
        timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec));
    Serial.printf("[RTC] NTP sync OK. DS3231 updated to: %s\n", nowIso8601().c_str());
  } else {
    Serial.println("[RTC] NTP sync OK, but DS3231 is unavailable so it could not be written.");
  }
  return true;
}

}  // namespace RtcManager
