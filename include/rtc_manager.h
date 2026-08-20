// =====================================================================
// rtc_manager.h — DS3231 RTC wrapper + periodic NTP correction
// =====================================================================
#pragma once
#include <Arduino.h>

namespace RtcManager {

// Initializes I2C (shared with the optional OLED) and the DS3231.
// Returns true if the RTC is present and responding. If the RTC lost
// power (e.g. first boot with a fresh coin cell), it is NOT
// auto-set to compile time — call syncFromNtp() once Wi-Fi is up so
// every device gets its time from the same trusted source instead of
// the programmer's laptop clock.
bool begin();

// True if the DS3231 was detected on the I2C bus.
bool isAvailable();

// Returns the current time formatted as an ISO 8601 string with the
// configured TIMEZONE offset, e.g. "2026-08-17T08:30:00+05:30".
// Returns an empty string if the RTC is not available.
String nowIso8601();

// If Wi-Fi is connected, fetches time from NTP_SERVER and writes it
// into the DS3231. Safe to call periodically; it is a no-op if Wi-Fi
// is down. Returns true on a successful sync.
bool syncFromNtp();

}  // namespace RtcManager
