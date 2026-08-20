# API Contract — ESP32 ↔ KNCC RFID Attendance System Backend

This firmware talks to five endpoints on the Next.js backend, all under
`/api/device/*`. Every request is `POST` with a JSON body and must be
sent over **HTTPS** in production. There is no session/cookie auth —
each request authenticates itself with `device_code` + `device_secret`.

> **⚠️ Field-name alignment note for the backend team**
> This firmware sends `device_code` and `scanned_at` per this hardware
> project's spec. If your deployed Next.js API routes (in the
> `kncc-rfid` web project) were built expecting `device_id` and
> `timestamp` instead, update either side so they match — the
> important thing is that **both the firmware and the backend agree
> on the same field names.** The tables below are the field names this
> firmware actually sends/expects; treat them as the contract to
> implement against.

---

## Authentication

Every request body includes:

```json
{
  "device_code": "RFID-01",
  "device_secret": "your-device-secret"
}
```

The server should reject the request with **HTTP 401** if
`device_secret` doesn't match what's configured for that device, and
**HTTP 404** if `device_code` isn't a device registered on the
**RFID Devices** page. This firmware treats both 401 and 404 the same
way: `ApiResult::DEVICE_UNKNOWN`.

`device_secret` is a per-device value configured out-of-band (in each
device's `include/config.h` and in the corresponding server-side
configuration/database row) — it is never transmitted anywhere except
in this authenticated request body over HTTPS.

---

## 1. `POST /api/device/scan`

Submitted immediately after a successful RFID read, while the device
has connectivity.

**Request**

```json
{
  "device_code": "RFID-01",
  "device_secret": "private-device-secret",
  "rfid_uid": "A1B2C3D4",
  "scanned_at": "2026-08-17T08:30:00+05:30",
  "sync_status": "synced"
}
```

| Field | Type | Notes |
|---|---|---|
| `device_code` | string | Must match a registered device |
| `device_secret` | string | Per-device secret |
| `rfid_uid` | string | Uppercase hex, no separators, e.g. `A1B2C3D4` |
| `scanned_at` | string | ISO 8601 with UTC offset, from the DS3231 (or NTP fallback) |
| `sync_status` | string | Always `"synced"` for a live (non-buffered) submission |

**Response — 200 OK**

```json
{ "result": "ok", "attendance_id": "...", "attendance_type": "entry", "status": "present", "student_id": "..." }
```

Possible `result` values on a 200 response:

| `result` | Meaning | Firmware behavior |
|---|---|---|
| `ok` | Attendance record created | Green LED + short beep, mark local record `synced` |
| `duplicate_blocked` | Server's own duplicate window also caught this tap | Treated as success (green LED), mark `synced` |
| `card_invalid` | Card unregistered, disabled, or not assigned to a student | Red LED + long beep, mark `failed` locally (not retried) |

**Error responses**

| HTTP status | Meaning | Firmware behavior |
|---|---|---|
| 400 | Malformed request body | Red LED, record stays `pending`, retried later |
| 401 | Bad `device_secret` | Red LED, `ApiResult::DEVICE_UNKNOWN` |
| 404 | Unknown `device_code` | Red LED, `ApiResult::DEVICE_UNKNOWN` |
| 5xx | Server/database error | Yellow LED (treated like offline), retried later |

---

## 2. `POST /api/device/sync`

Submitted for scans that were buffered on the MicroSD card while
offline (or that failed a live `/scan` attempt).

**Request**

```json
{
  "device_code": "RFID-01",
  "device_secret": "private-device-secret",
  "records": [
    { "rfid_uid": "A1B2C3D4", "scanned_at": "2026-08-17T08:12:41+05:30", "sync_status": "pending" },
    { "rfid_uid": "B7C8D9E0", "scanned_at": "2026-08-17T08:14:02+05:30", "sync_status": "pending" }
  ]
}
```

Firmware sends at most **25 records per batch** to keep request/response
payload sizes reasonable on constrained hardware; a device with a large
backlog sends multiple sequential batches.

**Response — 200 OK**

```json
{
  "ok": true,
  "processed": 2,
  "synced": 1,
  "failed": 1,
  "results": [
    { "rfid_uid": "A1B2C3D4", "status": "synced" },
    { "rfid_uid": "B7C8D9E0", "status": "rejected", "reason": "card_invalid" }
  ]
}
```

`results` must be returned **in the same order** as the submitted
`records` array — the firmware matches them positionally. Each item's
`status` should be one of:

| `status` | Firmware behavior |
|---|---|
| `synced` | Mark that local record `synced` |
| `rejected` | Mark that local record `failed` (not retried again) |
| anything else / missing | Treated as a transient failure; `retry_count` incremented, retried later, and marked `failed` only after `MAX_RETRY_ATTEMPTS` |

The backend **must** de-duplicate on its own — e.g. by
`(rfid_uid, scanned_at)` or an equivalent uniqueness rule — since a
device may legitimately resend a batch if it never received the
previous response (crashed/rebooted mid-sync, Wi-Fi dropped right
after sending). The firmware only marks a record `synced` after
seeing a `synced` status back for it, but a partial network failure
between "server processed it" and "device received the response" is
always possible — that's exactly why server-side idempotency matters.

---

## 3. `POST /api/device/heartbeat`

Sent every `HEARTBEAT_INTERVAL_MS` (default 30s) while online.

**Request**

```json
{
  "device_code": "RFID-01",
  "device_secret": "private-device-secret",
  "firmware_version": "1.0.0",
  "ip_address": "192.168.1.42",
  "free_heap": 187234,
  "pending_records": 3
}
```

**Response — 200 OK**: any JSON body is accepted; the firmware only
checks the HTTP status code for this endpoint. A non-2xx response is
logged but does not affect scanning — heartbeats are best-effort.

---

## 4. `POST /api/device/status`

Sent once at boot (`"online"`) and can optionally be sent right before
a planned reboot (`"offline"`), independent of the heartbeat timer —
useful so the dashboard reflects a graceful shutdown immediately
instead of waiting for a heartbeat timeout.

**Request**

```json
{
  "device_code": "RFID-01",
  "device_secret": "private-device-secret",
  "status": "online",
  "firmware_version": "1.0.0",
  "ip_address": "192.168.1.42"
}
```

`status` is always exactly `"online"` or `"offline"`.

---

## 5. `POST /api/device/register-card`

Used in card-enrollment workflows: tap a brand-new, never-seen card
and the server records its UID as `unregistered` (with no student
assigned) so a Super Admin can find and assign it from the **RFID
Cards** page. This endpoint never creates an attendance record.

**Request**

```json
{
  "device_code": "RFID-01",
  "device_secret": "private-device-secret",
  "rfid_uid": "A1B2C3D4"
}
```

**Response — 200 OK**

```json
{ "result": "registered", "card_id": "...", "rfid_uid": "A1B2C3D4", "status": "unregistered" }
```

or, if the UID is already known to the system:

```json
{ "result": "already_known", "card_status": "active", "assigned_student": { "full_name": "...", "index_number": "..." } }
```

---

## General rules the firmware relies on

- **No student data ever appears in a request from this firmware.**
  Only `device_code`, `device_secret`, `rfid_uid`, and timestamps are
  sent. The server alone decides whether a UID maps to a valid,
  enrolled student.
- **HTTPS only** in production. The firmware validates the server's
  TLS certificate when `VERIFY_SERVER_CERTIFICATE` is set to `1` in
  `config.h` (recommended for permanent installs); otherwise it
  connects without certificate validation, which still encrypts
  traffic but does not protect against a man-in-the-middle on a
  hostile network.
- **Idempotency is the server's responsibility.** The firmware does
  its best to avoid sending duplicates (local time-window guard, and
  only marking a record `synced` on explicit confirmation), but a
  request can always be retried after a dropped response — the server
  must be safe to call twice with the same `(rfid_uid, scanned_at)`.
- **Never respond with HTML/plaintext on error** — always return a
  JSON body (even for 4xx/5xx) so the firmware's error logging can
  show something meaningful in the Serial Monitor.
