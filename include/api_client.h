// =====================================================================
// api_client.h — HTTPS client for the KNCC RFID Attendance backend
//
// Every function here talks to one of the /api/device/* endpoints
// documented in docs/api-contract.md. Nothing but device-level data
// (device code, device secret, RFID UID, timestamps) ever leaves this
// firmware — no student data is ever known to or sent by the device.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <vector>
#include "scan_record.h"

// Outcome of a single API call, used by main.cpp to decide LED/buzzer
// feedback and whether to mark a record synced.
enum class ApiResult : uint8_t {
  OK,                 // 2xx with a body the firmware understood
  DUPLICATE_BLOCKED,   // server recognized this as a duplicate — treat as success
  CARD_INVALID,        // server rejected the card (unregistered/disabled/unassigned)
  DEVICE_UNKNOWN,       // device_code not recognized/authorized by the server
  NETWORK_ERROR,        // no Wi-Fi, DNS failure, connect timeout, etc.
  SERVER_ERROR          // 5xx, malformed JSON, or unexpected response shape
};

namespace ApiClient {

// POST /api/device/scan — submit one live scan.
ApiResult sendScan(const String& rfidUid, const String& scannedAtIso);

// POST /api/device/sync — submit a batch of previously-buffered scans.
// On return, `results` is filled with one ApiResult per input record,
// in the same order, so the caller can mark each one synced/failed.
ApiResult sendSyncBatch(const std::vector<ScanRecord>& records, std::vector<ApiResult>& results);

// POST /api/device/heartbeat — periodic liveness + diagnostics ping.
ApiResult sendHeartbeat(uint32_t pendingRecordCount);

// POST /api/device/status — explicit online/offline announcement,
// e.g. right after boot or just before a controlled restart.
ApiResult sendStatus(const char* status);

// POST /api/device/register-card — "enrollment mode" tap of a brand
// new card, so it appears as unregistered on the RFID Cards page.
ApiResult sendRegisterCard(const String& rfidUid);

// Human-readable name for logging.
const char* resultToString(ApiResult r);

}  // namespace ApiClient
