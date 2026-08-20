// =====================================================================
// scan_record.h — Shared data structure for a single RFID scan event
// =====================================================================
#pragma once
#include <Arduino.h>

// Lifecycle of a record stored on the MicroSD card:
//   PENDING -> (API call attempted)
//     success -> SYNCED
//     failure -> stays PENDING, retry_count++ (until MAX_RETRY_ATTEMPTS,
//                then FAILED so it stops being retried forever)
enum class SyncStatus : uint8_t {
  PENDING = 0,
  SYNCED = 1,
  FAILED = 2
};

inline const char* syncStatusToString(SyncStatus s) {
  switch (s) {
    case SyncStatus::SYNCED: return "synced";
    case SyncStatus::FAILED: return "failed";
    case SyncStatus::PENDING:
    default: return "pending";
  }
}

inline SyncStatus syncStatusFromString(const String& s) {
  if (s == "synced") return SyncStatus::SYNCED;
  if (s == "failed") return SyncStatus::FAILED;
  return SyncStatus::PENDING;
}

struct ScanRecord {
  String id;              // unique local record id (device code + millis + counter)
  String device_code;
  String rfid_uid;
  String scanned_at;      // ISO 8601 timestamp, e.g. 2026-08-17T08:30:00+05:30
  SyncStatus status = SyncStatus::PENDING;
  uint16_t retry_count = 0;
  String last_error;      // empty if none
};
