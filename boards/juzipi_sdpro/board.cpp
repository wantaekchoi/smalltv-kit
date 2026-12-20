#include "board.h"

// Settings: two raw sectors right after the FS (the .ld ends it at 0x3F8000; docs/adr/0006).
SectorFlash board::settingsA(board::kSettingsA), board::settingsB(board::kSettingsB);
