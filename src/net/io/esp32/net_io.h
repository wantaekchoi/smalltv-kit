#pragma once
// HttpGet's Io (lib/core/src/http_get.h) on the ESP32 core. Included by src/net/http_get.cpp only, after its DNS
// state (g_gen, g_dns, g_ip, onDns). Two things differ from the ESP8266 core and are made to keep the contract here:
//  - lwIP runs in its own task and this build has no core lock: the raw DNS call goes in through tcpip_callback.
//  - NetworkClient::connected() stays 1 while unread bytes wait, so a body without Content-Length (Open-Meteo:
//    Connection: close) never showed its close. The socket is drained into rx and connected() is "the peer has not
//    closed". The whole answer fits: head (< 1 KB) + kHttpBodyMax + 1; a full rx counts as closed (the caller sees
//    "more").
#include <ESP8266WiFi.h>
#include <lwip/tcpip.h>
#include <lwip/sockets.h>
#include <errno.h>

namespace net_io {
char g_name[64];
void dnsInLwip(void* arg) {
  ip_addr_t a;
  err_t e = dns_gethostbyname(g_name, &a, onDns, arg);
  if (e == ERR_OK) onDns(g_name, &a, arg);
  else if (e != ERR_INPROGRESS) onDns(g_name, nullptr, arg);
}
}  // namespace net_io

struct NetIo {
  WiFiClient c;
  uint8_t rx[4096];
  size_t rxN = 0, rxPos = 0;
  bool eof = false;
  uint32_t ms() { return millis(); }
  bool dnsStart(const char* name) {
    g_gen++;
    g_dns = 0;
    strlcpy(net_io::g_name, name, sizeof net_io::g_name);
    return tcpip_callback(net_io::dnsInLwip, (void*)(uintptr_t)g_gen) == ERR_OK;
  }
  int8_t dnsPoll() { return g_dns; }
  bool connect(uint16_t port, uint16_t boundMs) {
    rxN = rxPos = 0;
    eof = false;
    c.setTimeout(boundMs);   // WiFiClient waits this long for the SYN's answer, then gives up
    if (!c.connect(IPAddress(&g_ip), port)) return false;
    c.setNoDelay(true);
    return true;
  }
  bool write(const char* s, size_t n) { return c.write((const uint8_t*)s, n) == n; }
  void pump() {
    while (!eof && rxN < sizeof rx && c.fd() >= 0) {
      int r = recv(c.fd(), rx + rxN, sizeof rx - rxN, MSG_DONTWAIT);
      if (r > 0) { rxN += (size_t)r; continue; }
      if (r == 0 || (errno != EWOULDBLOCK && errno != EAGAIN)) eof = true;
      break;
    }
    if (rxN == sizeof rx || c.fd() < 0) eof = true;
  }
  int available() { pump(); return (int)(rxN - rxPos); }
  int read() { pump(); return rxPos < rxN ? rx[rxPos++] : -1; }
  int read(uint8_t* b, size_t n) {
    pump();
    size_t k = rxN - rxPos < n ? rxN - rxPos : n;
    memcpy(b, rx + rxPos, k);
    rxPos += k;
    return (int)k;
  }
  bool connected() { pump(); return !eof; }
  void stop() { c.stop(); }
  uint32_t heap() { return ESP.getFreeHeap(); }
};
