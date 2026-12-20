#include <unity.h>
#include <stdio.h>
#include <string.h>
#include "http_get.h"
#include "render.h"
#include "poll_sched.h"

void setUp() {}
void tearDown() {}

// A fake socket on a virtual clock (µs). The answer (head + body) arrives from firstMs after the connect, chunk bytes
// every gapMs; FIN after finAt bytes (UINT32_MAX = never). connect() blocks for rttMs (the one wait), or stalls for
// the whole bound and fails. Mirrors the ESP8266 core: connected() is 0 once FIN is in, bytes may still be buffered.
struct FakeNet {
  uint64_t& us;
  const char* data = nullptr;
  uint32_t len = 0;
  uint32_t dnsMs = 20, rttMs = 30, firstMs = 200, gapMs = 10, chunk = 536, finAt = 0xFFFFFFFF;
  bool dnsOk = true, stall = false;
  uint64_t dns0 = 0, conn0 = 0;
  bool connectedOnce = false;
  uint32_t pos = 0;
  char sent[512] = {};
  uint32_t ms() { return (uint32_t)(us / 1000); }
  bool dnsStart(const char*) { dns0 = us; return true; }
  int8_t dnsPoll() { return us - dns0 < dnsMs * 1000ull ? 0 : dnsOk ? 1 : -1; }
  bool connect(uint16_t, uint16_t boundMs) {
    if (stall) { us += boundMs * 1000ull; return false; }
    us += rttMs * 1000ull; conn0 = us; connectedOnce = true; return true;
  }
  bool write(const char* s, size_t n) { memcpy(sent, s, n < sizeof sent ? n : sizeof sent - 1); return true; }
  uint32_t arrived() {
    if (!connectedOnce || us < conn0 + firstMs * 1000ull) return 0;
    uint64_t k = ((us - conn0) / 1000 - firstMs) / gapMs + 1;
    uint64_t a = k * chunk;
    uint32_t cap = len < finAt ? len : finAt;
    return a < cap ? (uint32_t)a : cap;
  }
  int available() { return (int)(arrived() - pos); }
  int read() { return arrived() > pos ? (uint8_t)data[pos++] : -1; }
  int read(uint8_t* b, size_t n) {
    uint32_t k = arrived() - pos < n ? arrived() - pos : (uint32_t)n;
    memcpy(b, data + pos, k);
    pos += k;
    return (int)k;
  }
  bool connected() { return !(finAt != 0xFFFFFFFF && arrived() >= finAt); }
  void stop() {}
  uint32_t heap() { return 28000; }
};

static char g_answer[2400];
static uint32_t answer(int code, int len, bool withLen, char fill = 'x') {
  int k = withLen ? snprintf(g_answer, sizeof g_answer, "HTTP/1.0 %d OK\r\nServer: x\r\nContent-Length: %d\r\n\r\n", code, len)
                  : snprintf(g_answer, sizeof g_answer, "HTTP/1.0 %d OK\r\nServer: x\r\n\r\n", code);
  memset(g_answer + k, fill, (size_t)len);
  return (uint32_t)(k + len);
}
static void path(char* out, size_t cap) { snprintf(out, cap, "/v1/x?a=%d", 1); }
static char g_body[kHttpBodyMax + 1];

// Runs one request to the end, a step every ms. Returns the code.
static int16_t run(FakeNet& io, HttpGet& g, uint32_t limitMs = 10000) {
  g.start(io, "api.example:8080", path, limitMs);
  while (!g.step(io, g_body)) io.us += 1000;
  return g.code;
}

static void get_with_length() {
  uint64_t us = 0;
  FakeNet io{us};
  io.len = answer(200, 2048, true); io.data = g_answer; io.finAt = io.len;
  HttpGet g;
  TEST_ASSERT_EQUAL_INT16(200, run(io, g));
  TEST_ASSERT_EQUAL_UINT32(2048, g.n);
  TEST_ASSERT_EQUAL_UINT16(8080, g.port);
  TEST_ASSERT_EQUAL_STRING("GET /v1/x?a=1 HTTP/1.0\r\nHost: api.example:8080\r\nConnection: close\r\n\r\n", io.sent);
  TEST_ASSERT_EQUAL_UINT32(28000, g.heap);
}

// No Content-Length: read up to FIN, and FIN with bytes still buffered is not "nothing left" (was httpReadBody's).
static void get_without_length_reads_to_fin() {
  uint64_t us = 0;
  FakeNet io{us};
  io.len = answer(200, 300, false); io.data = g_answer; io.finAt = io.len; io.chunk = 100;
  HttpGet g;
  TEST_ASSERT_EQUAL_INT16(200, run(io, g));
  TEST_ASSERT_EQUAL_UINT32(300, g.n);
  TEST_ASSERT_EQUAL_INT32(-1, g.head.size);
}

static void refuses_too_big_and_other_status_unread() {
  uint64_t us = 0;
  FakeNet io{us};
  io.len = answer(200, 2049, true); io.data = g_answer;
  HttpGet g;
  TEST_ASSERT_EQUAL_INT16(200, run(io, g));   // the caller sees head.size over the cap: nothing was read
  TEST_ASSERT_EQUAL_INT32(2049, g.head.size);
  TEST_ASSERT_EQUAL_UINT32(0, g.n);
  FakeNet io2{us};
  io2.len = answer(404, 10, true); io2.data = g_answer;
  TEST_ASSERT_EQUAL_INT16(404, run(io2, g));
  TEST_ASSERT_EQUAL_UINT32(0, g.n);
}

static void transport_failures() {
  uint64_t us = 0;
  HttpGet g;
  { FakeNet io{us}; io.dnsOk = false; TEST_ASSERT_EQUAL_INT16(kHttpConnect, run(io, g)); }
  TEST_ASSERT_EQUAL_UINT16(0, g.connFails);                                                // DNS is not a connect
  { FakeNet io{us}; io.stall = true; TEST_ASSERT_EQUAL_INT16(kHttpConnect, run(io, g)); }
  TEST_ASSERT_EQUAL_UINT16(1, g.connFails);                                                // kept across requests
  { FakeNet io{us}; io.len = answer(200, 10, true); io.data = g_answer; io.firstMs = 20000;
    TEST_ASSERT_EQUAL_INT16(kHttpTimeout, run(io, g)); }                                  // no answer
  { FakeNet io{us}; io.len = answer(200, 900, true); io.data = g_answer; io.finAt = io.len - 400;
    TEST_ASSERT_EQUAL_INT16(kHttpLost, run(io, g)); }                                     // cut mid-body
  { FakeNet io{us}; io.len = answer(200, 900, true); io.data = g_answer; io.finAt = 20;
    TEST_ASSERT_EQUAL_INT16(kHttpLost, run(io, g)); }                                     // cut mid-head
  { FakeNet io{us}; strcpy(g_answer, "garbage\r\n\r\n"); io.data = g_answer; io.len = (uint32_t)strlen(g_answer);
    TEST_ASSERT_EQUAL_INT16(kHttpNoServer, run(io, g)); }
}

// A head split anywhere still parses (bytes come one at a time across turns).
static void head_split_across_turns() {
  uint64_t us = 0;
  FakeNet io{us};
  io.len = answer(200, 5, true); io.data = g_answer; io.finAt = io.len; io.chunk = 1; io.gapMs = 3;
  HttpGet g;
  TEST_ASSERT_EQUAL_INT16(200, run(io, g));
  TEST_ASSERT_EQUAL_UINT32(5, g.n);
}

// Spec 9 틱 보장: the loop of normal.cpp on the virtual clock — the polls (poll_sched.h), then the screen's animated
// components (here the companion and two generated backgrounds), then sleep to the next deadline. One weather-like
// poll runs its request through HttpGet on the fake socket. Lateness of a tick = when it was drawn minus its due.
// Costs [assumed]: 0.3 ms a loop, 2 ms a draw, 3 ms to parse a body.
struct Lat { uint32_t max, p99, ticks; int16_t code; };
static Lat tickLateness(FakeNet& io, uint64_t& us) {
  Screen s{};
  s.n = 3;
  s.items[0].t = componentFind("companion");
  s.items[1].t = componentFind("fish");
  s.items[2].t = componentFind("fire");
  TEST_ASSERT_NOT_EQUAL(kNoComponent, s.items[0].t);
  TEST_ASSERT_NOT_EQUAL(kNoComponent, s.items[2].t);
  PollSlot slot{0, 0};
  uint8_t busy = kPollNone;
  HttpGet g;
  bool inFlight = false;
  Lat r{0, 0, 0, 0};
  static uint32_t late[4000];
  uint32_t drawnMs = 0, nLate = 0;
  auto slotOf = [&](uint8_t) { return &slot; };
  auto seen = [](uint8_t) { return true; };
  auto poll = [&](uint8_t) -> uint32_t {
    if (!inFlight) { g.start(io, "api.example", path, 10000); inFlight = true; }
    if (!g.step(io, g_body)) return 0;
    inFlight = false;
    if (g.code == 200) us += 3000;   // parse
    r.code = g.code;
    return 15 * 60000;
  };
  while (us < 20000000ull) {   // 20 s: the request starts at once and ends inside
    us += 300;
    uint32_t now = (uint32_t)(us / 1000);
    pollTurn(1, busy, now, false, false, slotOf, seen, poll);
    now = (uint32_t)(us / 1000);
    if (screenTicked(s, drawnMs, now)) {
      // the first tick boundary after the last draw is the one this draw serves
      uint32_t due = UINT32_MAX;
      for (uint8_t i = 0; i < s.n; i++) {
        uint16_t ms = componentTickMs(s.items[i].t);
        uint32_t b = (drawnMs / ms + 1) * ms;
        if (ms && b < due) due = b;
      }
      if (nLate < 4000) late[nLate++] = (uint32_t)(us - due * 1000ull);
      drawnMs = now;
      us += 2000;
    }
    now = (uint32_t)(us / 1000);
    uint32_t sleep = screenTickWaitMs(s, now, pollSleepMs(1, busy, now, false, false, slotOf, seen, 50));
    us += sleep * 1000ull;
  }
  for (uint32_t i = 0; i < nLate; i++) if (late[i] > r.max) r.max = late[i];
  // p99 by counting: the smallest value with at least 99 % at or below it (µs)
  for (uint32_t i = 0; i < nLate; i++) {
    uint32_t below = 0;
    for (uint32_t j = 0; j < nLate; j++) below += late[j] <= late[i];
    if (below * 100 >= nLate * 99 && (r.p99 == 0 || late[i] < r.p99)) r.p99 = late[i];
  }
  r.ticks = nLate;
  return r;
}

// The same request started at many phases against the tick grid (DNS 0..99 ms), so the connect's wait lands on a
// tick boundary in some of them (research 05: a fixed phase hides it). set(io) makes the scenario; the worst run.
template <class Set> static Lat worst(Set set, uint32_t* rtt) {
  Lat w{0, 0, 0, 0};
  for (uint32_t d = 0; d < 100; d += 7) {
    uint64_t us = 0;
    FakeNet io{us};
    set(io);
    io.dnsMs = d;
    *rtt = io.rttMs;
    Lat r = tickLateness(io, us);
    if (r.max > w.max) w.max = r.max;
    if (r.p99 > w.p99) w.p99 = r.p99;
    w.ticks += r.ticks;
    w.code = r.code;
  }
  return w;
}

static void report(const char* name, const Lat& r) {
  printf("tick lateness, %-26s max %6.1f ms  p99 %6.1f ms  ticks %u  code %d\n", name, r.max / 1000.0, r.p99 / 1000.0,
         (unsigned)r.ticks, r.code);
}

// Slow server: first byte after 3 s, then 100 B every 300 ms (a 2 KB body takes about 6 s).
static void ticks_hold_with_a_slow_server() {
  uint32_t rtt;
  Lat r = worst([](FakeNet& io) {
    io.len = answer(200, 2000, true); io.data = g_answer; io.finAt = io.len; io.firstMs = 3000; io.chunk = 100; io.gapMs = 300;
  }, &rtt);
  report("slow server", r);
  TEST_ASSERT_EQUAL_INT16(200, r.code);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(rtt * 1000 + 3000 + 2000 + 1000, r.max);   // connect + parse + a draw + slack
}

// No answer at all: the request runs into its 10 s limit; nothing but the connect ever waits.
static void ticks_hold_when_the_server_never_answers() {
  uint32_t rtt;
  Lat r = worst([](FakeNet& io) { io.len = answer(200, 10, true); io.data = g_answer; io.firstMs = 60000; }, &rtt);
  report("no answer (10 s limit)", r);
  TEST_ASSERT_EQUAL_INT16(kHttpTimeout, r.code);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(rtt * 1000 + 2000 + 1000, r.max);
}

// Cut mid-body: FIN after 900 of 2000 body bytes.
static void ticks_hold_when_cut_mid_body() {
  uint32_t rtt;
  Lat r = worst([](FakeNet& io) {
    io.len = answer(200, 2000, true); io.data = g_answer; io.finAt = io.len - 1100; io.chunk = 100; io.gapMs = 50;
  }, &rtt);
  report("cut mid-body", r);
  TEST_ASSERT_EQUAL_INT16(kHttpLost, r.code);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(rtt * 1000 + 2000 + 1000, r.max);
}

// The bound itself: a SYN nobody answers stops the loop for kHttpConnectMs, no longer.
static void ticks_late_at_most_the_connect_bound() {
  uint32_t rtt;
  Lat r = worst([](FakeNet& io) { io.stall = true; }, &rtt);
  report("connect stall", r);
  TEST_ASSERT_EQUAL_INT16(kHttpConnect, r.code);
  TEST_ASSERT_LESS_OR_EQUAL_UINT32(kHttpConnectMs * 1000u + 2000 + 1000, r.max);
  TEST_ASSERT_GREATER_THAN_UINT32(kHttpConnectMs * 1000u - 200000, r.max);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(get_with_length);
  RUN_TEST(get_without_length_reads_to_fin);
  RUN_TEST(refuses_too_big_and_other_status_unread);
  RUN_TEST(transport_failures);
  RUN_TEST(head_split_across_turns);
  RUN_TEST(ticks_hold_with_a_slow_server);
  RUN_TEST(ticks_hold_when_the_server_never_answers);
  RUN_TEST(ticks_hold_when_cut_mid_body);
  RUN_TEST(ticks_late_at_most_the_connect_bound);
  return UNITY_END();
}
