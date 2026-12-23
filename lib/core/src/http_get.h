#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "http_body.h"

// Plain HTTP/1.0 GET spread over loop turns, a core service the features share (spec 9, research 01 plan B). The one
// wait left is the TCP connect, at most kHttpConnectMs; DNS, the answer's head and its body are polled. The body
// stays in lwIP until all of it is in (kHttpBodyMax < the TCP window, 2,144 B with LWIP2_LOW_MEMORY) and is then
// copied in the one turn that finishes, so the caller may lend the tile buffer to the display between turns.
// Pure: the socket, DNS and clock come from Io (src/net/http_get.cpp on the device, a fake in test_http):
//   uint32_t ms();  bool dnsStart(const char* name);  int8_t dnsPoll();   // 1 resolved, 0 waiting, -1 no answer
//   bool connect(uint16_t port, uint16_t ms);  bool write(const char* s, size_t n);
//   int available();  int read();  int read(uint8_t* b, size_t n);  bool connected();  void stop();  uint32_t heap();
// connected() is 0 once the peer closed, bytes still unread or not: a body without Content-Length ends there. Each
// chip's Io keeps this (the ESP32 core's own connected() does not: src/net/io/esp32/net_io.h); test_http's fake does too.
static constexpr uint16_t kHttpConnectMs = 1500;   // the bound on a loop turn's wait (spec 9 틱 보장)
// Transport failures keep the old HTTPClient numbers (docs/reference/api.yaml tr_code).
enum : int16_t { kHttpConnect = -1, kHttpSend = -2, kHttpLost = -5, kHttpNoServer = -7, kHttpTimeout = -11 };

// The answer's head, a byte at a time across turns: the status code and Content-Length, nothing kept.
struct HttpHead {
  int16_t code = 0;
  int32_t size = -1;   // Content-Length, -1 = none
  uint8_t st = 0, at = 0;
  bool blank = false;   // nothing yet on this line
  // True at the blank line that ends the head.
  bool feed(char c) {
    enum : uint8_t { kVer, kCode, kName, kLen, kSkip };
    static const char kKey[] = "content-length:";   // ponytail: 16 B .rodata (RAM here); PROGMEM if it counts
    if (c == '\r') return false;
    if (c == '\n') {
      if (blank) return true;
      blank = true; st = kName; at = 0;
      return false;
    }
    blank = false;
    switch (st) {
      case kVer: if (c == ' ') st = kCode; break;
      case kCode: if (c >= '0' && c <= '9' && code < 1000) code = (int16_t)(code * 10 + (c - '0')); else st = kSkip; break;
      case kName:
        if (at < sizeof kKey - 1 && (c | 0x20) == kKey[at]) { if (++at == sizeof kKey - 1) st = kLen; }
        else st = kSkip;
        break;
      case kLen:
        if (c >= '0' && c <= '9' && size < 100000000) size = (size < 0 ? 0 : size * 10) + (c - '0');
        else if (c != ' ' || size >= 0) st = kSkip;
        break;
    }
    return false;
  }
};

struct HttpGet {
  enum : uint8_t { kIdle, kDns, kHead, kBody, kDone };
  uint8_t st = kIdle;
  int16_t code = 0;   // when done: 200, another status (body unread), or kHttp* (< 0)
  uint16_t port = 80;
  uint16_t connFails = 0;   // connects that failed since boot (refused, timed out, no PCB): /api/diag http_conn_fails.
                            // Sits in the padding after port, so HttpGet is no bigger (docs/reference/budgets.ko.md)
  uint32_t t0 = 0, limitMs = 0;
  uint32_t n = 0;     // body bytes copied (code 200)
  uint32_t heap = 0;  // free heap in the turn the body was copied (connection open: the lowest point)
  HttpHead head;
  const char* host = nullptr;            // may end in ":port"; also the Host header
  void (*path)(char* out, size_t cap) = nullptr;   // writes the path ("/..."), called once, when the request goes out

  template <class Io> void start(Io& io, const char* h, void (*p)(char*, size_t), uint32_t limit) {
    host = h; path = p; limitMs = limit; t0 = io.ms();
    code = 0; n = 0; heap = 0; head = HttpHead(); port = 80;
    char name[64];
    size_t k = 0;
    for (; h[k] && h[k] != ':' && k < sizeof name - 1; k++) name[k] = h[k];
    name[k] = 0;
    if (h[k] == ':') port = (uint16_t)strtoul(h + k + 1, nullptr, 10);
    st = kDns;
    if (!io.dnsStart(name)) end(io, kHttpConnect);
  }

  // Once a turn until true (done: code, n). body: kHttpBodyMax + 1 bytes, written only in the turn that returns true.
  template <class Io> bool step(Io& io, char* body) {
    if (st == kIdle || st == kDone) return true;
    if (io.ms() - t0 >= limitMs) return end(io, kHttpTimeout);
    if (st == kDns) {
      int8_t d = io.dnsPoll();
      if (d == 0) return false;
      if (d < 0) return end(io, kHttpConnect);
      if (!io.connect(port, kHttpConnectMs)) { connFails++; return end(io, kHttpConnect); }   // the one wait
      char req[400];
      int k = snprintf(req, sizeof req, "GET ");
      path(req + k, sizeof req - (size_t)k);
      k += (int)strlen(req + k);
      int m = snprintf(req + k, sizeof req - (size_t)k, " HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n", host);
      if (m < 0 || (size_t)(k + m) >= sizeof req || !io.write(req, (size_t)(k + m))) return end(io, kHttpSend);
      st = kHead;
      return false;
    }
    if (st == kHead) {
      while (st == kHead && io.available() > 0) {
        int c = io.read();
        if (c < 0) break;
        if (head.feed((char)c)) st = kBody;
      }
      // FIN: connected() is 0 with bytes still buffered (ESP8266 core), so available() is asked again.
      if (st == kHead) return io.connected() || io.available() > 0 ? false : end(io, kHttpLost);
      if (head.code < 100) return end(io, kHttpNoServer);
      if (head.code != 200 || head.size > (int32_t)kHttpBodyMax) return end(io, head.code);   // refused unread
    }
    // The body: not read until it is all in (Content-Length, else FIN), then copied in this turn.
    int a = io.available();
    bool fin = !io.connected();
    if (fin) a = io.available();   // the last segment and FIN may land between the two calls
    if (!fin && (head.size < 0 || a < head.size)) return false;
    uint32_t want = head.size >= 0 ? (uint32_t)head.size : kHttpBodyMax + 1;   // one past the cap tells "more"
    while (n < want) {
      int k = io.read((uint8_t*)body + n, want - n);
      if (k <= 0) break;
      n += (uint32_t)k;
    }
    heap = io.heap();
    return end(io, head.size >= 0 && n < (uint32_t)head.size ? kHttpLost : 200);   // cut off mid-body
  }

 private:
  template <class Io> bool end(Io& io, int16_t c) { io.stop(); code = c; st = kDone; return true; }
};
