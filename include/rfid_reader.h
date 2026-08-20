// =====================================================================
// rfid_reader.h — RC522 RFID reader wrapper with local duplicate guard
// =====================================================================
#pragma once
#include <Arduino.h>

namespace RfidReader {

// Initializes the SPI bus (shared with the SD module) and the RC522.
// Returns true if the reader responds with a sane version register.
bool begin();

// Polls the RC522 for a new card. If a new UID is present AND it is
// not a duplicate of the last UID within DUPLICATE_SCAN_WINDOW_SECONDS,
// writes the UID (uppercase hex, no separators, e.g. "A1B2C3D4") into
// `outUid` and returns true. Otherwise returns false (including for
// the duplicate case — call wasLastScanDuplicate() to distinguish "no
// card present" from "same card tapped again too soon").
bool poll(String& outUid);

// True only immediately after poll() returned false because the same
// UID was re-tapped inside the duplicate window.
bool wasLastScanDuplicate();

}  // namespace RfidReader
