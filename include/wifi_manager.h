// =====================================================================
// wifi_manager.h — Wi-Fi connection lifecycle with auto-reconnect
// =====================================================================
#pragma once
#include <Arduino.h>

namespace WifiManager {

// Attempts an initial connection, blocking up to WIFI_CONNECT_TIMEOUT_MS.
// Returns true if connected.
bool begin();

// Call frequently from loop(). Non-blocking. Detects a dropped
// connection and re-attempts on a backoff schedule.
void loop();

// True if currently associated with the configured AP and has an IP.
bool isConnected();

// Local IP as a string, or "0.0.0.0" if not connected.
String localIp();

}  // namespace WifiManager
