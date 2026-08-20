# KNCC RFID Attendance Terminal — ESP32 Firmware

Hardware terminal firmware for the **KNCC RFID Attendance System**
(KN/Kilinochchi Central College). Each unit reads a student's RFID
card, timestamps the tap from a battery-backed real-time clock, saves
it durably to a MicroSD card, and reports it to the web backend —
working seamlessly through Wi-Fi outages by queuing scans offline and
syncing them automatically once connectivity returns.

This firmware never stores or transmits student data — only a card's
raw UID, this device's identity, and a timestamp. The web backend
alone decides whether a UID belongs to an enrolled, active student.

---

## 1. Required hardware

| Component | Notes |
|---|---|
| ESP32 DevKit V1 (30-pin) | Any common clone works |
| RC522 RFID reader module | 13.56MHz, SPI, **3.3V only** |
| DS3231 RTC module | I2C, with a CR2032 backup battery installed |
| MicroSD card module | SPI, plus a MicroSD card formatted FAT32 (≤32GB recommended) |
| Green, red, and yellow LEDs | + 3× ~220–330Ω resistors |
| Buzzer | Small active buzzer is simplest |
| *(Optional)* SSD1306 128×64 OLED | I2C, address `0x3C` |
| 5V/2A USB power supply | Weak power is the #1 cause of flaky SD/RFID behavior |

See **[docs/wiring.md](docs/wiring.md)** for the exact, conflict-free
pin-by-pin wiring diagram.

---

## 2. Install PlatformIO

This project uses **PlatformIO**, not the classic Arduino IDE, because
it manages library versions and board settings for you via
`platformio.ini`.

- **Easiest:** install the free [PlatformIO IDE extension for VS
  Code](https://platformio.org/platformio-ide) — open this folder in
  VS Code afterward and PlatformIO will detect `platformio.ini`
  automatically.
- **CLI only:** `pip install platformio`, then run `pio` commands from
  this folder.

*(If you strongly prefer the classic Arduino IDE: install the ESP32
board package, then install the libraries listed under `lib_deps` in
`platformio.ini` manually via Library Manager, and open `src/main.cpp`
as a sketch — but PlatformIO is the supported/tested path.)*

---

## 3. Configure this device

1. Copy the config template:
   ```bash
   cp include/config.example.h include/config.h
   ```
   `include/config.h` is already listed in `.gitignore` — it will
   never be committed.
2. Open `include/config.h` and fill in **real values for this specific
   physical unit**:
   - `WIFI_SSID` / `WIFI_PASSWORD` — the network this terminal will use
   - `API_BASE_URL` — your deployed Vercel URL, no trailing slash
   - `DEVICE_CODE` — must exactly match a device already added on the
     web dashboard's **RFID Devices** page (e.g. `"RFID-01"`)
   - `DEVICE_SECRET` — a long random value (`openssl rand -hex 32`)
     that matches what your backend expects for this device
   - `DEVICE_LOCATION` — free-text label, shown in Serial logs only
   - `TIMEZONE` / `NTP_SERVER` — defaults are correct for Sri Lanka
     (`UTC+5:30`, no DST) and rarely need changing

   **Every physical terminal needs its own `config.h`** with its own
   Wi-Fi credentials, device code, and device secret — never flash the
   same secret onto two different units.

3. If you have an OLED wired up, leave `#define ENABLE_OLED` as-is; if
   not, either remove that line or simply don't wire an OLED — the
   firmware detects its absence at boot and continues normally either
   way.

---

## 4. Register this device in the web dashboard

**Before** you power on the terminal for the first time, log into the
web dashboard as a Super Admin and add the device from the
**RFID Devices** page with a **Device ID that exactly matches
`DEVICE_CODE`** in this firmware (e.g. `RFID-01`, `RFID-02`,
`RFID-03`). The firmware does **not** self-register — a device whose
code isn't already known to the backend will have every request
rejected with `device_unknown`.

Also make sure the backend's understanding of `DEVICE_SECRET` for this
device code matches what you put in `config.h` — see
[docs/api-contract.md](docs/api-contract.md) for the exact
authentication contract.

---

## 5. Build and upload

With the ESP32 connected via USB:

```bash
# Build only
pio run

# Build and flash
pio run --target upload

# Flash and immediately open the Serial Monitor
pio run --target upload && pio device monitor
```

In VS Code with the PlatformIO extension, the same actions are
available from the PlatformIO sidebar (checkmark = build, arrow =
upload, plug icon = Serial Monitor).

If upload fails with a timeout, hold the **BOOT** button on the board
while upload starts (some clone boards need this), or lower
`upload_speed` in `platformio.ini` (e.g. to `115200`).

---

## 6. Test RFID scans

1. Open the Serial Monitor at **115200 baud**.
2. On boot you should see the RC522, DS3231, and SD card each report
   as detected, followed by a Wi-Fi connection log.
3. Tap a card on the RC522. You should see, in order:
   - `[RFID] Card read: <UID>`
   - `[SD] ...` (record saved)
   - `[API] scan(<UID>) -> HTTP 200 -> ok` (or `card_invalid` if the
     card isn't registered/assigned to a student yet)
   - The **green LED** blinks with a short beep on success, or the
     **red LED** with a long beep if the card was rejected
4. Tap the **same card again immediately** — you should see a
   duplicate-ignored log and a quick double-flash of the yellow LED,
   with no new record created (this is the local
   `DUPLICATE_SCAN_WINDOW_SECONDS` guard; the server enforces its own
   window too).
5. Check the **Live Attendance** page on the web dashboard — an
   accepted scan should appear there in real time.

---

## 7. How offline MicroSD synchronization works

1. Every scan is written to `/scans.jsonl` on the SD card **before**
   any network request is attempted — so a scan is never lost even if
   the device is completely offline or crashes mid-request.
2. If Wi-Fi/API is reachable, the firmware tries to send the scan
   immediately. On success, that record is marked `synced` on disk.
3. If Wi-Fi is down (or the API call fails for any reason), the record
   stays `pending`.
4. Every `SYNC_RETRY_INTERVAL_MS` (default 60s) while online, the
   firmware gathers all `pending` records and uploads them in batches
   of 25 via `POST /api/device/sync`.
5. Each record tracks `retry_count` and `last_error`; after
   `MAX_RETRY_ATTEMPTS` (default 20) consecutive failures a record is
   marked `failed` so it stops being retried forever, but it is
   **never deleted** from the SD card — you always have a full local
   audit trail.
6. The backend is expected to de-duplicate safely, since a device may
   legitimately resend a batch if it never received a previous
   response (see [docs/api-contract.md](docs/api-contract.md)).

---

## 8. Viewing Serial Monitor logs

```bash
pio device monitor
```

or, in VS Code, click the plug icon in the PlatformIO status bar.
Every module prefixes its logs so you can filter quickly, e.g.:

```
[WiFi] Connected. IP: 192.168.1.42  RSSI: -54 dBm
[RTC] DS3231 detected. Current time: 2026-08-17T08:12:03+05:30
[SD] Mounted OK. 7580 MB card, log file: /scans.jsonl
[RFID] Card read: A1B2C3D4
[API] scan(A1B2C3D4) -> HTTP 200 -> ok
[Display] ACCEPTED  uid=A1B2C3D4  Attendance recorded
```

`monitor_filters = esp32_exception_decoder, time` in `platformio.ini`
also decodes crash backtraces into readable file/line info and
timestamps every log line, if the device ever does crash.

---

## 9. Troubleshooting

| Symptom | Likely cause / fix |
|---|---|
| `[RFID] RC522 not detected` | Check 3.3V power (not 5V!), and the SDA/SCK/MOSI/MISO/RST wiring against `docs/wiring.md` |
| `[SD] MicroSD card not detected or failed to mount` | Card not FAT32-formatted, seated poorly, or the module needs 5V not 3.3V (check your specific module) |
| `[RTC] DS3231 not detected` | Check I2C wiring/address; try a different DS3231 breakout — some clones have address `0x57` for onboard EEPROM but the RTC itself should still be `0x68` |
| `[RTC] ... reports power was lost` | Backup coin cell is dead/missing — replace it. Time will self-correct via NTP once Wi-Fi connects, but will drift/reset on every power-cycle until the battery is fixed |
| Wi-Fi never connects | Double-check `WIFI_SSID`/`WIFI_PASSWORD` in `config.h`; ESP32 only supports 2.4GHz networks, not 5GHz |
| `[API] ... -> HTTP 401` / `device_unknown` | `DEVICE_SECRET` in `config.h` doesn't match the backend, or `DEVICE_CODE` isn't registered on the RFID Devices page yet |
| `[API] ... -> HTTP 404` | `DEVICE_CODE` doesn't match any device on the dashboard — check for typos/casing |
| Scans accepted locally but never appear on the dashboard | Check `API_BASE_URL` has no typo/trailing slash, and that your Vercel deployment is actually reachable (`curl` the URL from another machine) |
| Card always shows `card_invalid` | The RFID UID hasn't been assigned to a student yet — assign it from the **RFID Cards** page (or use the enrollment endpoint) |
| Device restarts unexpectedly | Check Serial Monitor right before the reset — could be the low-memory or "severely degraded" safety restart (see `checkDeviceHealth()` in `main.cpp`); also check USB power quality |
| Buzzer silent but LEDs work | Confirm buzzer wiring/polarity; a passive buzzer needs `tone()`/`noTone()` instead of `digitalWrite()` — see the note in `docs/wiring.md` §5 |
| OLED blank | Confirm `#define ENABLE_OLED` is set in `config.h` and the I2C address is `0x3C` (some modules ship as `0x3D`) |

---

## Project structure

```
kncc-esp32-rfid-terminal/
  platformio.ini              Board, framework, and library configuration
  include/
    config.example.h          Template — copy to config.h, fill in real values
    pins.h                    Single source of truth for every GPIO assignment
    scan_record.h             Shared ScanRecord struct + SyncStatus enum
    wifi_manager.h / .cpp*    Wi-Fi connect + auto-reconnect
    rfid_reader.h / .cpp*     RC522 driver + local duplicate-scan guard
    rtc_manager.h / .cpp*     DS3231 driver + NTP fallback/correction
    sd_storage.h / .cpp*      Durable JSONL scan queue on MicroSD
    api_client.h / .cpp*      HTTPS calls to all 5 backend endpoints
    display_manager.h / .cpp* LEDs, buzzer, optional OLED
  src/
    main.cpp                  Orchestrates every module (setup/loop)
    *.cpp files live here; their matching .h files live in include/
  docs/
    wiring.md                 Full pin-by-pin wiring guide
    api-contract.md            Exact request/response JSON for every endpoint
```

---

## Security checklist before deploying

- [ ] `include/config.h` is **not** committed (verify with `git status`)
- [ ] Each physical device has its own unique `DEVICE_SECRET`
- [ ] `API_BASE_URL` points to an **HTTPS** Vercel URL
- [ ] `VERIFY_SERVER_CERTIFICATE` is set to `1` for permanent
      installs, with a real root CA in `SERVER_ROOT_CA`
- [ ] No Supabase keys of any kind appear anywhere in this firmware —
      the ESP32 only ever talks to your Next.js API routes, never
      directly to Supabase
