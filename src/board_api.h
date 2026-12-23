#pragma once
// What a board gives the core (docs/adr/0001-framework-boundary.md, docs/make/porting.ko.md). A board is one
// directory boards/<maker_model>/: board.h (the names below, in namespace board), one .cpp (the objects
// board.h declares) and one eagle.flash.<size>*.ld. platformio.ini picks it (custom_board,
// board_build.ldscript); nothing under src/ or lib/ names a board. The core includes "board.h", which is
// the chosen board's.
#include <stdint.h>

// H1 display pins. DC/RST/BL are the same on every board so far; a board writes
//   struct Display : DisplayDefaults { static constexpr int8_t kCS = ...; };
// and redefines any of these that differ. kCS has no default: -1 = no CS line, never touched.
struct DisplayDefaults {
  static constexpr uint8_t kDC = 0, kRST = 2, kBL = 5;   // BL is active LOW; src/app_main.cpp turns it off at boot, recovery (src/boot/recovery.cpp) back on
};

// H2 when the settings store can be read (board::kSettingsReady).
enum class SettingsReady : uint8_t {
  BeforeDisplay,   // raw flash sectors: read first thing in normalSetup
  AfterFsMount,    // files in the FS: read after screenLoad mounted it (not mounted -> defaults)
};

// The rest of board.h, in namespace board:
//   settingsA, settingsB  H2: `extern <a FlashPort class> settingsA, settingsB;`, defined in the board's
//                   .cpp. The two sectors SettingsStore alternates between. Objects, not functions: the
//                   store binds their addresses at compile time, as before the board layer (no code, no RAM).
//   kSettingsReady  H2, a SettingsReady
//   kFsFormatOk     H3, bool: may a write (PUT /api/screen, a feature's file, a settings file) format an FS
//                   that does not mount. Never at boot.
//   kBinMax         H4, uint32_t: largest image LAN update takes (also read by scripts/gate.sh and
//                   tools/make_manifest.py; keep it `kBinMax = <number>;` on one line)
