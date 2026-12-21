#pragma once
// JUZIPi SD PRO, ESP32-C2 (ESP8684H) revision: the seller firmware answers "SDC2 V1.2.x", env:juzipi_sdc2.
// No USB serial (power only), so a broken image is a brick: docs/adr/0011-sdc2-stock-slot-and-fs.md.
// Pins: SCLK 1, MOSI 2, DC 0, RST 3, backlight 5 (active LOW), no CS; ST7789 240x240, SPI mode 3. Sources:
// andrewng77/sdc2-desk-clock docs/DEVICE-FACTS.md ("Pins", confirmed on a device 2026-12-04) and giovi321/smalltv-mod
// src/board_esp32c2.h (SMALLTV_C2_SDC2). Crystal 26 MHz, flash 4 MB DIO (DEVICE-FACTS.md, platformio.ini sdkconfig).
// Flash: the seller's partition table stays (partitions.csv here is a copy, only for the build): app0 0x10000 and
// app1 0xD0000 (0xC0000 each) are A/B slots, app0 the seller's until our first own update overwrites it; our LittleFS =
// the whole "spiffs" partition 0x190000-0x3FFFFF (2,555,904 B), shared with the seller's files (ADR-0011).
// Settings are files in it (FileSector, board.cpp).
#include "board_api.h"
#include "file_sector.h"
namespace board {
struct Display : DisplayDefaults {
  static constexpr int8_t kCS = -1;    // no CS line
  static constexpr uint8_t kRST = 3;   // overrides the default 2
  static constexpr int8_t kSCLK = 1, kMOSI = 2;   // ESP32: SPI on any pins (the GPIO matrix)
};
extern FileSector settingsA, settingsB;   // H2: files in the FS (board.cpp)
static constexpr SettingsReady kSettingsReady = SettingsReady::AfterFsMount;
static constexpr bool kFsFormatOk = false;   // the volume is still the seller's, shared; formatting would be allowed now, not done (ADR-0011)
// The seller's /update_ota takes about 0xBE000 (sdc2-desk-clock DEVICE-FACTS.md, a reference value; 765,728 B was
// accepted on a device). Below the app slot 0xC0000. Our own POST /update takes the same: the one install through the
// seller firmware must fit it too, and one cap keeps both paths.
static constexpr uint32_t kBinMax = 778240;
}  // namespace board
