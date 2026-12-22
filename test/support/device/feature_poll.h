#pragma once
// One feature's real feature.cpp (included before this) polled under the core's schedule (poll_sched.h) and HTTP
// service (http_get.h); the test answers.
#include "feature_api.h"

namespace fake {
static Settings set;
static Screen screen;
static uint8_t scratch[kTilePx * 2];
static int8_t dns = 1;      // dnsPoll: 1 resolved, 0 waiting, -1 no answer
static bool up = true;      // the connect works
static bool answered;       // the answer has come: body, then the peer closes
static int asks;            // requests started
static char path[400];      // the last request sent: "GET /... HTTP/1.0" and its head
static char body[1024];
static uint8_t busy = kPollNone;

// HttpGet's Io. The real HttpGet runs on it, so path() is called when the device calls it: after DNS and the connect.
struct Io {
  std::string in;
  bool dnsStart(const char*) { in.clear(); return true; }
  int8_t dnsPoll() { return dns; }
  bool connect(uint16_t, uint16_t) { return up; }
  bool write(const char* s, size_t n) { snprintf(path, sizeof path, "%.*s", (int)n, s); return true; }
  int available() { if (answered && in.empty()) in = std::string("HTTP/1.0 200 OK\r\n\r\n") + body; return (int)(in.size() - at); }
  int read() { return (uint8_t)in[at++]; }
  int read(uint8_t* b, size_t n) { n = in.copy((char*)b, n, at); at += n; return (int)n; }
  bool connected() { return !answered; }
  void stop() { in.clear(); at = 0; }
  uint32_t ms() { return millis(); }
  uint32_t heap() { return 0; }
  size_t at = 0;
};
static Io io;
static HttpGet http;
}
inline void DiagOut::add(const char*, ...) {}
inline void DiagOut::addP(PGM_P, ...) {}
namespace core {
inline const Settings& settings() { return fake::set; }
inline const Screen& screen() { return fake::screen; }
inline uint16_t* scratch() { return (uint16_t*)fake::scratch; }
inline void httpStart(const char* host, void (*p)(char*, size_t), uint32_t limitMs) {
  fake::asks++;
  fake::answered = false;
  fake::http.start(fake::io, host, p, limitMs);
}
inline const HttpGet* httpStep(char* body) { return fake::http.step(fake::io, body) ? &fake::http : nullptr; }
}
inline void turn(const Feature& f) {   // one loop, 1 ms later
  fake::ms++;
  f.loop();
  pollTurn(1, fake::busy, millis(), false, false, [&](uint8_t) { return f.slot; }, [](uint8_t) { return true; },
           [&](uint8_t) { return f.poll(); });
}
