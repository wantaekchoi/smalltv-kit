#pragma once
// HttpGet's Io (lib/core/src/http_get.h) on the ESP8266 core. Included by src/net/http_get.cpp only, after its DNS
// state (g_gen, g_dns, g_ip, onDns). The core already keeps the contract: connected() is 0 once the peer closed,
// unread bytes or not.
#include <ESP8266WiFi.h>

struct NetIo {
  WiFiClient c;
  uint32_t ms() { return millis(); }
  bool dnsStart(const char* name) {
    g_gen++;
    g_dns = 0;
    ip_addr_t a;
    err_t e = dns_gethostbyname(name, &a, onDns, (void*)(uintptr_t)g_gen);
    if (e == ERR_OK) { g_ip = a; g_dns = 1; }
    return e == ERR_OK || e == ERR_INPROGRESS;
  }
  int8_t dnsPoll() { return g_dns; }
  bool connect(uint16_t port, uint16_t boundMs) {
    c.setTimeout(boundMs);   // WiFiClient waits this long for the SYN's answer, then gives up
    if (!c.connect(IPAddress(g_ip), port)) return false;
    c.setNoDelay(true);
    return true;
  }
  bool write(const char* s, size_t n) { return c.write((const uint8_t*)s, n) == n; }
  int available() { return c.available(); }
  int read() { return c.read(); }
  int read(uint8_t* b, size_t n) { return c.read(b, n); }
  bool connected() { return c.connected(); }
  void stop() { c.stop(); }
  uint32_t heap() { return ESP.getFreeHeap(); }
};
