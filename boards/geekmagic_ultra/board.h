#pragma once
// GeekMagic SmallTV-Ultra (env:geekmagic_ultra). Pin sources are cited in src/display/st7789.cpp.
// Flash layout: eagle.flash.4m2m.geekmagic_ultra.ld (FS 0x200000-0x3F7FFF, settings 0x3F8000/0x3F9000, ledger 0x3FA000).
#include "board_api.h"
#include "hal/esp8266/sector_flash.h"
namespace board {
struct Display : DisplayDefaults {
  static constexpr int8_t kCS = -1;   // no CS line; GPIO15 is never touched
};
static constexpr uint32_t kSettingsA = 0x3F8000, kSettingsB = 0x3F9000;   // H2 sectors; gate.sh checks them
extern SectorFlash settingsA, settingsB;   // H2: raw sectors at kSettingsA/B (board.cpp)
static constexpr SettingsReady kSettingsReady = SettingsReady::BeforeDisplay;
static constexpr bool kFsFormatOk = true;   // our own FS: PUT /api/screen may format it (plan Ruling 2)
static constexpr uint32_t kBinMax = 1000000;   // lan_update: two images must fit below FS start 0x200000
// First install from the stock firmware (FS at 0x100000): its updater takes at most
// ((0x100000 - roundup(stock image, 4 KiB)) - 0x1000) & ~0xFFF. Stock 9.0.24/9.0.26/9.0.46: 540,672 B;
// 9.0.50: 536,576 B; 9.0.31/9.0.40: 532,480 B. The smallest, so any of them takes the -first image.
// gate.sh pre checks it for env:geekmagic_ultra-first (ADR-0006 for the same rule on the SD Pro).
static constexpr uint32_t kFirstInstallMax = 532480;
}  // namespace board
