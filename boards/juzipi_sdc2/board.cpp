#include "board.h"
#include "net/littlefs_ops.h"

// Settings: two files in our LittleFS (docs/make/porting.md 3.4, ADR-0011): the raw flash outside the FS is the seller's.
static LittleFsOps g_fs;
FileSector board::settingsA(g_fs, "/smalltv-set.a", "/smalltv-set.tmp"), board::settingsB(g_fs, "/smalltv-set.b", "/smalltv-set.tmp");
