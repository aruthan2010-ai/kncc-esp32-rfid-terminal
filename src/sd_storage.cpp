// =====================================================================
// sd_storage.cpp
// =====================================================================
#include "sd_storage.h"
#include <SPI.h>
#include <SD.h>
#include <ArduinoJson.h>
#include "pins.h"
#include "config.h"

namespace {
  const char* kLogPath = "/scans.jsonl";
  const char* kTmpPath = "/scans.tmp";
  bool sdAvailable = false;
  uint32_t localCounter = 0;

  String makeRecordId() {
    // device code + boot-relative millis + monotonic counter is unique
    // enough for a single device's local queue (ids never need to be
    // globally unique — they only dedupe within this device's own SD
    // card, and the server independently guards against duplicates by
    // rfid_uid + timestamp).
    localCounter++;
    char buf[48];
    snprintf(buf, sizeof(buf), "%s-%lu-%lu", DEVICE_CODE, (unsigned long)millis(), (unsigned long)localCounter);
    return String(buf);
  }

  bool serializeRecord(const ScanRecord& r, String& outLine) {
    StaticJsonDocument<384> doc;
    doc["id"] = r.id;
    doc["device_code"] = r.device_code;
    doc["rfid_uid"] = r.rfid_uid;
    doc["scanned_at"] = r.scanned_at;
    doc["sync_status"] = syncStatusToString(r.status);
    doc["retry_count"] = r.retry_count;
    doc["last_error"] = r.last_error;
    outLine = "";
    if (serializeJson(doc, outLine) == 0) return false;
    return true;
  }

  bool parseRecord(const String& line, ScanRecord& outRecord) {
    if (line.length() == 0) return false;
    StaticJsonDocument<384> doc;
    DeserializationError err = deserializeJson(doc, line);
    if (err) return false;

    outRecord.id = doc["id"] | "";
    outRecord.device_code = doc["device_code"] | "";
    outRecord.rfid_uid = doc["rfid_uid"] | "";
    outRecord.scanned_at = doc["scanned_at"] | "";
    outRecord.status = syncStatusFromString(String((const char*)(doc["sync_status"] | "pending")));
    outRecord.retry_count = doc["retry_count"] | 0;
    outRecord.last_error = doc["last_error"] | "";
    return outRecord.id.length() > 0;
  }
}

namespace SdStorage {

bool begin() {
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI);

  if (!SD.begin(PIN_SD_CS)) {
    Serial.println("[SD] MicroSD card not detected or failed to mount. Check wiring/card.");
    Serial.println("[SD] WARNING: scans cannot be buffered offline until this is fixed.");
    sdAvailable = false;
    return false;
  }

  uint8_t cardType = SD.cardType();
  if (cardType == CARD_NONE) {
    Serial.println("[SD] No SD card inserted.");
    sdAvailable = false;
    return false;
  }

  if (!SD.exists(kLogPath)) {
    File f = SD.open(kLogPath, FILE_WRITE);
    if (!f) {
      Serial.println("[SD] Could not create scan log file.");
      sdAvailable = false;
      return false;
    }
    f.close();
    Serial.printf("[SD] Created new log file: %s\n", kLogPath);
  }

  Serial.printf("[SD] Mounted OK. %llu MB card, log file: %s\n", SD.cardSize() / (1024 * 1024), kLogPath);
  sdAvailable = true;
  return true;
}

bool isAvailable() {
  return sdAvailable;
}

bool appendRecord(ScanRecord& record) {
  if (!sdAvailable) return false;

  if (record.id.length() == 0) record.id = makeRecordId();
  record.device_code = DEVICE_CODE;

  String line;
  if (!serializeRecord(record, line)) {
    Serial.println("[SD] Failed to serialize record to JSON.");
    return false;
  }

  File f = SD.open(kLogPath, FILE_APPEND);
  if (!f) {
    Serial.println("[SD] Failed to open log file for append.");
    return false;
  }
  f.println(line);
  f.close();
  return true;
}

std::vector<ScanRecord> loadPendingRecords() {
  std::vector<ScanRecord> result;
  if (!sdAvailable) return result;

  File f = SD.open(kLogPath, FILE_READ);
  if (!f) return result;

  while (f.available()) {
    String line = f.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;

    ScanRecord rec;
    if (!parseRecord(line, rec)) continue;

    if (rec.status == SyncStatus::PENDING) {
      result.push_back(rec);
    }
  }
  f.close();
  return result;
}

bool updateRecords(const std::vector<ScanRecord>& updated) {
  if (!sdAvailable || updated.empty()) return false;

  File in = SD.open(kLogPath, FILE_READ);
  if (!in) {
    Serial.println("[SD] updateRecords: could not open log for reading.");
    return false;
  }

  if (SD.exists(kTmpPath)) SD.remove(kTmpPath);
  File out = SD.open(kTmpPath, FILE_WRITE);
  if (!out) {
    Serial.println("[SD] updateRecords: could not open temp file for writing.");
    in.close();
    return false;
  }

  while (in.available()) {
    String line = in.readStringUntil('\n');
    line.trim();
    if (line.length() == 0) continue;

    ScanRecord rec;
    if (!parseRecord(line, rec)) {
      // Preserve any line we can't parse rather than silently dropping
      // a scan due to a corrupt row.
      out.println(line);
      continue;
    }

    bool wasUpdated = false;
    for (const auto& u : updated) {
      if (u.id == rec.id) {
        rec = u;
        wasUpdated = true;
        break;
      }
    }

    String outLine;
    serializeRecord(rec, outLine);
    out.println(outLine);
    (void)wasUpdated;
  }

  in.close();
  out.close();

  SD.remove(kLogPath);
  SD.rename(kTmpPath, kLogPath);
  return true;
}

uint32_t countPending() {
  auto pending = loadPendingRecords();
  return (uint32_t)pending.size();
}

}  // namespace SdStorage
