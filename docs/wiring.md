# Wiring Guide — KNCC RFID Attendance Terminal

Board: **ESP32 DevKit V1** (30-pin). All pin numbers below are the ESP32
GPIO numbers silk-printed on most DevKit V1 boards, and match
`include/pins.h` exactly — if you need to change a pin, change it there
and it takes effect everywhere.

Two buses are shared to keep the pin count sane:

- **SPI bus** (SCK/MISO/MOSI) is shared between the RC522 and the
  MicroSD module. Each device gets its **own Chip Select (CS)** pin so
  the ESP32 can address them independently on the same three wires.
- **I2C bus** (SDA/SCL) is shared between the DS3231 RTC and the
  optional OLED display. I2C is inherently multi-device by design (each
  chip has its own address: DS3231 is `0x68`, most SSD1306 OLEDs are
  `0x3C`), so no extra pins are needed for that.

Pins **0, 2, 12, 15** (boot-strapping pins) and **34–39** (input-only,
no internal pull-ups, can't drive an output) are deliberately avoided
everywhere below.

---

## 1. RC522 RFID Reader (SPI)

| RC522 pin | ESP32 pin | Notes |
|---|---|---|
| VCC | **3.3V** | ⚠️ RC522 is a 3.3V module. Do NOT power it from 5V/VIN. |
| GND | GND | |
| SDA (labeled SS/CS on some boards) | **GPIO 5** | Chip select — unique to the RC522 |
| SCK | **GPIO 18** | Shared SPI clock |
| MOSI | **GPIO 23** | Shared SPI data out |
| MISO | **GPIO 19** | Shared SPI data in |
| RST | **GPIO 27** | Reset line |
| IRQ | *not connected* | Not used by this firmware |

## 2. DS3231 RTC Module (I2C)

| DS3231 pin | ESP32 pin | Notes |
|---|---|---|
| VCC | 3.3V (or 5V — most DS3231 breakout boards accept either) | |
| GND | GND | |
| SDA | **GPIO 21** | Shared I2C data |
| SCL | **GPIO 22** | Shared I2C clock |

Keep the coin-cell battery installed in the DS3231 module at all times
— it's what lets the RTC keep accurate time through power loss. On
first boot with a fresh/dead battery the firmware will log a "power
was lost" warning and set the clock from NTP the moment Wi-Fi connects.

## 3. MicroSD Card Module (SPI)

| SD module pin | ESP32 pin | Notes |
|---|---|---|
| VCC | 5V (most breakout modules have an onboard 3.3V regulator; check yours — a few need 3.3V directly) | |
| GND | GND | |
| CS | **GPIO 4** | Chip select — unique to the SD module |
| SCK | **GPIO 18** | Shared with RC522 |
| MOSI | **GPIO 23** | Shared with RC522 |
| MISO | **GPIO 19** | Shared with RC522 |

Use a card formatted as **FAT32** (standard for any MicroSD card up to
32GB; larger cards need reformatting from exFAT to FAT32).

## 4. Status LEDs

Use a ~220–330Ω resistor in series with each LED's anode (long leg).

| LED | ESP32 pin | Meaning |
|---|---|---|
| Green | **GPIO 25** | Accepted scan |
| Red | **GPIO 26** | Invalid card / error |
| Yellow | **GPIO 32** | Offline / pending sync / duplicate |

Wiring: `GPIO → resistor → LED anode (+)`, `LED cathode (−) → GND`.

## 5. Buzzer

| Buzzer pin | ESP32 pin | Notes |
|---|---|---|
| + (signal) | **GPIO 33** | |
| − (GND) | GND | |

A small **active** buzzer (built-in oscillator) is simplest — the
firmware just drives the pin HIGH/LOW. If you use a **passive** buzzer
instead, it will still click on/off correctly but won't produce a
clean tone; swap `digitalWrite()` for `tone()`/`noTone()` in
`display_manager.cpp` if you want a true passive-buzzer tone.

## 6. Optional OLED Display (SSD1306, 128×64, I2C)

| OLED pin | ESP32 pin | Notes |
|---|---|---|
| VCC | 3.3V | |
| GND | GND | |
| SDA | **GPIO 21** | Shared with DS3231 |
| SCL | **GPIO 22** | Shared with DS3231 |

Only wire this up if you set `#define ENABLE_OLED` in `config.h`
(it's on by default in `config.example.h`) — leave it commented out
and simply don't wire the OLED if you don't want one; the firmware
detects its absence gracefully either way.

---

## Full pin summary

| Function | GPIO |
|---|---|
| SPI SCK (shared) | 18 |
| SPI MISO (shared) | 19 |
| SPI MOSI (shared) | 23 |
| RC522 CS | 5 |
| RC522 RST | 27 |
| SD CS | 4 |
| I2C SDA (shared) | 21 |
| I2C SCL (shared) | 22 |
| LED Green | 25 |
| LED Red | 26 |
| LED Yellow | 32 |
| Buzzer | 33 |

## Power notes

- Power the ESP32 from a stable 5V/2A (minimum) USB supply. RC522 +
  SD card + OLED draw current in short bursts that a weak/long USB
  cable can't keep up with, causing random resets — use a short,
  thick USB cable or a dedicated 5V wall adapter for permanent
  installs, not a laptop USB port.
- Add a 100–470µF electrolytic capacitor across 5V/GND near the SD
  card module if you see intermittent SD mount failures — a common
  fix for cheap SD breakout boards.
