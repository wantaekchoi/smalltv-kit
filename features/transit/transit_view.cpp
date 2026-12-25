#include "transit_view.h"
#include "flight_render.h"
#include "text.h"
#include "ui_tokens.h"

// The two views (docs/adr/0010-one-model-clean-architecture.md 2.6). L2: drawn from the face's state block only; the
// map rows and label bitmaps come through the block's two functions (feature.cpp reads them from /area.pack).
namespace {
// Near-map palette (studio/area.py PAL): land, water, other rail, the area's routes; dark, light (a paper map).
const uint16_t kPal[2][4] PROGMEM = {{0x0000, 0x1189, 0x39E8, 0x6BB0}, {0xEF5C, 0xAE7C, 0xC618, 0x8C51}};
constexpr int16_t kBandH = 20, kTop = kBandH, kW = 240, kH = 190, kCx = 120, kCy = kTop + kH / 2;
constexpr int16_t kX0 = kMapW / 2 - kCx, kY0 = kMapH / 2 - kH / 2;   // the map pixel under the window's top-left
constexpr int16_t kBandX = 6, kDotR = 4, kRowH = 24, kBigRowH = 72;   // kBigRowH: the route over the time, both at 2x
constexpr uint8_t kBoardAir = 2;     // the board: at most this many aircraft rows
constexpr uint32_t kPageMs = 5000;   // the board: one stop a page while it has two or more
static_assert(kBoardMax * kPageMs <= 30000, "the rotation's shortest turn (face_rotate.h kRotate30s) shows every page");
// An aircraft on the map: the takeover's icon at 11 px with a 2 px outline, a tick 4 px ahead of its nose; drawn only
// when the whole of it is inside the window.
constexpr int16_t kAirPx = 11, kAirHalf = (kAirPx + 4) / 2 + 2, kAirTick = 4;
constexpr Rect mapRect() { return {0, kTop, kW, kH}; }   // a function: a const Rect would sit in RAM

const char kWifiTxt[] PROGMEM = "와이파이 끊김", kNoPackTxt[] PROGMEM = "NO MAP", kBadTxt[] PROGMEM = "BAD MAP",
           kVerTxt[] PROGMEM = "MAP VER", kNoStopTxt[] PROGMEM = "NO STOP", kMinTxt[] PROGMEM = " MIN", kNowTxt[] PROGMEM = "NOW", kSecTxt[] PROGMEM = " S";
const char* P(const char* p, char* b, int cap = 24) {
  int i = 0;
  for (; i < cap - 1 && (b[i] = (char)pgm_read_byte(p + i)); i++) {}
  b[i] = 0;
  return b;
}

bool loaded(const GenHead* h) { return h && h->ready == kTransitReady; }
uint16_t role(bool light, uint16_t c) { return light ? uiLightOf(c) : c; }
bool meets(Rect a, Rect b) { return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h; }

void put(Rect area, uint16_t* buf, int32_t x, int32_t y, uint16_t c, Rect clip) {
  if (x < clip.x || y < clip.y || x >= clip.x + clip.w || y >= clip.y + clip.h) return;
  if (x < area.x || y < area.y || x >= area.x + area.w || y >= area.y + area.h) return;
  buf[(y - area.y) * area.w + (x - area.x)] = c;
}

uint16_t routeColor(const TransitState& s, uint8_t r, bool light) {
  return r < s.nRoute ? (light ? s.route[r].light : s.route[r].dark) : role(light, kUiFg);
}

// A label at (x, y) (top-left), z times its size (1, 2): a pack bitmap read for the rows of area it meets, or a bundle
// text in the device font.
int16_t labelW(const TransitState& s, uint8_t id) {
  if (const char* t = transitText(s, id)) return textWidth(kText16, t);
  return id < s.nLabel ? s.labelW[id] : 0;
}
void drawLabel(const TransitState& s, uint8_t id, int16_t x, int16_t y, uint16_t c, Rect clip, Rect area, uint16_t* buf, uint8_t z = 1) {
  if (const char* t = transitText(s, id)) { drawTextIn(z > 1 ? kText32 : kText16, x, y, t, c, clip, area, buf); return; }
  if (id >= s.nLabel || !s.label) return;
  int32_t r0 = area.y > y ? (area.y - y) / z : 0, r1 = (area.y + area.h - y + z - 1) / z;
  if (r1 > kLabelH) r1 = kLabelH;
  if (r1 <= r0) return;
  const uint8_t w = s.labelW[id], stride = (uint8_t)((w + 7) / 8);
  uint8_t rows[kLabelH * (kLabelW / 8)];
  if (!s.label(id, (uint8_t)r0, (uint8_t)(r1 - r0), rows)) return;
  for (int32_t r = r0; r < r1; r++)
    for (int32_t k = 0; k < w; k++)
      if (rows[(r - r0) * stride + k / 8] >> (7 - k % 8) & 1)
        for (int32_t j = 0; j < z * z; j++) put(area, buf, x + k * z + j % z, y + r * z + j / z, c, clip);
}

// A real-time vehicle: a dot ringed by the land; an estimated one: a dashed ring faded halfway to the land.
void marker(Rect area, uint16_t* buf, int32_t cx, int32_t cy, uint16_t c, uint16_t land, bool est) {
  const int32_t r2 = kDotR * kDotR, o2 = (kDotR + 1) * (kDotR + 1) + 1, i2 = (kDotR - 2) * (kDotR - 2);
  uint16_t fade = mix565(land, c, 10);
  for (int32_t dy = -kDotR - 1; dy <= kDotR + 1; dy++)
    for (int32_t dx = -kDotR - 1; dx <= kDotR + 1; dx++) {
      int32_t d2 = dx * dx + dy * dy;
      if (d2 > o2) continue;
      if (!est) { put(area, buf, cx + dx, cy + dy, d2 <= r2 ? c : land, mapRect()); continue; }
      if (d2 <= i2) continue;
      int sector = (dx >= 0) * 4 + (dy >= 0) * 2 + ((dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy));
      if (sector == 0 || sector == 3 || sector == 5 || sector == 6) put(area, buf, cx + dx, cy + dy, fade, mapRect());
    }
}

// Which way it goes: a wedge on the track just ahead of the marker. Returns the box marker and wedge cover.
constexpr int32_t kArrowBase = kDotR + 1, kArrowTip = kDotR + 7, kArrowHalf = 3;
Rect arrow(Rect area, uint16_t* buf, int32_t cx, int32_t cy, int32_t dx, int32_t dy, uint16_t c, uint16_t land) {
  int32_t ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, len = ax > ay ? ax + ay * 3 / 8 : ay + ax * 3 / 8;
  Rect box = {(int16_t)(cx - kDotR - 1), (int16_t)(cy - kDotR - 1), 2 * kDotR + 3, 2 * kDotR + 3};
  if (!len) return box;
  const int32_t ux = dx * 64 / len, uy = dy * 64 / len, L = kArrowTip - kArrowBase;
  const int32_t tx = cx + ux * (kArrowTip + 1) / 64, ty = cy + uy * (kArrowTip + 1) / 64;
  box = cover(box, {(int16_t)(tx - kArrowHalf - 1), (int16_t)(ty - kArrowHalf - 1), 2 * kArrowHalf + 3, 2 * kArrowHalf + 3});
  for (int32_t py = -kArrowTip - 1; py <= kArrowTip + 1; py++)
    for (int32_t px = -kArrowTip - 1; px <= kArrowTip + 1; px++) {
      int32_t along = px * ux + py * uy, across = px * uy - py * ux;
      if (across < 0) across = -across;
      if (along < kArrowBase * 64) continue;
      if (along <= kArrowTip * 64 && across * L <= kArrowHalf * (kArrowTip * 64 - along)) put(area, buf, cx + px, cy + py, c, mapRect());
      else if (across * L <= (kArrowHalf + 1) * ((kArrowTip + 1) * 64 - along)) put(area, buf, cx + px, cy + py, land, mapRect());
    }
  return box;
}

uint32_t ageMin(const TransitState* s, uint32_t ms) { return s && s->polls ? (ms - s->atMs) / 60000 : 0; }

// The top band (the time, the sources) and the bottom band (what is wrong, else the data's age from 5 minutes).
void bands(const TransitState* s, const Frame& f, bool light, Rect area, uint16_t* buf, int16_t bottom, bool board = false) {
  const uint16_t bg = role(light, kUiBg), fg = role(light, kUiFg), muted = role(light, kUiMuted), rule = role(light, kUiLine);
  const int16_t ty = (kBandH - kText16.h) / 2;
  fillRect(area, buf, clipRect(area, {0, 0, kScreenW, kBandH}), bg);
  fillRect(area, buf, clipRect(area, {0, bottom, kScreenW, (int16_t)(kPaintH - bottom)}), bg);
  fillRect(area, buf, clipRect(area, {0, kBandH - 1, kScreenW, 1}), rule);
  fillRect(area, buf, clipRect(area, {0, bottom, kScreenW, 1}), rule);
  char hm[6] = {'-', '-', ':', '-', '-', 0};
  if (f.timeValid) { hm[0] = (char)('0' + f.hh / 10); hm[1] = (char)('0' + f.hh % 10); hm[3] = (char)('0' + f.mm / 10); hm[4] = (char)('0' + f.mm % 10); }
  drawText(kText16, kBandX, ty, hm, fg, area, buf);
  if (s && s->src[0]) drawText(kText16, (int16_t)(kScreenW - kBandX - textWidth(kText16, s->src)), ty, s->src, muted, area, buf);
  char msg[24] = {0};
  const char* m = f.wifiLost ? kWifiTxt : !s || s->err == kTransitNoPack ? kNoPackTxt : s->err == kTransitBadPack ? kBadTxt
                : s->err == kTransitOtherVer ? kVerTxt : board && !s->nBoard ? kNoStopTxt : nullptr;
  if (m) P(m, msg);
  else if (uint32_t a = ageMin(s, f.ms); a >= 5) {
    int n = 0, k = 0;
    char d[6];
    for (uint32_t v = a > 999 ? 999 : a; n == 0 || v; v /= 10) d[n++] = (char)('0' + v % 10);
    while (n) msg[k++] = d[--n];
    P(kMinTxt, msg + k, 8);
  }
  if (msg[0]) drawText(kText16, (int16_t)(kScreenW - kBandX - textWidth(kText16, msg)), bottom + 1 + ty, msg, role(light, kUiWarn), area, buf);
}

void mapDraw(const Item&, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  const bool light = uiThemeLight(f);
  GenHead* h = transitBlock();
  TransitState* s = loaded(h) ? genBody<TransitState>(h) : nullptr;
  bands(s, f, light, area, buf, kTop + kH);
  Rect mr = clipRect(area, mapRect());
  if (!mr.w) return;
  const uint16_t land = pgm_read_word(&kPal[light][0]), cross = role(light, kUiFg);
  const bool map = s && s->err != kTransitNoPack && s->err != kTransitBadPack && s->rows;
  constexpr int16_t kChunk = 4;
  uint8_t rows[kChunk * (kMapW / 4)];   // 320 B of stack: four map rows at a time
  for (int16_t y = mr.y; y < mr.y + mr.h; y += kChunk) {
    int16_t n = mr.y + mr.h - y < kChunk ? (int16_t)(mr.y + mr.h - y) : kChunk;
    bool got = map && s->rows(0, (int16_t)(kY0 + y - kTop), n, rows);
    for (int16_t j = 0; j < n; j++) {
      int32_t sy = y + j;
      uint16_t* row = &buf[(sy - area.y) * area.w - area.x];
      for (int32_t sx = mr.x; sx < mr.x + mr.w; sx++) {
        uint16_t c = land;
        if (got) {
          int32_t mx = sx + kX0;
          c = pgm_read_word(&kPal[light][(rows[j * (kMapW / 4) + mx / 4] >> (6 - 2 * (mx % 4))) & 3]);
        }
        int32_t dx = sx - kCx, dy = sy - kCy;
        if ((dx == 0 && dy >= -3 && dy <= 3) || (dy == 0 && dx >= -3 && dx <= 3)) c = cross;   // the origin
        row[sx] = c;
      }
    }
  }
  if (!s) return;
  const uint16_t ring = role(light, kUiMuted);
  // Vehicles, from the whole second (every band of a frame agrees): estimated markers, real-time over them, labels.
  uint32_t now = f.ms / 1000 * 1000;
  constexpr uint8_t kTakenMax = kVehMax + 2 * kAirMax + kStopMax;   // vehicle labels, aircraft and theirs, stop names
  Rect dot[kVehMax], taken[kTakenMax];
  uint8_t nDot = 0, nTaken = 0;
  for (int pass = 0; pass < 3; pass++)
    for (uint8_t i = 0; i < s->nVeh; i++) {
      const Vehicle& v = s->veh[i];
      bool est = !(v.flags & kFlagLive);
      if (pass < 2 && est != (pass == 0)) continue;
      int32_t x, y, dx, dy;
      if (!transitPos(*s, v, now, &x, &y, &dx, &dy)) continue;
      x -= kX0; y = y - kY0 + kTop;
      if (x < -40 || x > kW + 40 || y < kTop - 20 || y > kTop + kH + 20) continue;
      uint16_t c = routeColor(*s, v.route, light);
      if (pass < 2) {
        marker(area, buf, x, y, c, land, est);
        if (nDot < kVehMax) dot[nDot++] = arrow(area, buf, x, y, dx, dy, est ? mix565(land, c, 10) : c, land);
        continue;
      }
      if (x < 0 || x >= kW || y < kTop || y >= kTop + kH || v.head == kLabelNone) continue;
      int16_t w = labelW(*s, v.head), lx = (int16_t)(x + kDotR + 3), ly = (int16_t)(y - kLabelH / 2);
      if (lx + w > kW - 2) lx = (int16_t)(x - kDotR - 3 - w);
      Rect r = {lx, ly, w, kLabelH};
      bool free = true;
      for (uint8_t k = 0; k < nTaken && free; k++) free = !meets(taken[k], r);
      if (!free) continue;
      taken[nTaken++] = r;
      drawLabel(*s, v.head, lx, ly, est ? mix565(land, c, 10) : c, mapRect(), area, buf);
    }
  // Aircraft inside the window (the bundle's air rows, moved on along their track): the icon coloured by altitude as
  // on the takeover, turned to the track with a tick ahead of the nose, and the callsign beside it where it is free.
  for (uint8_t i = 0; i < s->nAir; i++) {
    const Vehicle& v = s->air[i];
    int32_t x, y;
    if (!transitAirPos(*s, v, now, &x, &y)) continue;
    x -= kX0; y = y - kY0 + kTop;
    if (x < kAirHalf || x >= kW - kAirHalf || y < kTop + kAirHalf || y >= kTop + kH - kAirHalf) continue;
    const uint16_t c = flightAltColor((int32_t)v.free.altHft * 100, light);
    const int16_t trk = v.free.trk < 0 ? 0 : v.free.trk;
    flightIcon(x, y, trk, kAirPx + 4, land, area, buf);
    flightIcon(x, y, trk, kAirPx, c, area, buf);
    if (v.free.trk >= 0)
      for (int32_t r = kAirPx / 2 + 2; r <= kAirPx / 2 + 1 + kAirTick; r++)
        put(area, buf, x + (r * sinQ14(trk) + 8192) / 16384, y - (r * cosQ14(trk) + 8192) / 16384, c, mapRect());
    Rect box = {(int16_t)(x - kAirHalf), (int16_t)(y - kAirHalf), 2 * kAirHalf + 1, 2 * kAirHalf + 1};
    taken[nTaken++] = box;
    if (v.head == kLabelNone) continue;
    int16_t w = labelW(*s, v.head), lx = (int16_t)(x + kAirHalf + 1), ly = (int16_t)(y - kLabelH / 2);
    if (lx + w > kW - 2) lx = (int16_t)(x - kAirHalf - 1 - w);
    Rect r = {lx, ly, w, kLabelH};
    bool free = lx >= 1 && ly >= kTop + 1 && ly + kLabelH <= kTop + kH - 1;
    for (uint8_t k = 0; k < nTaken && free; k++) free = !meets(taken[k], r);
    if (!free) continue;
    taken[nTaken++] = r;
    drawLabel(*s, v.head, lx, ly, c, mapRect(), area, buf);
  }
  // Stops: a small ring, the name beside it (right, else left) where no vehicle or other label is.
  for (uint8_t i = 0; i < s->nStop; i++) {
    const Stop& st = s->stop[i];
    if (st.pt >= s->nPt) continue;
    int32_t cx = s->ptX[st.pt] - kX0, cy = s->ptY[st.pt] - kY0 + kTop;
    if (cx < -8 || cx > kW + 8 || cy < kTop - 8 || cy > kTop + kH + 8) continue;
    for (int32_t dy = -3; dy <= 3; dy++)
      for (int32_t dx = -3; dx <= 3; dx++) {
        int32_t d2 = dx * dx + dy * dy;
        if (d2 >= 5 && d2 <= 10) put(area, buf, cx + dx, cy + dy, ring, mapRect());
      }
    int16_t w = labelW(*s, st.label);
    const int16_t at[2] = {(int16_t)(cx + 6), (int16_t)(cx - 6 - w)};
    for (int16_t lx : at) {
      Rect r = {lx, (int16_t)(cy - kLabelH / 2), w, kLabelH};
      bool free = w && lx >= 1 && lx + w <= kW - 1 && r.y >= kTop + 1 && r.y + r.h <= kTop + kH - 1;
      for (uint8_t k = 0; k < nDot && free; k++) free = !meets(dot[k], r);
      for (uint8_t k = 0; k < nTaken && free; k++) free = !meets(taken[k], {(int16_t)(r.x - 4), r.y, (int16_t)(r.w + 8), r.h});
      if (!free) continue;
      if (nTaken < kTakenMax) taken[nTaken++] = r;
      for (int8_t e = 0; e < 4; e++)
        drawLabel(*s, st.label, (int16_t)(lx + (e == 0) - (e == 1)), (int16_t)(r.y + (e == 2) - (e == 3)), land, mapRect(), area, buf);
      drawLabel(*s, st.label, lx, r.y, ring, mapRect(), area, buf);
      break;
    }
  }
}

// "12 MIN", "45 S", "NOW": what is left of a departure.
void left(int32_t sec, char* out) {
  char d[8];
  int n = 0, k = 0;
  if (sec <= 0) { P(kNowTxt, out, 8); return; }
  uint32_t v = sec >= 60 ? (uint32_t)(sec / 60) : (uint32_t)sec;
  for (; n == 0 || v; v /= 10) d[n++] = (char)('0' + v % 10);
  while (n) out[k++] = d[--n];
  P(sec >= 60 ? kMinTxt : kSecTxt, out + k, 8);
}

// An aircraft's row on the board: a small icon, the flight number, the route when known, the time to its closest pass.
void airRow(const FlightFix& f, int32_t sec, int16_t y, bool light, Rect area, uint16_t* buf) {
  const int16_t ty = (int16_t)(y + (kRowH - kText16.h) / 2);
  flightIcon(kBandX + kAirPx / 2, y + kRowH / 2, 45, kAirPx, flightAltColor(f.altFt, light), area, buf);
  const int16_t x = flightCall(f.call, kBandX + kAirPx + 5, ty, role(light, kUiFg), area, buf);
  flightRoute(f.route, (int16_t)(x + 8), ty, role(light, kUiMuted), area, buf);
  char t[16];
  left(sec, t);
  const int16_t tx = (int16_t)(kScreenW - kBandX - textWidth(kText16, t));
  fillRect(area, buf, clipRect(area, {(int16_t)(tx - 6), y, (int16_t)(kScreenW - tx + 6), kRowH}), role(light, kUiBg));   // over a long route
  drawText(kText16, tx, ty, t, role(light, kUiFg), area, buf);
}

void boardDraw(const Item&, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  const bool light = uiThemeLight(f);
  GenHead* h = transitBlock();
  TransitState* s = loaded(h) ? genBody<TransitState>(h) : nullptr;
  const int16_t bottom = kTop + kH;
  bands(s, f, light, area, buf, bottom, true);
  const uint16_t bg = role(light, kUiBg), fg = role(light, kUiFg), muted = role(light, kUiMuted);
  Rect body = clipRect(area, {0, kTop, kScreenW, kH});
  if (!body.w) return;
  fillRect(area, buf, body, bg);
  if (!s) return;
  uint32_t now = f.ms / 1000 * 1000;
  int16_t y = kTop + 2;
  const uint8_t page = s->nBoard > 1 ? (uint8_t)(f.ms / kPageMs % s->nBoard) : 0xFF;
  if (page != 0xFF) {   // the stop's name on the first row
    Rect row = {0, y, kScreenW, kRowH};
    if (meets(row, area)) drawLabel(*s, s->board[page], kBandX, (int16_t)(y + (kRowH - kLabelH) / 2), fg, row, area, buf);
    y = (int16_t)(y + kRowH);
  }
  // One stop with at most two departures leaves the room to read them from across a room.
  const bool big = s->nBoard == 1 && s->nDep <= 2;
  const int16_t rowH = big ? kBigRowH : kRowH;
  const FlightFix* air[kBoardAir];   // the soonest of the takeover's aircraft
  int32_t airS[kBoardAir];
  uint8_t nAir = 0, a = 0;
  for (uint8_t i = 0; s->plan && i <= FlightPlan::kCandN; i++) {
    int32_t sec;
    const FlightFix* fx = s->plan->coming(i, now, &sec);
    uint8_t k = nAir;
    while (fx && k > 0 && airS[k - 1] > sec) k--;
    if (!fx || k >= kBoardAir) continue;
    if (nAir < kBoardAir) nAir++;
    for (uint8_t j = nAir - 1; j > k; j--) { air[j] = air[j - 1]; airS[j] = airS[j - 1]; }
    air[k] = fx; airS[k] = sec;
  }
  auto airUntil = [&](int32_t sec) {   // the aircraft rows due before sec
    for (; a < nAir && airS[a] < sec && y + kRowH <= bottom; a++, y = (int16_t)(y + kRowH))
      if (meets({0, y, kScreenW, kRowH}, area)) airRow(*air[a], airS[a], y, light, area, buf);
  };
  for (uint8_t i = 0; i < s->nDep; i++) {
    const Departure& d = s->dep[i];
    if (page != 0xFF && d.stop != page) continue;
    int32_t sec = transitLeftS(*s, d, now);
    if (sec < -30) continue;   // gone: the next bundle drops it
    airUntil(sec);
    if (y + rowH > bottom) break;
    Rect row = {0, y, kScreenW, rowH};
    if (meets(row, area)) {
      const uint16_t c = routeColor(*s, d.route, light), ink = d.flags & kFlagCancel ? muted : fg;
      const FontU& tf = big ? kText32 : kText16;
      int16_t ly = (int16_t)(y + (kRowH - kLabelH) / 2);
      fillRect(area, buf, clipRect(area, {kBandX, (int16_t)(y + 4), 4, (int16_t)(rowH - 8)}), c);
      int16_t x = kBandX + 8;
      if (d.route < s->nRoute) {
        const uint8_t id = s->route[d.route].label;
        const int16_t w = labelW(*s, id);
        drawLabel(*s, id, x, ly, c, row, area, buf, big && x + 2 * w <= kScreenW ? 2 : 1);
        if (!big) x = (int16_t)(x + w + 6);
      }
      if (big) ly = (int16_t)(y + rowH - 4 - kLabelH);   // the headsign beside the time
      char t[16];
      left(sec, t);
      if (d.flags & kFlagCancel) t[0] = 'X', t[1] = 0;
      const int16_t tw = textWidth(tf, t), tx = (int16_t)(kScreenW - kBandX - tw);
      Rect head = {x, y, (int16_t)(tx - 6 - x), rowH};
      if (d.head != kLabelNone && head.w > 0) drawLabel(*s, d.head, x, ly, ink, head, area, buf);
      drawText(tf, tx, (int16_t)(big ? y + rowH - 4 - tf.h : y + (kRowH - tf.h) / 2), t, d.flags & kFlagLive ? ink : muted, area, buf);
    }
    y = (int16_t)(y + rowH);
  }
  airUntil(INT32_MAX);
}

Rect fullBox(const Item&) { return {0, 0, kScreenW, kSafeH}; }
// The map once a second while a vehicle is on it, the board once a second (rows come and go); the top band when
// the minute turns; the bottom band when Wi-Fi comes or goes or the data's age crosses a minute. A poll redraws all.
uint8_t dirty(const Item&, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  GenHead* h = transitBlock();
  const TransitState* s = loaded(h) ? genBody<TransitState>(h) : nullptr;
  uint8_t n = 0;
  Rect cov = {0, 0, 0, 0};
  auto add = [&](Rect r) { out[n++] = r; cov = cover(cov, r); };
  if (prev.timeValid != cur.timeValid || prev.hh != cur.hh || prev.mm != cur.mm) add({0, 0, kScreenW, kBandH});
  if (s && (s->nVeh || s->nDep || s->nBoard > 1 || transitView() == kViewBoard) && prev.ms / 1000 != cur.ms / 1000) add(mapRect());
  if (prev.wifiLost != cur.wifiLost || ageMin(s, prev.ms) != ageMin(s, cur.ms))
    add({0, kTop + kH, kScreenW, (int16_t)(kSafeH - kTop - kH)});
  *span = cov;
  return n;
}
}  // namespace

GenHead* transitBlock() {
  GenSlot& g = genSlot();
  if (!g.p || g.comp == kNoComponent) return nullptr;
  auto d = componentFn(g.comp, &Component::draw);
  return d == &mapDraw || d == &boardDraw ? (GenHead*)g.p : nullptr;
}
uint8_t transitView() {
  GenSlot& g = genSlot();
  if (g.comp == kNoComponent) return kViewNone;
  auto d = componentFn(g.comp, &Component::draw);
  return d == &mapDraw ? kViewMap : d == &boardDraw ? kViewBoard : kViewNone;
}
TransitState* transitState() {
  GenHead* h = transitBlock();
  return loaded(h) ? genBody<TransitState>(h) : nullptr;
}

SMALLTV_COMPONENT(transit_map) = {"transit_map", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState | kCompThemed | kCompLightPic,
                                  1000, fullBox, dirty, mapDraw, nullptr};
SMALLTV_COMPONENT(board) = {"board", kKeyT, kKeyT, kCompOnce | kCompBoxed | kCompState | kCompThemed, 1000, fullBox, dirty,
                            boardDraw, nullptr};
