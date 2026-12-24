// The transit feature's device part (docs/adr/0010-one-model-clean-architecture.md 2.4, 2.6): the relay poll (GET /t,
// one bundle a poll, its "next" sets the wait), the area pack /area.pack and POST /api/area-pack, loading the pack into
// the face's block, and the aircraft takeover (the wide map, FlightPlan in lib/transit). Static RAM: the takeover's plan
// and its poll numbers, the pack's head; the views' state lives in the face's block while it is shown.
#include <Arduino.h>
#include <LittleFS.h>
#include <string.h>
#include <time.h>
#include "bundle.h"
#include "feature_api.h"
#include "flight_render.h"
#include "net/write_guard.h"
#include "pack.h"
#include "transit_secret.h"   // TRANSIT_HOST, TRANSIT_TOKEN: feature.py
#include "transit_view.h"

namespace {
using core::kTimeValidFrom;
const char kPackPath[] PROGMEM = "/area.pack", kTmpPath[] PROGMEM = "/area.tmp", kRoute[] PROGMEM = "/api/area-pack";
constexpr uint32_t kLimitMs = 12000, kIdleMs = 60000, kFrameMs = 1000;
constexpr uint8_t kPackAir = 2;   // pack flags: bit 0 an approach line, bit 1 the area has aircraft
struct Up { PackCheck c; File f; const char* err = nullptr; uint8_t part = 0; };

PollSlot g_slot;
FlightPlan g_fp;
FlightPath g_path{0, 0, 0, true};
uint16_t g_v;            // the pack's version, 0 without a good pack
uint8_t g_flags, g_view;  // pack flags; the view the poll in flight asks for
bool g_asking, g_block = true;
File* g_file;            // /area.pack, open while a view or the takeover reads it
Up* g_up;                // an upload under way
uint16_t g_oks, g_fails;
int16_t g_code;          // HTTP code of the last failed poll (negative: transport), 0 none
uint16_t g_ageS;
uint16_t g_restS;        // transitNextMs: the board's wait while its aircraft are asked for
uint32_t g_drawnMs, g_bandKey, g_drawMs;

template <size_t N> const char* path(const char (&p)[N], char* b) { strcpy_P(b, p); return b; }

File* pack() {
  if (g_file && *g_file) return g_file;
  char p[16];
  if (!core::fsMounted() || !LittleFS.exists(path(kPackPath, p))) return nullptr;
  delete g_file;
  g_file = new File(LittleFS.open(p, "r"));
  return *g_file ? g_file : nullptr;
}
void closePack() { delete g_file; g_file = nullptr; }

bool readAt(uint32_t off, uint8_t* out, uint32_t n) {
  File* f = pack();
  return f && f->seek(off) && (uint32_t)f->read(out, n) == n;
}
bool rows(uint8_t zoom, int16_t y, int16_t n, uint8_t* out) {
  if (y < 0 || y + n > kMapH) return false;
  return readAt(kPackHeadB + zoom * kPackMapB + (uint32_t)y * (kMapW / 4), out, (uint32_t)n * (kMapW / 4));
}
uint32_t g_labelsOff;   // where the label bitmaps start (set by load)
bool label(uint8_t id, uint8_t r0, uint8_t n, uint8_t* out) {
  const TransitState* s = transitState();
  if (!s || id >= s->nLabel) return false;
  uint32_t stride = (s->labelW[id] + 7) / 8;
  return readAt(g_labelsOff + transitLabelOff(*s, id) + r0 * stride, out, n * stride);
}

// The pack's head: its version for the poll, the approach line and flags for the takeover. "ok" or why not.
const char* head(PackHead* h) {
  File* f = pack();
  if (!f) return "none";
  uint8_t b[kPackHeadB];
  if (!f->seek(0) || (size_t)f->read(b, sizeof b) != sizeof b) return "fs";
  return packHead(b, f->size(), h);
}
void readHead() {
  PackHead h{};
  bool ok = strcmp(head(&h), "ok") == 0;
  g_v = ok ? h.v : 0;
  g_flags = ok ? h.flags : 0;
  g_path = ok && (h.flags & 1) ? FlightPath{h.pathE, h.pathN, h.hdg, false} : FlightPath{0, 0, 0, true};
  g_fp = FlightPlan();
}

// The face was entered (a new block): the pack's tables into it. A missing or odd pack leaves err set.
void load(GenHead* h) {
  TransitState& s = *genBody<TransitState>(h);
  memset(&s, 0, sizeof s);
  h->ready = kTransitReady;
  s.err = kTransitNoPack;
  PackHead ph{};
  const char* e = head(&ph);
  if (strcmp(e, "none") == 0) return;
  uint8_t* t = (uint8_t*)core::scratch();   // free outside a draw and a poll's last turn: the tables pass through
  static_assert(kRouteMax * 10u + kStopMax * 4u + kPtMax * 6u + kBoardMax + kLabelMax <= core::scratchBytes(), "the tables fit");
  if (strcmp(e, "ok") != 0 || !readAt(packTablesOff(), t, packTablesB(ph))) { s.err = kTransitBadPack; return; }
  packTables(s, ph, t);
  g_labelsOff = packTablesOff() + packTablesB(ph);
  s.rows = rows;
  s.label = label;
  s.plan = &g_fp;
}

// Every loop: a new face block is loaded; night and backlight hold the takeover.
void tick() {
  GenHead* h = transitBlock();
  if (h && h->ready != kTransitReady) { load(h); g_restS = 0; g_slot.waitMs = 0; core::invalidate(); }
  static time_t lastT = -1;
  time_t t = time(nullptr);
  if (t == lastT) return;
  lastT = t;
  struct tm tm;
  bool tv = t >= kTimeValidFrom;
  if (tv) localtime_r(&t, &tm);
  uint8_t hour = tv ? (uint8_t)tm.tm_hour : 0;
  const Settings& s = core::settings();
  bool block = settingsNight(s, tv, hour) || settingsBacklight(s, tv, hour) == 0;
  if (block && !g_block) g_fp = FlightPlan();
  g_block = block;
}

bool air() { return g_flags & kPackAir && !g_block; }   // the area has aircraft and the takeover may show them
uint32_t next(bool ok, uint32_t nextS) { return transitNextMs(g_view, transitView(), air(), ok, nextS, &g_restS); }
void query(char* out, size_t cap) {
  char vw[8];
  strcpy_P(vw, g_view == kViewMap ? PSTR("map") : g_view == kViewBoard ? PSTR("board") : PSTR("air"));
  snprintf_P(out, cap, PSTR("/t?v=%u&view=%s&k=%s"), (unsigned)g_v, vw, TRANSIT_TOKEN);
}

uint32_t poll() {
  if (!g_asking) {
    g_view = transitWants(transitView(), air(), g_restS);
    if (!TRANSIT_TOKEN[0] || !g_v || g_view == kViewNone) return kIdleMs;
    core::httpStart(TRANSIT_HOST, query, kLimitMs);
    g_asking = true;
  }
  static_assert(core::scratchBytes() >= kHttpBodyMax + 1, "scratch holds the relay body");
  char* body = (char*)core::scratch();   // lent: written only in the turn that finishes, parsed in it
  const HttpGet* r = core::httpStep(body);
  if (!r) return 0;
  g_asking = false;
  TransitState* s = transitTakes(g_view, transitView()) ? transitState() : nullptr;
  FlightFix fx[kAirMax];
  BundleOut o{kNextDefaultS, 0, 0};
  int k = -1;
  if (r->code == 409 && s) { s->err = kTransitOtherVer; core::invalidate(); }
  if (r->code == 200 && r->head.size <= (int32_t)kHttpBodyMax && r->n <= kHttpBodyMax)
    k = bundleParse(body, r->n, g_v, millis(), s, fx, kAirMax, &o);
  if (k == -2 && s) { s->err = kTransitOtherVer; core::invalidate(); }
  if (k < 0) { g_fails++; g_code = (int16_t)(r->code == 200 ? 1 : r->code); return next(false, 0); }
  g_oks++;
  g_ageS = (uint16_t)o.ageS;
  if (s && s->err == kTransitOtherVer) s->err = kTransitOk;   // the relay has this pack's area again
  if (g_view != kViewBoard) g_fp.onFix(fx, o.fxN, millis(), g_path, o.ageS * 1000);
  if (s) core::invalidate();
  return next(true, o.nextS);
}

void upChunk() {
  HTTPUpload& u = core::server().upload();
  if (u.status != UPLOAD_FILE_ABORTED && u.name != "pack") return;
  if (!g_up) g_up = new Up();
  Up& a = *g_up;
  char p[16];
  switch (u.status) {
    case UPLOAD_FILE_START:
      if (a.part) { a.part = 2; break; }   // a second part keeps the first decision
      a.part = 1;
      keepAlive(core::server().client(), 5, 2, 3);
      a.err = !headerOk(core::server()) ? "header" : !hostOk(core::server()) ? "host" : !core::fsWritable() ? "fs" : nullptr;
      if (!a.err) { a.f = LittleFS.open(path(kTmpPath, p), "w"); if (!a.f) a.err = "fs"; }
      break;
    case UPLOAD_FILE_WRITE:
      if (a.err || a.part != 1) break;
      a.c.add(u.buf, u.currentSize);
      if (a.c.got > kPackMaxB) { a.err = "size"; break; }
      if (a.f.write(u.buf, u.currentSize) != u.currentSize) a.err = "fs";
      break;
    case UPLOAD_FILE_END:
      if (a.part == 1) a.part = 2;
      break;
    case UPLOAD_FILE_ABORTED:   // the client went: no upDone follows, so nothing may be left open
      if (a.f) a.f.close();
      if (core::fsMounted()) LittleFS.remove(path(kTmpPath, p));
      delete g_up;
      g_up = nullptr;
      break;
  }
}

// POST /api/area-pack done: checked while it streamed to /area.tmp, renamed over /area.pack; the view reloads it.
void upDone() {
  Up* a = g_up;
  g_up = nullptr;
  PackHead h{};
  if (a && a->f) a->f.close();
  const char* e = !a || a->part == 0 ? (!headerOk(core::server()) ? "header" : !hostOk(core::server()) ? "host" : "no_file")
                : a->err ? a->err : a->c.end(&h);
  char p[16], q[16];
  closePack();   // renaming over an open file
  if (strcmp(e, "ok") == 0 && !LittleFS.rename(path(kTmpPath, p), path(kPackPath, q))) e = "fs";
  if (strcmp(e, "ok") != 0) {
    if (core::fsMounted()) LittleFS.remove(path(kTmpPath, p));
    char b[40];
    snprintf_P(b, sizeof b, PSTR("{\"error\":\"%s\"}"), e);
    core::server().send(strcmp(e, "header") == 0 || strcmp(e, "host") == 0 ? 403 : strcmp(e, "fs") == 0 ? 500 : 400, "application/json", b);
  } else {
    char b[40];
    snprintf_P(b, sizeof b, PSTR("{\"saved\":true,\"v\":%u}"), (unsigned)h.v);
    core::server().send(200, "application/json", b);
  }
  readHead();
  if (GenHead* g = transitBlock()) g->ready = 0;   // the view shown now loads the pack there is
  g_slot.waitMs = 0;
  delete a;
}

void begin() {
  readHead();
  closePack();
  char p[16];
  core::server().on(path(kRoute, p), HTTP_POST, upDone, upChunk);
}

// The takeover screen: the wide map in bands of kRows, read from the pack into the tile buffer's tail.
void drawFlight(uint32_t now, bool all) {
  constexpr int16_t kRows = 13;
  static_assert(sizeof(uint16_t) * kScreenW * kRows + kRows * (kMapW / 4) <= core::scratchBytes(), "map rows fit behind the band");
  uint16_t* tile = core::scratch();
  uint8_t* mrow = (uint8_t*)(tile + kScreenW * kRows);
  uint32_t t0 = micros();
  uint32_t key = flightBandsKey(g_fp);
  if (all || key != g_bandKey) {
    g_bandKey = key;
    for (const Rect& r : {Rect{0, 0, kScreenW, kFlightTop}, Rect{0, kFlightTop + kFlightH, kScreenW, kPaintH - kFlightTop - kFlightH}})
      for (int16_t y = r.y; y < r.y + r.h; y += kTileRows) {
        Rect band{0, y, kScreenW, (int16_t)(r.y + r.h - y < kTileRows ? r.y + r.h - y : kTileRows)};
        flightBands(g_fp, band, tile);
        core::push(band, tile);
      }
  }
  constexpr int16_t kX = (kMapW - kFlightW) / 2, kY = (kMapH - kFlightH) / 2;   // the window round the origin
  for (int16_t y = kFlightTop; y < kFlightTop + kFlightH; y += kRows) {
    int16_t h = kFlightTop + kFlightH - y < kRows ? kFlightTop + kFlightH - y : kRows;
    const uint8_t* map = g_v && rows(1, kY + y - kFlightTop, h, mrow) ? mrow : nullptr;
    Rect band{0, y, kScreenW, h};
    flightRender(g_fp, now, map, band, tile, kMapW / 4, kX);
    core::push(band, tile);
  }
  g_drawMs = (micros() - t0) / 1000;
  g_drawnMs = now;
}

bool step(uint32_t now) {
  if (!g_fp.step(now, g_block)) return false;
  g_drawnMs = 0;
  if (g_fp.mode == FlightMode::Clock && !transitBlock()) closePack();
  return true;
}
uint8_t shows() {
  return g_fp.mode == FlightMode::Flight ? kShowTakeover : g_fp.mode == FlightMode::Preview ? kShowOverlay : kShowNone;
}
void takeover(uint32_t now, bool all) {
  if (all || now - g_drawnMs >= kFrameMs) drawFlight(now, all);
}
void overlay(Rect band, uint16_t* buf) { flightBadge(g_fp, band, buf); }   // the strip over the clock

// tr_err: the view's state (0 ok, 1 no pack, 2 bad pack, 3 the relay's area is another version; -1 no view shown).
void diag(DiagOut& d) {
  const TransitState* s = transitState();
  d.addP(PSTR(",\"tr_v\":%u,\"tr_err\":%d,\"tr_view\":%u,\"tr_oks\":%u,\"tr_fails\":%u,\"tr_code\":%d,\"tr_age_s\":%u,"
              "\"tr_veh\":%u,\"tr_dep\":%u,\"fl_mode\":%u,\"fl_draw_ms\":%lu"),
         (unsigned)g_v, s ? (int)s->err : -1, (unsigned)transitView(), (unsigned)g_oks, (unsigned)g_fails, (int)g_code,
         (unsigned)g_ageS, s ? (unsigned)s->nVeh : 0u, s ? (unsigned)s->nDep : 0u, (unsigned)g_fp.mode, (unsigned long)g_drawMs);
}

// Off for a reason only the owner can fix (build or pack): a warning.
uint8_t status(const char** why) {
  if (!TRANSIT_TOKEN[0]) { *why = "no_token"; return kStatusWarning; }
  if (!g_v) { *why = "no_pack"; return kStatusWarning; }
  return kStatusOk;
}
}  // namespace

//                         name       setup  loop  poll  slot     diag  status  frame    step  shows  takeover  overlay  overlayBox
SMALLTV_FEATURE(transit) = {"transit", begin, tick, poll, &g_slot, diag, status, nullptr, step, shows, takeover, overlay, {0, 0, kScreenW, kBadgeH}};
