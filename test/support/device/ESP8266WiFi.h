#pragma once
#include <Arduino.h>

struct WiFiClient {
  IPAddress localIP() { return {}; }
  void keepAlive(int, int, int) {}
};
inline void keepAlive(WiFiClient&, int, int, int) {}   // src/hal/esp32/compat

enum wl_status_t { WL_IDLE_STATUS, WL_CONNECTED, WL_DISCONNECTED };
// The station of the ESP32 core (3.3.13 STA.cpp): WL_CONNECTED only with an address; begin() while joined does nothing
// ("STA already connected"); reconnect() leaves first, so DHCP starts over.
struct FakeSta {
  bool joined = false, address = false;
  int joins = 0;   // joins started, each with its own DHCP
  bool connected() { return joined; }
};
struct FakeWiFi {
  FakeSta STA;
  wl_status_t status() { return STA.address ? WL_CONNECTED : STA.joined ? WL_IDLE_STATUS : WL_DISCONNECTED; }
  void begin() { if (!STA.joined) join(); }
  bool reconnect() { join(); return true; }
  void macAddress(uint8_t m[6]) { memset(m, 0, 6); }
 private:
  void join() { STA.joined = STA.address = false; STA.joins++; }
};
static FakeWiFi WiFi;
