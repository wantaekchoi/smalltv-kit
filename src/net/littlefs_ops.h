#pragma once
#include "file_sector.h"

// FileOps on the mounted LittleFS (screenLoad mounts it). write() on an FS that did not mount formats it
// first when board::kFsFormatOk (screen_api.cpp fsReady); nothing else mounts or formats.
class LittleFsOps : public FileOps {
public:
  int read(const char* path, uint32_t off, uint8_t* buf, uint32_t n) override;
  bool write(const char* path, const uint8_t* buf, uint32_t n) override;
  bool rename(const char* from, const char* to) override;
  bool remove(const char* path) override;
};
