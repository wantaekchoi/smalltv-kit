#pragma once
// staJoin on the ESP32 core (src/net/io/esp8266/sta_join.h). Joined without an address its status() is not "connected",
// and begin() on a joined station does nothing (3.3.13 STA.cpp connect()): the station itself is asked.
#include <ESP8266WiFi.h>

inline void staJoin() {
  if (WiFi.STA.connected()) WiFi.reconnect();
  else WiFi.begin();
}
