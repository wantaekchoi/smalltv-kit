#pragma once
#include <stdint.h>
#include "flash_port.h"

// The few file calls FileSector needs (LittleFS on the device, a fake in tests).
class FileOps {
public:
  virtual ~FileOps() {}
  // Bytes read from offset off (0..n); -1 = no such file; -2 = file system error (not mounted).
  virtual int read(const char* path, uint32_t off, uint8_t* buf, uint32_t n) = 0;
  virtual bool write(const char* path, const uint8_t* buf, uint32_t n) = 0;   // create or truncate
  virtual bool rename(const char* from, const char* to) = 0;                  // replaces `to`
  virtual bool remove(const char* path) = 0;                                  // absent counts as done
};

// FlashPort over one file, for boards whose settings live in the file system (ADR-0013).
// Reads past the end or of a missing file give 0xFFFFFFFF, like an erased sector. erase() removes
// the file. write() only takes a whole record at word 0 (what SettingsStore does after erase()):
// it writes `tmp`, then renames it over `path`, so a power cut leaves the old file or none.
class FileSector : public FlashPort {
public:
  FileSector(FileOps& fs, const char* path, const char* tmp) : fs_(fs), path_(path), tmp_(tmp) {}
  bool read(uint32_t word, uint32_t* out, uint32_t n) override;
  bool write(uint32_t word, const uint32_t* in, uint32_t n) override;
  bool erase() override { return fs_.remove(path_); }
private:
  FileOps& fs_;
  const char* path_;
  const char* tmp_;
};
