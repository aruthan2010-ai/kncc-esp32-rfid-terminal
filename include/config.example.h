// =====================================================================
// config.example.h — Per-device configuration template
// KNCC RFID Attendance System
//
// HOW TO USE:
//   1. Copy this file to "config.h" in the same folder (include/config.h).
//   2. Fill in this specific device's real Wi-Fi credentials, device
//      code, and device secret below.
//   3. NEVER commit config.h — it is already listed in .gitignore.
//      Only config.example.h (with placeholder values) belongs in git.
//
// Every physical terminal needs its OWN config.h with its OWN
// DEVICE_CODE, DEVICE_SECRET, and DEVICE_LOCATION — do not reuse one
// device's secret on another unit.
// =====================================================================
#pragma once

// ---------------------------------------------------------------------
// Wi-Fi
// ---------------------------------------------------------------------
#define WIFI_SSID       "YOUR_WIFI_SSID"
#define WIFI_PASSWORD   "YOUR_WIFI_PASSWORD"

// How long to try a single Wi-Fi connection attempt before giving up
// and retrying later (milliseconds).
#define WIFI_CONNECT_TIMEOUT_MS   15000

// ---------------------------------------------------------------------
// Backend API
// ---------------------------------------------------------------------
// Your deployed Vercel URL, no trailing slash. Must be HTTPS in
// production — see docs/api-contract.md.
#define API_BASE_URL    "https://your-kncc-rfid-app.vercel.app"

// HTTP request timeout for a single API call (milliseconds).
#define API_TIMEOUT_MS  8000

// ---------------------------------------------------------------------
// Device identity
// ---------------------------------------------------------------------
// Must exactly match a Device ID already added on the "RFID Devices"
// page of the web dashboard (e.g. "RFID-01", "RFID-02", "RFID-03").
// This firmware does NOT auto-register devices in the database.
#define DEVICE_CODE     "RFID-01"

// A long, random, per-device secret. Generate one with, e.g.:
//   openssl rand -hex 32
// This must match the DEVICE_API_SECRET configured on the server, OR
// (if you issue distinct per-device secrets server-side) the secret
// assigned to this specific device code. Keep this out of git and out
// of any public repo, forum post, or screenshot.
#define DEVICE_SECRET   "REPLACE_WITH_YOUR_OWN_DEVICE_SECRET"

// Free-text location label, shown in Serial logs only (the dashboard
// location is set from the web UI, not from firmware).
#define DEVICE_LOCATION "Main Gate"

// ---------------------------------------------------------------------
// Time
// ---------------------------------------------------------------------
// POSIX TZ string. Sri Lanka is UTC+5:30 with no DST, hence no "M.." suffix.
#define TIMEZONE        "<+0530>-5:30"
#define NTP_SERVER      "pool.ntp.org"

// ---------------------------------------------------------------------
// Attendance behavior
// ---------------------------------------------------------------------
// Ignore a second tap of the *same* RFID UID within this many seconds
// (local, device-side duplicate guard — the server also enforces its
// own configurable duplicate window independently).
#define DUPLICATE_SCAN_WINDOW_SECONDS   10

// How often to retry any scans still marked "pending" on the SD card
// once Wi-Fi/API access is available (milliseconds).
#define SYNC_RETRY_INTERVAL_MS   60000

// How often to send a heartbeat to the server while online (milliseconds).
#define HEARTBEAT_INTERVAL_MS    30000

// Give up on an individual pending record after this many failed
// attempts and mark it "failed" (still kept on SD, visible in the
// Offline Sync page's queue after the next successful batch upload of
// its failure state — it is never silently dropped).
#define MAX_RETRY_ATTEMPTS        20

// ---------------------------------------------------------------------
// Optional OLED status display (SSD1306, 128x64, I2C)
// Comment this line out if no OLED is wired up — everything else
// still works fine, status just prints to Serial only.
// ---------------------------------------------------------------------
#define ENABLE_OLED

// ---------------------------------------------------------------------
// TLS / HTTPS
// ---------------------------------------------------------------------
// When set to 1, the firmware validates the server's TLS certificate
// against SERVER_ROOT_CA below. When 0, it connects without validating
// the certificate chain (still encrypted, but vulnerable to
// man-in-the-middle on a hostile network) — fine for bring-up/testing
// on a trusted LAN, NOT recommended for a permanent production install.
#define VERIFY_SERVER_CERTIFICATE   0

// If VERIFY_SERVER_CERTIFICATE is 1, paste your host's root CA
// certificate (PEM format) here. For Vercel-hosted domains this is
// typically the "ISRG Root X1" (Let's Encrypt) certificate.
#define SERVER_ROOT_CA \
"-----BEGIN CERTIFICATE-----\n" \
"REPLACE_WITH_YOUR_ROOT_CA_CERTIFICATE_PEM_CONTENTS\n" \
"-----END CERTIFICATE-----\n"
