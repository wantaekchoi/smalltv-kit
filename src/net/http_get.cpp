// The core HTTP service (feature_api.h core::httpStart/httpStep): lib/core's HttpGet on a WiFiClient, DNS by lwIP's
// callback so it is polled, not waited on. One request at a time (the schedule runs one poll under way), so one
// instance serves every feature.
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <lwip/dns.h>
#include "feature_api.h"

namespace {
// A late answer to a query that already timed out carries an old gen and is dropped.
volatile uint8_t g_gen;
volatile int8_t g_dns;   // 1 resolved, 0 waiting, -1 no answer
ip_addr_t g_ip;
void onDns(const char*, const ip_addr_t* a, void* arg) {
  if ((uint8_t)(uintptr_t)arg != g_gen) return;
  if (a) g_ip = *a;
  g_dns = a ? 1 : -1;
}

struct Net {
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
#if defined(ESP32)
    if (!c.connect(IPAddress(&g_ip), port)) return false;
#else
    if (!c.connect(IPAddress(g_ip), port)) return false;
#endif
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
Net g_net;
HttpGet g_get;
}  // namespace

namespace core {
void httpStart(const char* host, void (*path)(char*, size_t), uint32_t limitMs) { g_get.start(g_net, host, path, limitMs); }
const HttpGet* httpStep(char* body) { return g_get.step(g_net, body) ? &g_get : nullptr; }
uint16_t httpConnFails() { return g_get.connFails; }
}
