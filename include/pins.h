// =====================================================================
// pins.h — Conflict-free GPIO map for the KNCC RFID terminal
// ESP32 DevKit V1 + RC522 + DS3231 + MicroSD + LEDs + buzzer (+OLED)
//
// See docs/wiring.md for the full wiring explanation. This file only
// defines the pin numbers so every module (rfid_reader, sd_storage,
// rtc_manager, display_manager) shares one source of truth.
// =====================================================================
#pragma once

// ---------------------------------------------------------------------
// Shared SPI bus (VSPI) — used by both the RC522 and the MicroSD module.
// Each device gets its own Chip Select (CS) pin; SCK/MISO/MOSI are shared.
// ---------------------------------------------------------------------
#define PIN_SPI_SCK   18
#define PIN_SPI_MISO  19
#define PIN_SPI_MOSI  23

// RC522 RFID reader (SPI)
#define PIN_RFID_CS   5    // RC522 "SDA"/SS pin
#define PIN_RFID_RST  27

// MicroSD card module (SPI) — separate CS pin, same SCK/MISO/MOSI bus
#define PIN_SD_CS     4

// ---------------------------------------------------------------------
// Shared I2C bus — used by the DS3231 RTC and the optional OLED display.
// ---------------------------------------------------------------------
#define PIN_I2C_SDA   21
#define PIN_I2C_SCL   22

// ---------------------------------------------------------------------
// Status LEDs
// ---------------------------------------------------------------------
#define PIN_LED_GREEN  25   // accepted scan
#define PIN_LED_RED    26   // invalid / error
#define PIN_LED_YELLOW 32   // offline / pending sync

// ---------------------------------------------------------------------
// Buzzer (passive or active — driven digitally with tone()/digitalWrite())
// ---------------------------------------------------------------------
#define PIN_BUZZER     33

// Pins deliberately avoided: 0, 2, 12, 15 (strapping pins — can prevent
// boot if pulled the wrong way at power-on) and 34-39 (input-only, so
// unusable for LEDs/buzzer/CS outputs).
