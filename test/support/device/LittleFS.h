#pragma once
#include <map>
#include <memory>
#include <vector>
#include <Arduino.h>

struct File {
  std::shared_ptr<std::vector<uint8_t>> d;
  size_t at = 0;
  operator bool() const { return d != nullptr; }
  size_t size() const { return d->size(); }
  bool seek(uint32_t to) { if (to > d->size()) return false; at = to; return true; }
  int read(uint8_t* b, size_t n) {
    size_t k = d->size() - at < n ? d->size() - at : n;
    memcpy(b, d->data() + at, k);
    at += k;
    return (int)k;
  }
  size_t write(const uint8_t* b, size_t n) { d->insert(d->end(), b, b + n); return n; }
  void close() { d = nullptr; }
};
struct FakeFs {
  std::map<std::string, std::shared_ptr<std::vector<uint8_t>>> files;
  bool begin(bool = false) { return true; }
  bool format() { files.clear(); return true; }
  size_t totalBytes() { return 2555904; }
  size_t usedBytes() { return 0; }
  bool exists(const char* p) { return files.count(p) != 0; }
  File open(const char* p, const char* mode) {
    if (*mode == 'w') files[p] = std::make_shared<std::vector<uint8_t>>();
    File f;
    if (exists(p)) f.d = files[p];
    return f;
  }
  bool rename(const char* a, const char* b) { if (!exists(a)) return false; files[b] = files[a]; files.erase(a); return true; }
  bool remove(const char* p) { return files.erase(p) != 0; }
};
static FakeFs LittleFS;
