#pragma once
// Joins the saved network again, DHCP from the start (normal.cpp: at boot, on a drop, every WifiPlan::kRetryMs).
#include <ESP8266WiFi.h>

// Joined without a usable address (169.254.x.x) the SDK says connected: leave first.
inline void staJoin() {
  if (WiFi.status() == WL_CONNECTED) WiFi.reconnect();
  else WiFi.begin();
}
