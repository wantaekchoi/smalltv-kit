#pragma once
#include <stdint.h>
#include <string.h>
// Write endpoints (ADR-0010): the Host header must name this device's address, bare or with :80. A page
// that reached the device through DNS rebinding sends its own host name and is refused.
inline bool hostIsAddr(const char* host, const char* addr) {
  size_t n = strlen(addr);
  return n && strncmp(host, addr, n) == 0 && (host[n] == 0 || strcmp(host + n, ":80") == 0);
}

// mDNS name (normal.cpp, ESP8266mDNS): "smalltv-" and the last two MAC bytes in lower-case hex.
static constexpr size_t kDeviceNameCap = 13;   // "smalltv-a1b2" and the 0
inline void deviceName(char out[kDeviceNameCap], const uint8_t mac[6]) {
  const char* hex = "0123456789abcdef";
  memcpy(out, "smalltv-", 8);
  for (int i = 0; i < 4; i++) out[8 + i] = hex[(mac[4 + i / 2] >> (i % 2 ? 0 : 4)) & 15];
  out[12] = 0;
}
// Write endpoints: Host is the device's address or exactly its mDNS name + ".local", bare or with :80. Browsers
// send the host in lower case; a rebinding page cannot send this name, since its own origin would be it.
inline bool hostIsDevice(const char* host, const char* addr, const char* name) {
  size_t n = strlen(name);
  char local[kDeviceNameCap + 6];
  if (n == 0 || n >= kDeviceNameCap) return hostIsAddr(host, addr);
  memcpy(local, name, n);
  memcpy(local + n, ".local", 7);
  return hostIsAddr(host, addr) || hostIsAddr(host, local);
}
