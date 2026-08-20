// =====================================================================
// main.cpp — KNCC RFID Attendance Terminal
// KN/Kilinochchi Central College
//
// Overall flow per scan:
//   1. RC522 reads a UID (rfid_reader) with a local duplicate guard.
//   2. DS3231 (rtc_manager) supplies the timestamp — falling back to
//      a fresh NTP fetch if the RTC is missing, but NEVER inventing a
//      time if neither source is available (the scan is rejected
//      rather than recorded with a wrong/fake timestamp).
//   3. The record is written to MicroSD FIRST (sd_storage), so it can
//      never be lost even if the next step fails.
//   4. If Wi-Fi/API is available, the record is sent immediately
//      (api_client); otherwise it stays "pending" on the SD card and
//      is retried automatically (see trySyncPending()).
//   5. display_manager gives the operator/student instant feedback via
//      LEDs, buzzer, Serial, and an optional OLED.
//
// IMPORTANT: this file expects "include/config.h" to exist. Copy
// include/config.example.h to include/config.h and fill in your real
// Wi-Fi/API/device values before building — see README.md.
// =====================================================================
#include <Arduino.h>
#include <vector>
#include <algorithm>

#include "config.h"
#include "pins.h"
#include "scan_record.h"
#include "wifi_manager.h"
#include "rfid_reader.h"
#include "rtc_manager.h"
#include "sd_storage.h"
#include "api_client.h"
#include "display_manager.h"

namespace {
  bool sdOk = false;
  bool rtcOk = false;
  bool rfidOk = false;

  unsigned long lastHeartbeatAt = 0;
  unsigned long lastSyncRetryAt = 0;
  unsigned long lastNtpSyncAt = 0;
  unsigned long lastStatusScreenAt = 0;
  unsigned long lastHealthCheckAt = 0;

  // Tracks how long the device has been in a degraded state, to decide
  // whether a safe self-restart is warranted (see checkDeviceHealth()).
  unsigned long degradedSinceMillis = 0;

  const unsigned long kNtpResyncIntervalMs = 6UL * 60UL * 60UL * 1000UL;  // 6 hours
  const unsigned long kStatusScreenIntervalMs = 1000UL;
  const unsigned long kHealthCheckIntervalMs = 5000UL;
  const unsigned long kMaxDegradedMsBeforeRestart = 30UL * 60UL * 1000UL;  // 30 min
  const uint32_t kMinFreeHeapBytes = 12000;  // below this, memory is dangerously low
  const size_t kSyncBatchSize = 25;

  void printBanner() {
    Serial.println();
    Serial.println("=====================================================");
    Serial.println(" KNCC RFID Attendance Terminal");
    Serial.println(" KN/Kilinochchi Central College");
    Serial.printf(" Device: %s  (%s)\n", DEVICE_CODE, DEVICE_LOCATION);
    Serial.println("=====================================================");

    if (String(DEVICE_SECRET) == "REPLACE_WITH_YOUR_OWN_DEVICE_SECRET") {
      Serial.println("[Config] WARNING: DEVICE_SECRET is still the placeholder value.");
      Serial.println("[Config] The server will reject every request until this is changed.");
    }
  }

  // Returns an ISO 8601 timestamp for "now", preferring the DS3231.
  // Falls back to a one-shot NTP fetch if the RTC is unavailable.
  // Returns an empty string if neither source can supply a trustworthy
  // time — callers must NOT record a scan in that case.
  String getTrustedTimestamp() {
    if (RtcManager::isAvailable()) {
      return RtcManager::nowIso8601();
    }
    if (WifiManager::isConnected()) {
      Serial.println("[Time] RTC unavailable, attempting one-shot NTP fetch as fallback...");
      if (RtcManager::syncFromNtp() && RtcManager::isAvailable()) {
        return RtcManager::nowIso8601();
      }
    }
    return "";
  }

  void persistUpdate(ScanRecord& rec) {
    if (!sdOk) return;
    std::vector<ScanRecord> updates{rec};
    SdStorage::updateRecords(updates);
  }

  void handleScan(const String& uid) {
    String timestamp = getTrustedTimestamp();
    if (timestamp.length() == 0) {
      DisplayManager::signalError("No trusted time source (RTC + NTP both unavailable). Scan NOT recorded.");
      return;
    }

    ScanRecord rec;
    rec.rfid_uid = uid;
    rec.device_code = DEVICE_CODE;
    rec.scanned_at = timestamp;
    rec.status = SyncStatus::PENDING;

    bool saved = sdOk && SdStorage::appendRecord(rec);
    if (!saved) {
      Serial.println("[Main] WARNING: could not durably save this scan to SD (card missing/full/error).");
    }

    if (!WifiManager::isConnected()) {
      DisplayManager::signalOffline(uid);
      return;
    }

    ApiResult result = ApiClient::sendScan(uid, timestamp);

    switch (result) {
      case ApiResult::OK:
        DisplayManager::signalAccepted(uid, "Attendance recorded");
        if (saved) { rec.status = SyncStatus::SYNCED; rec.last_error = ""; persistUpdate(rec); }
        break;

      case ApiResult::DUPLICATE_BLOCKED:
        DisplayManager::signalAccepted(uid, "Already recorded (duplicate)");
        if (saved) { rec.status = SyncStatus::SYNCED; rec.last_error = ""; persistUpdate(rec); }
        break;

      case ApiResult::CARD_INVALID:
        DisplayManager::signalError("Card not recognized, unassigned, or disabled");
        if (saved) { rec.status = SyncStatus::FAILED; rec.last_error = "card_invalid"; persistUpdate(rec); }
        break;

      case ApiResult::DEVICE_UNKNOWN:
        DisplayManager::signalError("This device is not registered on the server");
        if (saved) { rec.retry_count++; rec.last_error = "device_unknown"; persistUpdate(rec); }
        break;

      case ApiResult::NETWORK_ERROR:
      case ApiResult::SERVER_ERROR:
      default:
        DisplayManager::signalOffline(uid);
        if (saved) { rec.retry_count++; rec.last_error = ApiClient::resultToString(result); persistUpdate(rec); }
        break;
    }
  }

  // Retries every PENDING record on the SD card, in small batches, via
  // POST /api/device/sync. Safe to call often — it is a no-op when
  // there is nothing pending or when Wi-Fi is down.
  void trySyncPending() {
    if (!sdOk || !WifiManager::isConnected()) return;

    std::vector<ScanRecord> pending = SdStorage::loadPendingRecords();
    if (pending.empty()) return;

    Serial.printf("[Sync] %d pending record(s) on SD. Attempting upload...\n", (int)pending.size());

    for (size_t offset = 0; offset < pending.size(); offset += kSyncBatchSize) {
      size_t end = std::min(offset + kSyncBatchSize, pending.size());
      std::vector<ScanRecord> batch(pending.begin() + offset, pending.begin() + end);
      std::vector<ApiResult> results;

      ApiResult overall = ApiClient::sendSyncBatch(batch, results);
      if (overall == ApiResult::NETWORK_ERROR) {
        Serial.println("[Sync] Network error mid-batch — will retry on the next cycle.");
        break;
      }

      std::vector<ScanRecord> updates;
      updates.reserve(batch.size());
      for (size_t i = 0; i < batch.size(); i++) {
        ScanRecord rec = batch[i];
        ApiResult r = (i < results.size()) ? results[i] : ApiResult::SERVER_ERROR;

        if (r == ApiResult::OK) {
          rec.status = SyncStatus::SYNCED;
          rec.last_error = "";
        } else if (r == ApiResult::CARD_INVALID) {
          rec.status = SyncStatus::FAILED;
          rec.last_error = "card_invalid";
        } else {
          rec.retry_count++;
          rec.last_error = ApiClient::resultToString(r);
          if (rec.retry_count >= MAX_RETRY_ATTEMPTS) {
            rec.status = SyncStatus::FAILED;
            Serial.printf("[Sync] Record %s exceeded max retry attempts, marking failed.\n", rec.id.c_str());
          }
        }
        updates.push_back(rec);
      }
      SdStorage::updateRecords(updates);
    }
  }

  // Restarts the device if it has been in a badly degraded state (no
  // SD AND no RTC AND no Wi-Fi, or critically low memory) for too
  // long, since a fresh boot is often the safest recovery for
  // embedded hardware glitches that this firmware cannot fix in
  // software (e.g. a wedged SPI/I2C peripheral).
  void checkDeviceHealth() {
    uint32_t freeHeap = ESP.getFreeHeap();
    if (freeHeap < kMinFreeHeapBytes) {
      Serial.printf("[Health] CRITICAL: free heap is only %u bytes. Restarting to recover.\n", freeHeap);
      delay(200);
      ESP.restart();
    }

    bool severelyDegraded = !sdOk && !rtcOk && !WifiManager::isConnected();
    if (severelyDegraded) {
      if (degradedSinceMillis == 0) degradedSinceMillis = millis();
      if (millis() - degradedSinceMillis > kMaxDegradedMsBeforeRestart) {
        Serial.println("[Health] Device has had no SD, no RTC, and no Wi-Fi for 30+ minutes. Restarting.");
        delay(200);
        ESP.restart();
      }
    } else {
      degradedSinceMillis = 0;
    }
  }
}  // namespace

void setup() {
  Serial.begin(115200);
  delay(300);  // let the USB-serial bridge settle
  printBanner();

  DisplayManager::begin();

  sdOk = SdStorage::begin();
  rtcOk = RtcManager::begin();
  rfidOk = RfidReader::begin();

  bool wifiOk = WifiManager::begin();
  if (wifiOk) {
    RtcManager::syncFromNtp();
    lastNtpSyncAt = millis();
    ApiClient::sendStatus("online");
  }

  if (!rfidOk) {
    Serial.println("[Main] RFID reader not detected at boot — will keep retrying reads; check wiring if this persists.");
  }

  Serial.println("[Main] Setup complete. Entering main loop.");
  Serial.println("-----------------------------------------------------");
}

void loop() {
  WifiManager::loop();
  DisplayManager::loop();

  bool wifiOk = WifiManager::isConnected();
  unsigned long now = millis();

  // Periodic RTC correction from NTP, keeps long-running deployments
  // accurate even though the DS3231 already free-runs quite well.
  if (wifiOk && (now - lastNtpSyncAt >= kNtpResyncIntervalMs)) {
    lastNtpSyncAt = now;
    RtcManager::syncFromNtp();
  }

  // Heartbeat so the dashboard can show this device as online/offline
  // without waiting for the next scan.
  if (wifiOk && (now - lastHeartbeatAt >= HEARTBEAT_INTERVAL_MS)) {
    lastHeartbeatAt = now;
    ApiClient::sendHeartbeat(sdOk ? SdStorage::countPending() : 0);
  }

  // Flush anything still queued on the SD card.
  if (wifiOk && (now - lastSyncRetryAt >= SYNC_RETRY_INTERVAL_MS)) {
    lastSyncRetryAt = now;
    trySyncPending();
  }

  // Idle status screen (OLED only; no-op otherwise).
  if (now - lastStatusScreenAt >= kStatusScreenIntervalMs) {
    lastStatusScreenAt = now;
    DisplayManager::updateStatusScreen(wifiOk, sdOk, rtcOk, sdOk ? SdStorage::countPending() : 0);
  }

  if (now - lastHealthCheckAt >= kHealthCheckIntervalMs) {
    lastHealthCheckAt = now;
    checkDeviceHealth();
  }

  // Poll the RFID reader every loop iteration (this call is fast/non-
  // blocking when no card is present).
  if (rfidOk) {
    String uid;
    if (RfidReader::poll(uid)) {
      handleScan(uid);
    } else if (RfidReader::wasLastScanDuplicate()) {
      // poll() still fills `uid` on the duplicate path (see rfid_reader.cpp).
      DisplayManager::signalDuplicate(uid);
    }
  }
}
