#pragma once
// keepAlive(client, idle s, interval s, count): a peer that vanishes mid-upload is dropped. The ESP32's is in
// src/hal/esp32/compat/ESP8266WebServer.h.
#include <ESP8266WiFi.h>
inline void keepAlive(WiFiClient& c, int idle, int intv, int cnt) { c.keepAlive(idle, intv, cnt); }
