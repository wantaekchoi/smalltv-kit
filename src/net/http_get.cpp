// The core HTTP service (feature_api.h core::httpStart/httpStep): lib/core's HttpGet on the chip's Io, NetIo in
// src/net/io/<chip>/net_io.h (the env's include path picks it), DNS by lwIP's callback so it is polled, not waited on. One
// request at a time (the schedule runs one poll under way), so one instance serves every feature.
#include <Arduino.h>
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
}  // namespace

#include <net_io.h>   // after the DNS state it uses

namespace {
NetIo g_net;
HttpGet g_get;
}  // namespace

namespace core {
void httpStart(const char* host, void (*path)(char*, size_t), uint32_t limitMs) { g_get.start(g_net, host, path, limitMs); }
int16_t g_last;
const HttpGet* httpStep(char* body) {
  if (!g_get.step(g_net, body)) return nullptr;
  g_last = g_get.code;
  return &g_get;
}
int16_t httpLast() { return g_last; }
uint16_t httpConnFails() { return g_get.connFails; }
}
