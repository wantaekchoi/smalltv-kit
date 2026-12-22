#pragma once
#include <stdint.h>
#include <string>
#include <pgmspace.h>

struct String : std::string {
  using std::string::string;
  String() {}
  String(const std::string& s) : std::string(s) {}
};
namespace fake {
static uint32_t ms = 0, wdtFeeds = 0;
}
inline uint32_t millis() { return fake::ms; }
inline void feedLoopWDT() { fake::wdtFeeds++; }   // ESP32 core
struct IPAddress {
  uint8_t b[4] = {192, 0, 2, 10};
  String toString() const { char s[16]; snprintf(s, sizeof s, "%u.%u.%u.%u", b[0], b[1], b[2], b[3]); return s; }
};
