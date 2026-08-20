// =====================================================================
// sd_storage.h — MicroSD-backed durable queue of scan records
//
// Records are stored as newline-delimited JSON (one JSON object per
// line) in /scans.jsonl. This module never loses a scan: a record is
// written to SD BEFORE any network attempt is made. Updating a
// record's status is done by rewriting the whole file — acceptable at
// a single school gate's daily scan volume and far simpler (and less
// failure-prone) than an in-place binary format on flaky SD hardware.
// =====================================================================
#pragma once
#include <Arduino.h>
#include <vector>
#include "scan_record.h"

namespace SdStorage {

// Mounts the SD card on PIN_SD_CS (shared SPI bus with the RC522).
// Returns true if the card is present and the log file is usable.
bool begin();

// True if the SD card was detected and mounted successfully.
bool isAvailable();

// Appends a new record with status=PENDING. Returns true on success.
// `record.id` is filled in by this function if empty.
bool appendRecord(ScanRecord& record);

// Loads every record currently in PENDING or FAILED-but-retryable
// state, in the order they were recorded (oldest first).
std::vector<ScanRecord> loadPendingRecords();

// Rewrites the on-disk log so that the records matching the given ids
// are updated in place (status/retry_count/last_error), leaving all
// other records untouched. Used after a sync attempt to persist the
// outcome. Returns true on success.
bool updateRecords(const std::vector<ScanRecord>& updated);

// Returns how many records are currently PENDING (used for heartbeat
// reporting and the yellow "pending sync" indicator).
uint32_t countPending();

}  // namespace SdStorage
