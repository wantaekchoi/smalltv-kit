#pragma once
// JUZIPi-tech SD Pro, sold as Smart Weather Clock (seller image SDPro_V1.0.6, device shows
// "SD V1.1.7"), env:juzipi_sdpro.
// From the image's TFT_eSPI init (static disassembly, not run): pinMode/digitalWrite on 15 (CS),
// 0 (DC), 2 (RST pulse 5/20/150 ms); setup() drives 5 HIGH before tft.init (BL dark = active LOW);
// init table SLPOUT, COLMOD 0x55, MADCTL 0x00, ..., INVON, NORON, DISPON; setRotation(0); SPI 40 MHz.
// Matches michaeldale/smartclock-oss docs/specifications/hardware.md. Installed on devices (ADR-0014).
// Flash layout: the Ultra's (eagle.flash.4m2m.juzipi_sdpro.ld is a copy of the Ultra's .ld, docs/adr/0006):
// FS 0x200000-0x3F7FFF, settings 0x3F8000/0x3F9000, ledger 0x3FA000. The seller's FS is not kept.
#include "board_api.h"
#include "hal/esp8266/sector_flash.h"
namespace board {
struct Display : DisplayDefaults {
  static constexpr int8_t kCS = 15;   // held LOW: the only SPI device; LOW is also the boot strap level
};
static constexpr uint32_t kSettingsA = 0x3F8000, kSettingsB = 0x3F9000;   // H2 sectors; gate.sh checks them
extern SectorFlash settingsA, settingsB;   // H2: raw sectors at kSettingsA/B (board.cpp)
static constexpr SettingsReady kSettingsReady = SettingsReady::BeforeDisplay;
static constexpr bool kFsFormatOk = true;    // our FS (owner 2026-11-18)
static constexpr uint32_t kBinMax = 1000000;   // lan_update: two images must fit below FS start 0x200000
// First install from the seller firmware (4m3m, FS at 0x100000) and the one LAN update from the old 4m3m
// layout: the image is staged below 0x100000, so it must stay <= 0x7E000. gate.sh pre checks it (ADR-0006).
static constexpr uint32_t kFirstInstallMax = 0x7E000;
}  // namespace board
