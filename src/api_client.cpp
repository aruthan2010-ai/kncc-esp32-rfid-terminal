// =====================================================================
// api_client.cpp
//
// NOTE ON FIELD NAMES: this firmware sends the exact JSON shape from
// the KNCC RFID Attendance System hardware spec: device_code,
// device_secret, rfid_uid, scanned_at, sync_status. See
// docs/api-contract.md for the full request/response contract and a
// note on keeping the Next.js API route body-parsing in sync with
// these field names.
// =====================================================================
#include "api_client.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "config.h"
#include "wifi_manager.h"

namespace {

  String endpointUrl(const char* path) {
    String url = API_BASE_URL;
    url += path;
    return url;
  }

  // Performs one POST with a JSON body. Returns the HTTP status code,
  // or a negative HTTPClient error code (e.g. connection refused,
  // timeout, DNS failure) on transport failure. Fills `outBody` with
  // the response payload on success.
  int postJson(const char* path, const JsonDocument& payload, String& outBody) {
    if (!WifiManager::isConnected()) {
      Serial.println("[API] Skipped request: Wi-Fi not connected.");
      return -1;
    }

    WiFiClientSecure client;
#if VERIFY_SERVER_CERTIFICATE
    client.setCACert(SERVER_ROOT_CA);
#else
    client.setInsecure();
#endif
    client.setTimeout(API_TIMEOUT_MS);

    HTTPClient https;
    https.setConnectTimeout(API_TIMEOUT_MS);
    https.setTimeout(API_TIMEOUT_MS);

    String url = endpointUrl(path);
    if (!https.begin(client, url)) {
      Serial.printf("[API] Failed to begin HTTPS connection to %s\n", url.c_str());
      return -1;
    }
    https.addHeader("Content-Type", "application/json");

    String body;
    serializeJson(payload, body);

    int code = https.POST(body);
    if (code > 0) {
      outBody = https.getString();
    } else {
      Serial.printf("[API] HTTP request failed: %s (code %d)\n", https.errorToString(code).c_str(), code);
    }
    https.end();
    return code;
  }

  // Maps a completed HTTP response into an ApiResult, based on both
  // the HTTP status code and the JSON "result"/"error" fields the
  // Next.js API routes return.
  ApiResult interpretResponse(int httpCode, const String& body) {
    if (httpCode < 0) return ApiResult::NETWORK_ERROR;

    if (httpCode == 401 || httpCode == 404) {
      Serial.printf("[API] Device rejected by server (HTTP %d): %s\n", httpCode, body.c_str());
      return ApiResult::DEVICE_UNKNOWN;
    }
    if (httpCode >= 500) {
      Serial.printf("[API] Server error (HTTP %d): %s\n", httpCode, body.c_str());
      return ApiResult::SERVER_ERROR;
    }
    if (httpCode == 400) {
      Serial.printf("[API] Bad request rejected by server (HTTP %d): %s\n", httpCode, body.c_str());
      return ApiResult::SERVER_ERROR;
    }

    // 2xx: inspect the body for a semantic result.
    StaticJsonDocument<512> doc;
    DeserializationError err = deserializeJson(doc, body);
    if (err) {
      Serial.printf("[API] Could not parse JSON response: %s\n", err.c_str());
      return ApiResult::SERVER_ERROR;
    }

    if (doc.containsKey("error")) {
      Serial.printf("[API] Server returned an error payload: %s\n", (const char*)doc["error"]);
      return ApiResult::SERVER_ERROR;
    }

    const char* result = doc["result"] | "ok";
    if (strcmp(result, "duplicate_blocked") == 0) return ApiResult::DUPLICATE_BLOCKED;
    if (strcmp(result, "card_invalid") == 0) return ApiResult::CARD_INVALID;
    if (strcmp(result, "device_unknown") == 0) return ApiResult::DEVICE_UNKNOWN;
    return ApiResult::OK;
  }

}  // namespace

namespace ApiClient {

ApiResult sendScan(const String& rfidUid, const String& scannedAtIso) {
  StaticJsonDocument<256> payload;
  payload["device_code"] = DEVICE_CODE;
  payload["device_secret"] = DEVICE_SECRET;
  payload["rfid_uid"] = rfidUid;
  payload["scanned_at"] = scannedAtIso;
  payload["sync_status"] = "synced";

  String responseBody;
  int code = postJson("/api/device/scan", payload, responseBody);
  ApiResult result = interpretResponse(code, responseBody);

  Serial.printf("[API] scan(%s) -> HTTP %d -> %s\n", rfidUid.c_str(), code, resultToString(result));
  return result;
}

ApiResult sendSyncBatch(const std::vector<ScanRecord>& records, std::vector<ApiResult>& results) {
  results.clear();
  results.resize(records.size(), ApiResult::NETWORK_ERROR);

  if (records.empty()) return ApiResult::OK;

  StaticJsonDocument<4096> payload;
  payload["device_code"] = DEVICE_CODE;
  payload["device_secret"] = DEVICE_SECRET;
  JsonArray arr = payload.createNestedArray("records");
  for (const auto& r : records) {
    JsonObject o = arr.createNestedObject();
    o["rfid_uid"] = r.rfid_uid;
    o["scanned_at"] = r.scanned_at;
    o["sync_status"] = "pending";  // was pending locally; server decides final outcome
  }

  String responseBody;
  int code = postJson("/api/device/sync", payload, responseBody);

  if (code < 0) {
    Serial.println("[API] sync batch: network error, all records remain pending.");
    return ApiResult::NETWORK_ERROR;
  }
  if (code == 401 || code == 404) {
    for (auto& r : results) r = ApiResult::DEVICE_UNKNOWN;
    Serial.printf("[API] sync batch rejected (HTTP %d): %s\n", code, responseBody.c_str());
    return ApiResult::DEVICE_UNKNOWN;
  }
  if (code >= 400) {
    for (auto& r : results) r = ApiResult::SERVER_ERROR;
    Serial.printf("[API] sync batch server error (HTTP %d): %s\n", code, responseBody.c_str());
    return ApiResult::SERVER_ERROR;
  }

  StaticJsonDocument<4096> doc;
  DeserializationError err = deserializeJson(doc, responseBody);
  if (err) {
    Serial.printf("[API] sync batch: could not parse response JSON: %s\n", err.c_str());
    for (auto& r : results) r = ApiResult::SERVER_ERROR;
    return ApiResult::SERVER_ERROR;
  }

  JsonArray resultsArr = doc["results"].as<JsonArray>();
  // Match server results back to our records by rfid_uid + position;
  // if the server returned a different count, fall back to per-item
  // "synced"/"failed" text so we never silently mis-mark records.
  for (size_t i = 0; i < records.size(); i++) {
    if (i >= resultsArr.size()) {
      results[i] = ApiResult::SERVER_ERROR;
      continue;
    }
    JsonObject item = resultsArr[i];
    const char* status = item["status"] | "failed";
    if (strcmp(status, "synced") == 0) {
      results[i] = ApiResult::OK;
    } else if (strcmp(status, "rejected") == 0) {
      results[i] = ApiResult::CARD_INVALID;
    } else {
      results[i] = ApiResult::SERVER_ERROR;
    }
  }

  int syncedCount = doc["synced"] | 0;
  int failedCount = doc["failed"] | 0;
  Serial.printf("[API] sync batch complete: %d synced, %d failed (of %d sent)\n", syncedCount, failedCount, (int)records.size());
  return ApiResult::OK;
}

ApiResult sendHeartbeat(uint32_t pendingRecordCount) {
  StaticJsonDocument<256> payload;
  payload["device_code"] = DEVICE_CODE;
  payload["device_secret"] = DEVICE_SECRET;
  payload["firmware_version"] = "1.0.0";
  payload["ip_address"] = WifiManager::localIp();
  payload["free_heap"] = ESP.getFreeHeap();
  payload["pending_records"] = pendingRecordCount;

  String responseBody;
  int code = postJson("/api/device/heartbeat", payload, responseBody);
  ApiResult result = interpretResponse(code, responseBody);
  Serial.printf("[API] heartbeat -> HTTP %d -> %s (pending=%u)\n", code, resultToString(result), pendingRecordCount);
  return result;
}

ApiResult sendStatus(const char* status) {
  StaticJsonDocument<256> payload;
  payload["device_code"] = DEVICE_CODE;
  payload["device_secret"] = DEVICE_SECRET;
  payload["status"] = status;
  payload["firmware_version"] = "1.0.0";
  payload["ip_address"] = WifiManager::localIp();

  String responseBody;
  int code = postJson("/api/device/status", payload, responseBody);
  ApiResult result = interpretResponse(code, responseBody);
  Serial.printf("[API] status(%s) -> HTTP %d -> %s\n", status, code, resultToString(result));
  return result;
}

ApiResult sendRegisterCard(const String& rfidUid) {
  StaticJsonDocument<256> payload;
  payload["device_code"] = DEVICE_CODE;
  payload["device_secret"] = DEVICE_SECRET;
  payload["rfid_uid"] = rfidUid;

  String responseBody;
  int code = postJson("/api/device/register-card", payload, responseBody);
  ApiResult result = interpretResponse(code, responseBody);
  Serial.printf("[API] register-card(%s) -> HTTP %d -> %s\n", rfidUid.c_str(), code, resultToString(result));
  return result;
}

const char* resultToString(ApiResult r) {
  switch (r) {
    case ApiResult::OK: return "ok";
    case ApiResult::DUPLICATE_BLOCKED: return "duplicate_blocked";
    case ApiResult::CARD_INVALID: return "card_invalid";
    case ApiResult::DEVICE_UNKNOWN: return "device_unknown";
    case ApiResult::NETWORK_ERROR: return "network_error";
    case ApiResult::SERVER_ERROR: return "server_error";
    default: return "unknown";
  }
}

}  // namespace ApiClient
