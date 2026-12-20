#include "board.h"

// Settings: two raw sectors right after the FS (the .ld ends it at 0x3F8000; ADR-0004, Ruling 1).
SectorFlash board::settingsA(board::kSettingsA), board::settingsB(board::kSettingsB);
