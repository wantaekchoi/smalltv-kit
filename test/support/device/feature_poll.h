#pragma once
// One feature's real feature.cpp (included before this) polled under the core's schedule (poll_sched.h); the HTTP service
// is answered by the test.
#include "feature_api.h"

namespace fake {
static Settings set;
static Screen screen;
static uint8_t scratch[kTilePx * 2];
static HttpGet http;
static bool answered;       // the answer has come
static int asks;
static char path[400];      // the last request's path
static char body[1024];
static uint8_t busy = kPollNone;
}
inline void DiagOut::add(const char*, ...) {}
inline void DiagOut::addP(PGM_P, ...) {}
namespace core {
inline const Settings& settings() { return fake::set; }
inline const Screen& screen() { return fake::screen; }
inline uint16_t* scratch() { return (uint16_t*)fake::scratch; }
inline void httpStart(const char*, void (*p)(char*, size_t), uint32_t) { fake::asks++; fake::answered = false; p(fake::path, sizeof fake::path); }
inline const HttpGet* httpStep(char* body) {
  if (!fake::answered) return nullptr;
  strcpy(body, fake::body);
  fake::http.code = 200;
  fake::http.n = (uint32_t)strlen(fake::body);
  return &fake::http;
}
}
inline void turn(const Feature& f) {   // one loop, 1 ms later
  fake::ms++;
  f.loop();
  pollTurn(1, fake::busy, millis(), false, false, [&](uint8_t) { return f.slot; }, [](uint8_t) { return true; },
           [&](uint8_t) { return f.poll(); });
}
