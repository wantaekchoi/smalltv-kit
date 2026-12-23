#pragma once
// example_generic (env:example_generic): a made-up board, no hardware behind it. It exists to show, and
// to build in CI, that a new board is this directory plus one env in platformio.ini (docs/make/porting.ko.md).
// Values differ from both real boards on purpose: CS 16, RST 4, a 4m1m layout, a smaller kBinMax.
#include "board_api.h"
#include "hal/esp8266/sector_flash.h"
namespace board {
struct Display : DisplayDefaults {
  static constexpr int8_t kCS = 16;
  static constexpr uint8_t kRST = 4;   // overrides the default 2
};
static constexpr uint32_t kSettingsA = 0x3F8000, kSettingsB = 0x3F9000;   // H2 sectors; gate.sh checks them
extern SectorFlash settingsA, settingsB;   // H2: raw sectors at kSettingsA/B (board.cpp)
static constexpr SettingsReady kSettingsReady = SettingsReady::BeforeDisplay;
static constexpr bool kFsFormatOk = true;
static constexpr uint32_t kBinMax = 0xF0000;   // two images below FS start 0x300000, and <= 1044464
}  // namespace board
