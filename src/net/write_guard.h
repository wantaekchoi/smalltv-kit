#pragma once
#include <ESP8266WebServer.h>
#include <ESP8266WiFi.h>
#include "host_check.h"
// Shared by every write endpoint (/update, PUT /api/screen, POST /api/settings). The server must collect
// X-SmallTV and Host (collected headers are cleared per request; hostHeader() is not).
// X-SmallTV: 1 keeps out a cross-site form; Host = the address the client reached keeps out a page
// after DNS rebinding; the device's own mDNS name (<name>.local) is the address too. Neither stops a program on
// the same network (ADR-0010 cost).
inline bool headerOk(ESP8266WebServer& s) { return s.header("X-SmallTV") == "1"; }
// This device's mDNS name from the station MAC (deviceName), e.g. smalltv-a1b2.
inline void localName(char out[kDeviceNameCap]) {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  deviceName(out, mac);
}
inline bool hostOk(ESP8266WebServer& s) {
  char name[kDeviceNameCap];
  localName(name);
  return hostIsDevice(s.header("Host").c_str(), s.client().localIP().toString().c_str(), name);
}
// An upload whose client vanishes is dropped after 5 + 3 x 2 s; the call differs by chip (screen_api.cpp).
void keepAlive(WiFiClient& c);
// Answers 403 {"error":"header"|"host"} and returns true when the request may not write.
inline bool denyWrite(ESP8266WebServer& s) {
  const char* e = !headerOk(s) ? "header" : !hostOk(s) ? "host" : nullptr;
  if (!e) return false;
  char b[24];
  snprintf(b, sizeof b, "{\"error\":\"%s\"}", e);
  s.send(403, "application/json", b);
  return true;
}
