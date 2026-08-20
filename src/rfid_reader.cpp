// =====================================================================
// rfid_reader.cpp
// =====================================================================
#include "rfid_reader.h"
#include <SPI.h>
#include <MFRC522.h>
#include "pins.h"
#include "config.h"

namespace {
  MFRC522 mfrc522(PIN_RFID_CS, PIN_RFID_RST);

  String lastUid = "";
  unsigned long lastScanMillis = 0;
  bool lastPollWasDuplicate = false;

  String uidToHex(const MFRC522::Uid& uid) {
    String out;
    out.reserve(uid.size * 2);
    for (byte i = 0; i < uid.size; i++) {
      if (uid.uidByte[i] < 0x10) out += '0';
      out += String(uid.uidByte[i], HEX);
    }
    out.toUpperCase();
    return out;
  }
}

namespace RfidReader {

bool begin() {
  // SPI.begin() is shared across RC522 + SD; safe to call once here.
  // If sd_storage.begin() already called it, this is a harmless no-op
  // re-init with the same pins.
  SPI.begin(PIN_SPI_SCK, PIN_SPI_MISO, PIN_SPI_MOSI);
  mfrc522.PCD_Init();
  delay(50);

  byte version = mfrc522.PCD_ReadRegister(MFRC522::VersionReg);
  if (version == 0x00 || version == 0xFF) {
    Serial.println("[RFID] RC522 not detected (bad version register). Check wiring.");
    return false;
  }
  Serial.printf("[RFID] RC522 detected. Firmware version register: 0x%02X\n", version);
  return true;
}

bool poll(String& outUid) {
  lastPollWasDuplicate = false;

  if (!mfrc522.PICC_IsNewCardPresent() || !mfrc522.PICC_ReadCardSerial()) {
    return false;
  }

  String uid = uidToHex(mfrc522.uid);
  unsigned long now = millis();

  bool isDuplicate = (uid == lastUid) &&
                      (now - lastScanMillis < (unsigned long)DUPLICATE_SCAN_WINDOW_SECONDS * 1000UL);

  mfrc522.PICC_HaltA();
  mfrc522.PCD_StopCrypto1();

  if (isDuplicate) {
    lastPollWasDuplicate = true;
    outUid = uid;
    Serial.printf("[RFID] Duplicate scan ignored locally: %s (within %ds window)\n", uid.c_str(), DUPLICATE_SCAN_WINDOW_SECONDS);
    return false;
  }

  lastUid = uid;
  lastScanMillis = now;
  outUid = uid;
  Serial.printf("[RFID] Card read: %s\n", uid.c_str());
  return true;
}

bool wasLastScanDuplicate() {
  return lastPollWasDuplicate;
}

}  // namespace RfidReader
