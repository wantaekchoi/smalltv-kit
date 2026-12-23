#include <lwip/dns.h>
#include <Arduino.h>
#include <stdarg.h>
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include <lwip/priv/tcp_priv.h>   // tcp_active_pcbs, tcp_tw_pcbs: lwIP's own lists, read here (no RAM of ours)
#include "diag_api.h"
#include "board.h"
#include "feature_api.h"
#include "rtc_diag.h"
#include "app/normal.h"
#include "display/st7789.h"
#include "net/lan_update.h"
#include "net/screen_api.h"
#include "gen_kit.h"
#include "face_rotate.h"
#include "frame_ring.h"
#include "write_guard.h"

#if !defined(RECOVERY_PASS_FP)
#error "RECOVERY_PASS_FP must come from tools/secrets.py"
#endif
#ifdef RECOVERY_PASS_DUMMY
static constexpr int kDummy = 1;
#else
static constexpr int kDummy = 0;
#endif

static uint32_t g_boots;
static const SettingsStore* g_store;
static char* g_buf;
static size_t g_cap;

void DiagOut::add(const char* fmt, ...) {
  if (n < 0 || (size_t)n >= cap) return;
  va_list ap; va_start(ap, fmt);
  int k = vsnprintf(buf + n, cap - n, fmt, ap);
  va_end(ap);
  n = k < 0 ? -1 : n + k;
}

void DiagOut::addP(PGM_P fmt, ...) {
  if (n < 0 || (size_t)n >= cap) return;
  va_list ap; va_start(ap, fmt);
  int k = vsnprintf_P(buf + n, cap - n, fmt, ap);
  va_end(ap);
  n = k < 0 ? -1 : n + k;
}

static unsigned pcbs(const tcp_pcb* p) {
  unsigned n = 0;
  for (; p; p = p->next) n++;
  return n;
}

// Op microbench (measurement mode, ?ops=1): cycles per call of the software ops the faces' hot loops call
// (docs/reference/face-budget.ko.md 기계어 확인), loop overhead taken out: the least of 3 runs of 32 calls. Inputs and outputs are
// volatile locals, so nothing folds and no RAM is static. Division cost depends on the operands (the helpers loop
// over the quotient's bits): these are a pixel-sized numerator over a byte-sized divisor, as in x * 255 / h.
template <class F> static uint32_t runCycles(F f) {
  uint32_t best = 0xFFFFFFFFu;
  for (uint32_t r = 0; r < 3; r++) {
    uint32_t c0 = ESP.getCycleCount();
    for (uint32_t i = 0; i < 32; i++) f(r * 32 + i);
    uint32_t c = ESP.getCycleCount() - c0;
    if (c < best) best = c;
  }
  return best;
}
#if defined(ESP32)
extern "C" char _rodata_start, _rodata_end;   // a span of flash-mapped data for the miss reads
#define _irom0_text_start _rodata_start
#define _irom0_text_end _rodata_end
#else
extern "C" char _irom0_text_start, _irom0_text_end;   // the image in flash (eagle.app.v6.common.ld.h)
#endif
static void addOps(DiagOut& d) {
  volatile uint32_t ua = 58650, ub = 230, uo;
  volatile int32_t sa = -58650, sb = 230, so;
  volatile uint64_t la = 0x123456789ull, lb = 0x9abcdefull, lo;
  const uint32_t* cached = (const uint32_t*)(void*)&addOps;
  uint32_t span = (uint32_t)(&_irom0_text_end - &_irom0_text_start) / 96 & ~3u;   // 96 reads 5 KB+ apart: misses
  const char* rom = &_irom0_text_start;
  uint32_t base = runCycles([&](uint32_t) { uo = ua ^ ub; });
  auto per = [base](uint32_t c) { return c > base ? (c - base + 16) / 32 : 0u; };
  d.addP(PSTR(",\"ops\":{\"udiv\":%lu,\"sdiv\":%lu,\"umod\":%lu,\"smod\":%lu,\"mul32\":%lu,\"mul64\":%lu,\"flash_hit\":%lu,"
              "\"flash_miss\":%lu,\"loop\":%lu}"),
         (unsigned long)per(runCycles([&](uint32_t) { uo = ua / ub; })),
         (unsigned long)per(runCycles([&](uint32_t) { so = sa / sb; })),
         (unsigned long)per(runCycles([&](uint32_t) { uo = ua % ub; })),
         (unsigned long)per(runCycles([&](uint32_t) { so = sa % sb; })),
         (unsigned long)per(runCycles([&](uint32_t) { uo = ua * ub; })),
         (unsigned long)per(runCycles([&](uint32_t) { lo = la * lb; })),
         (unsigned long)per(runCycles([&](uint32_t) { uo = pgm_read_dword(cached); })),
         (unsigned long)per(runCycles([&](uint32_t i) { uo = pgm_read_dword(rom + i * span); })),
         (unsigned long)((base + 16) / 32));
  (void)uo; (void)so; (void)lo;
}

// GET /api/diag?frames=1: measurement mode and the frame ring alone (frame_ring.h), oldest first; frame k of n has
// number seq - n + k. cy_unit: cycles per step/draw/push unit. ops=1 adds the microbench while measuring.
// Worst case: head 130 + 20 frames x 40 ("[65535,65535,65535,65535,255,255,65535],") + ops 9 x 22 + 2 ~ 1,130 B.
static constexpr uint32_t kFramesWorst = 130 + kFrameRingN * 40 + 9 * 22 + 2;
static_assert(kFramesWorst < 2048, "the frames reply fits the 2,048 B diag buffer");
static void handleFrames(ESP8266WebServer& server) {
  DiagOut d{g_buf, g_cap, 0};
  int8_t m = normalMeasureFace();
  char face[16] = "off";
  if (m >= 0) memcpy_P(face, kFaces[m].name, sizeof face);
  const FrameRing<kFrameRingN>& r = normalFrames();
  d.addP(PSTR("{\"measure\":\"%.15s\",\"cpu_mhz\":%u,\"up_ms\":%lu,\"busy_pct\":%u,\"seq\":%lu,\"cy_unit\":256,\"frames\":["), face,
        (unsigned)ESP.getCpuFreqMHz(), (unsigned long)millis(), (unsigned)normalDisplayDiag().busyPct, (unsigned long)r.seq);
  for (uint32_t s = r.first(); s < r.seq; s++) {
    const FrameCost& c = r.at(s);
    d.addP(PSTR("%s[%u,%u,%u,%u,%u,%u,%u]"), s == r.first() ? "" : ",", c.step, c.draw, c.push, c.px, c.bands, c.rects, c.dtMs);
  }
  d.addP(PSTR("]"));
  if (m >= 0 && server.hasArg("ops")) addOps(d);
  d.addP(PSTR("}"));
  if (d.n < 0 || (size_t)d.n >= d.cap) { server.send(500, "text/plain", F("diag overflow")); return; }
  server.send(200, "application/json", d.buf);
}

// POST /api/measure?face=<kFaces name>|off (write_guard.h).
static void handleMeasure(ESP8266WebServer& server) {
  if (denyWrite(server)) return;
  if (!normalMeasure(server.arg("face").c_str())) { server.send(400, "application/json", F("{\"error\":\"face\"}")); return; }
  char b[40];
  snprintf_P(b, sizeof b, PSTR("{\"measure\":\"%s\"}"), server.arg("face").c_str());
  server.send(200, "application/json", b);
}

static void handleDiag(ESP8266WebServer& server) {
  if (server.hasArg("frames")) { handleFrames(server); return; }
  DiagOut d{g_buf, g_cap, 0};   // the buffer is lent by normal.cpp: off the 4 KB loop stack and out of .bss
#if defined(ESP32)
  // No ESP8266 SDK figures here: reset is the rst number (rtc_diag), vcc/phy/strap 0, frag = 100 - largest/free.
  char reset[4]; snprintf(reset, sizeof reset, "%lu", (unsigned long)rtcDiag().rst);
  uint32_t fr = ESP.getFreeHeap(), big = heap_caps_get_largest_free_block(MALLOC_CAP_8BIT);
  unsigned frag = fr ? (unsigned)(100 - big * 100 / fr) : 0, vcc = 0; int phy = 0; unsigned long strap = 0;
  const char* resetS = reset;
#else
  String reset = ESP.getResetReason();
  unsigned frag = ESP.getHeapFragmentation(), vcc = ESP.getVcc(); int phy = (int)WiFi.getPhyMode();
  unsigned long strap = (GPI >> 16) & 0xFFFF;
  const char* resetS = reset.c_str();
#endif
  IPAddress ip = WiFi.localIP();
  const DiagState& r = rtcDiag();
  d.add(
      "{\"fw\":\"t5\",\"board\":\"" FW_BOARD "\",\"build\":\"%s %s\",\"rev\":\"%s\",\"boots\":%lu,\"reset\":\"%s\",\"up\":%lu,"
      "\"heap\":%lu,\"frag\":%u,\"vcc\":%u,\"bl\":\"1kHz\",\"rssi\":%d,\"ch\":%d,\"ip\":\"%u.%u.%u.%u\","
      "\"phy\":%d,\"strap\":%lu,\"rp\":\"%s\",\"dummy\":%d,\"seq\":%lu,\"wifi\":\"%s\",\"attempts\":%lu,"
      "\"rst\":%lu,\"soft\":%lu,\"st\":\"0x%08lx\",\"flags\":[",
      __DATE__, __TIME__, GIT_REV, (unsigned long)g_boots, resetS,
      (unsigned long)(millis() / 1000UL), (unsigned long)ESP.getFreeHeap(),
      frag, vcc,
      (int)WiFi.RSSI(), (int)WiFi.channel(), ip[0], ip[1], ip[2], ip[3], phy,
      strap, RECOVERY_PASS_FP,
      kDummy, (unsigned long)g_store->seq(), normalWifiName(), (unsigned long)r.ring.attempts,
      (unsigned long)r.rst, (unsigned long)r.softResets,
      (unsigned long)(r.bootFlags << 16 | r.wifiFlags));
  const char* sep = "";
  for (uint32_t b = 0; b < sizeof rtcmap::kBootFlagNames / sizeof *rtcmap::kBootFlagNames; b++)
    if (r.bootFlags & (1u << b)) { d.add("%s\"%s\"", sep, rtcmap::kBootFlagNames[b]); sep = ","; }
  for (uint32_t b = 0; b < sizeof rtcmap::kWifiFlagNames / sizeof *rtcmap::kWifiFlagNames; b++)
    if (r.wifiFlags & (1u << b)) { d.add("%s\"%s\"", sep, rtcmap::kWifiFlagNames[b]); sep = ","; }
  d.add("]");
  if (r.bootFlags & rtcmap::kExcSaved)
    d.add(",\"exc\":{\"cause\":%lu,\"epc1\":\"0x%08lx\",\"excvaddr\":\"0x%08lx\"}",
        (unsigned long)r.exccause, (unsigned long)r.epc1, (unsigned long)r.excvaddr);
  d.add(",\"drops\":[");
  for (uint32_t i = 0; i < r.ring.size(); i++)
    d.add("%s[%lu,%lu]", i ? "," : "", (unsigned long)r.ring.upS(i), (unsigned long)r.ring.reason(i));
  d.add("]");
  const DisplayDiag& dd = normalDisplayDiag();
  d.add(
      ",\"spi_hz\":%lu,\"draw_ms_last\":%lu,\"draw_ms_max\":%lu,\"busy_pct\":%u,\"ntp\":%d,"
      "\"fs\":\"%s\",\"screen\":\"%s\",\"screen_dropped\":%u,\"spi20_full_ms\":%lu,\"spi40_full_ms\":%lu,\"gen_nomem\":%u",
      (unsigned long)displaySpiHz(), (unsigned long)dd.drawLast, (unsigned long)dd.drawMax,
      (unsigned)dd.busyPct, dd.timeValid ? 1 : 0, screenFsName(), screenFromFile() ? "file" : "default",
      (unsigned)screenDropped(), (unsigned long)dd.spi20Full, (unsigned long)dd.spi40Full, (unsigned)genNoMem());
  // TCP PCBs now (this request's own is one of the active), and the shared HTTP client's failed connects (docs/reference/budgets.ko.md).
  d.addP(PSTR(",\"tcp_active\":%u,\"tcp_tw\":%u,\"http_conn_fails\":%u,\"http_last\":%d,\"dns0\":\"%s\""), pcbs(tcp_active_pcbs),
        pcbs(tcp_tw_pcbs), (unsigned)core::httpConnFails(), (int)core::httpLast(), ipaddr_ntoa(dns_getserver(0)));
  for (uint8_t i = 0; i < featureCount(); i++) if (auto diag = featureFn(i, &Feature::diag)) diag(d);
  char face[16];
  normalFace(face);
  d.add(",\"fw_seq\":%lu,\"upd_last\":\"%s\",\"face\":\"%s\"", (unsigned long)FW_SEQ, lanUpdateLast(), face);
  time_t now = time(nullptr);   // when this answer was made: a pasted body keeps it, the headers (no Date) do not
  d.addP(PSTR(",\"now\":%lu"), now >= core::kTimeValidFrom ? (unsigned long)now : 0UL);
  d.addP(PSTR(",\"bin_max\":%lu"), (unsigned long)board::kBinMax);   // what POST /update takes: lan-update.sh picks the image by it
  d.addP(PSTR(",\"features\":{"));   // each feature's status (ESPHome's component status)
  for (uint8_t i = 0; i < featureCount(); i++) {
    Feature f = featureAt(i);
    const char* why = nullptr;
    uint8_t st = f.status ? f.status(&why) : (uint8_t)kStatusOk;
    const char* sep = i ? "," : "", *colon = why ? ":" : "";
    why = why ? why : "";
    if (st == kStatusOk) d.addP(PSTR("%s\"%s\":\"ok%s%s\""), sep, f.name, colon, why);
    else if (st == kStatusWarning) d.addP(PSTR("%s\"%s\":\"warning%s%s\""), sep, f.name, colon, why);
    else d.addP(PSTR("%s\"%s\":\"error%s%s\""), sep, f.name, colon, why);
  }
  d.add("}}");   // features, then the reply
  if (d.n < 0 || (size_t)d.n >= d.cap) {
    server.send(500, "text/plain", F("diag overflow"));
    return;
  }
  server.send(200, "application/json", d.buf);
}

void diagBegin(ESP8266WebServer& server, uint32_t boots, const SettingsStore& store, char* scratch, size_t cap) {
  g_buf = scratch; g_cap = cap < 2048 ? cap : 2048;
  g_boots = boots;
  g_store = &store;
  server.on("/api/diag", HTTP_GET, [&server] { handleDiag(server); });
  server.on("/api/measure", HTTP_POST, [&server] { handleMeasure(server); });
}
