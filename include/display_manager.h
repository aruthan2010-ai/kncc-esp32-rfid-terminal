// =====================================================================
// display_manager.h — Operator feedback: LEDs, buzzer, optional OLED
//
// This is the ONLY module that touches PIN_LED_*, PIN_BUZZER, and the
// OLED, so every other module just calls a named signal function
// instead of poking pins directly.
// =====================================================================
#pragma once
#include <Arduino.h>

namespace DisplayManager {

// Configures LED/buzzer pins and, if ENABLE_OLED is defined, the OLED.
void begin();

// Call every loop() iteration; handles non-blocking LED/buzzer timing
// (auto-off after their configured duration) and OLED idle screen.
void loop();

// --- Feedback signals -------------------------------------------------
// Green LED + short beep. Card accepted and the resulting attendance
// event (entry/exit, present/late) is shown if available.
void signalAccepted(const String& rfidUid, const String& detail);

// Red LED + long beep. Card invalid/disabled/unassigned, or a hard
// error occurred (server error, malformed response, etc).
void signalError(const String& message);

// Yellow LED (no buzzer). Scan was saved locally but could not reach
// the server right now — pending sync.
void signalOffline(const String& rfidUid);

// Short double-blink on the yellow LED, no buzzer. Same card tapped
// again inside the local duplicate window.
void signalDuplicate(const String& rfidUid);

// Updates the idle/status screen (OLED only) with connectivity info.
// Safe to call even if OLED is disabled or not detected (no-op then).
void updateStatusScreen(bool wifiOk, bool sdOk, bool rtcOk, uint32_t pendingCount);

}  // namespace DisplayManager
