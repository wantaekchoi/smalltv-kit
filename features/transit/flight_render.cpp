#include "flight_render.h"
#include "text.h"
#include "ui_tokens.h"

namespace {

// Map palette (studio/area.py PAL, the wide map): land, water, roads, approach line; by night (dark) and by day (light, a paper
// map). The theme comes from uiDay() (render.h): the flight screen and the badge draw without a Frame. Rings: dim radar
// green, apart from the grey roads and blue-grey approach line.
const uint16_t kMapPal[2][4] PROGMEM = {{0x0000, 0x1189, 0x31A7, 0x6330}, {0xEF5C, 0xAE7C, 0xC638, 0x7C75}};
const uint16_t kRing[2] PROGMEM = {0x3CAB, 0x2C4A};   // tokens: map colours, with kMapPal
// The roles in the theme now (render.h uiLightOf).
uint16_t role(uint16_t c) { return uiDay() ? uiLightOf(c) : c; }

constexpr int32_t kRingOut = kFlightRingN * kFlightRingKm * 1000 / kFlightMPerPx;   // outer ring radius, px
const int16_t kTickCS[6][2] PROGMEM = {{16384, 0}, {14189, 8192}, {8192, 14189}, {0, 16384}, {-8192, 14189}, {-14189, 8192}};   // cos, sin of 0, 30 .. 150 deg

// Airliner seen from above, nose up, 16x16, bit 15 = left column. Drawn for this screen (not tar1090's shapes).
const uint16_t kIcon[16] PROGMEM = {
  0x0180, 0x03C0, 0x03C0, 0x03C0, 0x07E0, 0x0FF0, 0x3FFC, 0x7FFE,
  0xFFFF, 0xE3C7, 0x03C0, 0x03C0, 0x03C0, 0x0FF0, 0x1FF8, 0x1C38,
};

bool inMap(int32_t y) { return y >= kFlightTop && y < kFlightTop + kFlightH; }   // trail and icon stay off the bands

int32_t sxOf(int32_t e) { return kFlightCx + e / kFlightMPerPx; }
int32_t syOf(int32_t n) { return kFlightCy - n / kFlightMPerPx; }

bool iconBit(int32_t col, int32_t row) {
  return col >= 0 && col < 16 && row >= 0 && row < 16 && ((pgm_read_word(&kIcon[row]) >> (15 - col)) & 1);
}

// The icon turned to trk (deg) and size px wide, centred on (cx, cy); 2x2 samples per pixel for the edge.
// win: rows outside the map window are left alone (the flight screen); the badge draws anywhere.
void drawIcon(int32_t cx, int32_t cy, int16_t trk, int16_t size, uint16_t c, Rect area, uint16_t* buf, bool win = false) {
  int32_t s = sinQ14(trk), k = cosQ14(trk), half = size / 2 + 2, den = 4 * size;
  for (int32_t y = cy - half; y <= cy + half; y++) {
    if (y < area.y || y >= area.y + area.h || (win && !inMap(y))) continue;
    for (int32_t x = cx - half; x <= cx + half; x++) {
      if (x < area.x || x >= area.x + area.w) continue;
      int n = 0;
      for (int sy = 1; sy < 4; sy += 2)
        for (int sx = 1; sx < 4; sx += 2) {
          int32_t dx = (x - cx) * 4 + sx - 2, dy = (y - cy) * 4 + sy - 2;   // quarter px from the centre
          int32_t r = (dx * k + dy * s) / 16384, f = (dx * s - dy * k) / 16384;
          int32_t cn = r * 16 + 8 * den, rn = -f * 16 + 8 * den;
          if (cn >= 0 && rn >= 0 && iconBit(cn / den, rn / den)) n++;
        }
      if (n) { uint16_t* px = &buf[(y - area.y) * area.w + (x - area.x)]; *px = mix565(*px, c, n * 4); }
    }
  }
}

void plot(int32_t x, int32_t y, uint16_t c, int n, Rect area, uint16_t* buf) {
  if (x < area.x || y < area.y || x >= area.x + area.w || y >= area.y + area.h || !inMap(y)) return;
  uint16_t* px = &buf[(y - area.y) * area.w + (x - area.x)];
  *px = mix565(*px, c, n);
}

void line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, Rect area, uint16_t* buf) {
  int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
  int32_t sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
  for (int guard = 0; guard < 2000; guard++) {
    plot(x0, y0, c, 12, area, buf); plot(x0, y0 + 1, c, 12, area, buf);   // 2 px tall reads at a glance
    if (x0 == x1 && y0 == y1) break;
    int32_t e2 = 2 * err;
    if (e2 >= dy) { err += dy; x0 += sx; }
    if (e2 <= dx) { err += dx; y0 += sy; }
  }
}

uint16_t rgb565(int r, int g, int b) { return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)); }

}  // namespace

void flightIcon(int32_t cx, int32_t cy, int16_t trk, int16_t size, uint16_t c, Rect area, uint16_t* buf) {
  drawIcon(cx, cy, trk, size, c, area, buf);
}

uint16_t flightAltColor(int32_t altFt, bool light) {
  if (altFt == kAltNone) return light ? rgb565(120, 120, 120) : rgb565(191, 191, 191);
  int32_t h = altFt <= 2000 ? 20 : altFt <= 10000 ? 20 + 120 * (altFt - 2000) / 8000
            : altFt <= 40000 ? 140 + 160 * (altFt - 10000) / 30000 : 300;
  const int c = light ? 197 : 202, m = light ? 14 : 39;   // HSL s 88 %, l 55 % (light: l 44 %, tar1090's on its light map)
  int sec = (int)(h / 60), fr = (int)(h % 60), x = (sec & 1) ? c * (60 - fr) / 60 : c * fr / 60;
  int r = 0, g = 0, b = 0;
  switch (sec) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x; break;
  }
  return rgb565(r + m, g + m, b + m);
}

void flightRender(const FlightPlan& p, uint32_t nowMs, const uint8_t* map, Rect area, uint16_t* buf, uint16_t stride, int16_t x0) {
  const uint8_t day = uiDay();
  const uint16_t ring = pgm_read_word(&kRing[day]), cross = role(kUiFg);
  int16_t my0 = area.y > kFlightTop ? area.y : kFlightTop;   // screen row of the map's first row
  for (int16_t y = 0; y < area.h; y++) {
    int32_t sy = area.y + y;
    if (!inMap(sy)) continue;
    for (int16_t x = 0; x < area.w; x++) {
      int32_t sx = area.x + x;
      uint16_t c = 0x0000;
      if (sx >= 0 && sx < kFlightW) {
        int32_t mx = sx + x0;
        uint8_t v = map ? (pgm_read_byte(&map[(sy - my0) * stride + mx / 4]) >> (6 - 2 * (mx % 4))) & 3 : 0;
        c = pgm_read_word(&kMapPal[day][v]);
        int32_t dx = sx - kFlightCx, dy = sy - kFlightCy, d2 = dx * dx + dy * dy;
        if (d2 <= kRingOut * kRingOut + kRingOut) {   // outside the outer ring: nothing to test
          for (int32_t k = 1; k <= kFlightRingN; k++) {
            int32_t r = k * kFlightRingKm * 1000 / kFlightMPerPx;
            if (d2 - r * r <= r && r * r - d2 <= r) { c = mix565(c, ring, 10); break; }   // |d - r| <= 1/2: 1 px thin
          }
          // Azimuth ticks every 30 deg just inside the outer ring (radar-scope look; no figures, they would be noise).
          if (d2 < kRingOut * kRingOut - kRingOut && d2 >= (kRingOut - kFlightTickPx) * (kRingOut - kFlightTickPx))
            for (int a = 0; a < 6; a++) {
              int32_t perp = dx * (int16_t)pgm_read_word(&kTickCS[a][0]) + dy * (int16_t)pgm_read_word(&kTickCS[a][1]);   // distance to the line through home, * 16384
              if (perp < 11469 && perp > -11469) { c = mix565(c, ring, 10); break; }   // within 0.7 px
            }
        }
        if ((dx == 0 && dy >= -3 && dy <= 3) || (dy == 0 && dx >= -3 && dx <= 3)) c = cross;
      }
      buf[y * area.w + x] = c;
    }
  }
  if (!p.has) return;
  uint16_t col = flightAltColor(p.t.altFt, day);
  int32_t e, n, px = 0, py = 0;
  for (uint8_t i = 0; i < p.trailLen; i++) {
    p.trail(i, &e, &n);
    int32_t x = sxOf(e), y = syOf(n);
    if (i) line(px, py, x, y, col, area, buf);
    px = x; py = y;
  }
  p.pos(nowMs, &e, &n);
  int32_t x = sxOf(e), y = syOf(n);
  if (p.trailLen) line(px, py, x, y, col, area, buf);
  int16_t trk = p.t.trk < 0 ? 0 : p.t.trk;
  drawIcon(x, y, trk, kFlightIconPx + 4, role(kUiBg), area, buf, true);
  drawIcon(x, y, trk, kFlightIconPx, col, area, buf, true);
}

namespace {

// The callsign's ICAO airline prefix shown as the IATA code passengers know (AAR -> OZ), on the carrier's colour
// (no logos); a prefix not here keeps its three letters on kAirlineOther. The dark theme's fg on all, in both themes
// (the boxes keep their colours). The digits stay the callsign's: they can differ from the commercial flight number,
// and are not changed.
constexpr uint16_t kAirlineOther = kUiFaint;
struct Airline { char icao[4]; char iata[3]; uint16_t c; };
const Airline kAirlines[] PROGMEM = {
  {"KAL", "KE", 0x041A}, {"AAR", "OZ", 0x9925}, {"JJA", "7C", 0xE300}, {"JNA", "LJ", 0x4C02}, {"TWB", "TW", 0xC104},
  {"ABL", "BX", 0x1B39}, {"ASV", "RS", 0x04B1}, {"EOK", "RF", 0xB8E4}, {"APZ", "YP", 0x1929}, {"ESR", "ZE", 0xD0E4},
  {"AIH", "KJ", kAirlineOther}, {"JAL", "JL", kAirlineOther}, {"ANA", "NH", kAirlineOther}, {"APJ", "MM", kAirlineOther},
  {"JJP", "GK", kAirlineOther}, {"CPA", "CX", kAirlineOther}, {"CES", "MU", kAirlineOther}, {"CCA", "CA", kAirlineOther},
  {"CSN", "CZ", kAirlineOther}, {"EVA", "BR", kAirlineOther}, {"CAL", "CI", kAirlineOther}, {"SIA", "SQ", kAirlineOther},
  {"THA", "TG", kAirlineOther}, {"HVN", "VN", kAirlineOther}, {"VJC", "VJ", kAirlineOther}, {"PAL", "PR", kAirlineOther},
  {"UAL", "UA", kAirlineOther}, {"DAL", "DL", kAirlineOther}, {"AAL", "AA", kAirlineOther}, {"FDX", "FX", kAirlineOther},
  {"UPS", "5X", kAirlineOther},
};
constexpr int16_t kBandX = 6;
int16_t bandTy() { return (kFlightBandH - kText16.h) / 2; }   // the text in a band, from its top

// ICAO -> IATA for the airports near enough to show up here; others are shown as sent.
struct Apt { char icao[5]; char iata[4]; };
const Apt kApts[] PROGMEM = {
  {"RKSI", "ICN"}, {"RKSS", "GMP"}, {"RKPC", "CJU"}, {"RKPK", "PUS"}, {"RKTN", "TAE"}, {"RKJJ", "KWJ"},
  {"RKTU", "CJJ"}, {"RKJY", "RSU"}, {"RKPU", "USN"}, {"RKNY", "YNY"}, {"RKJB", "MWX"}, {"RKTH", "KPO"},
  {"RKNW", "WJU"}, {"RKPS", "HIN"}, {"RKJK", "KUV"}, {"RJTT", "HND"}, {"RJAA", "NRT"}, {"RJBB", "KIX"},
  {"RJFF", "FUK"}, {"RJCC", "CTS"}, {"ROAH", "OKA"}, {"RCTP", "TPE"}, {"VHHH", "HKG"}, {"ZSPD", "PVG"},
  {"ZBAA", "PEK"}, {"RPLL", "MNL"}, {"VTBS", "BKK"}, {"VVNB", "HAN"}, {"VVTS", "SGN"}, {"VVDN", "DAD"},
  {"WSSS", "SIN"},
};

bool isUp(char c) { return c >= 'A' && c <= 'Z'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }
// "KAL1234": an airline prefix (3 letters, then a digit); "HL8001" or "N123AB" (registrations) are not.
bool hasPrefix(const char* call) { return isUp(call[0]) && isUp(call[1]) && isUp(call[2]) && isDigit(call[3]); }

int32_t altBucket(int32_t altFt) { return altFt == kAltNone ? -1 : (altFt + 50) / 100; }

void fill(Rect r, uint16_t c, Rect area, uint16_t* buf) {
  Rect k = clipRect(area, r);
  for (int16_t y = k.y; y < k.y + k.h; y++)
    for (int16_t x = k.x; x < k.x + k.w; x++) buf[(y - area.y) * area.w + (x - area.x)] = c;
}

// n chars at s equal the flash string f (and f ends there).
bool sameP(const char* s, const char* f, int n) {
  for (int i = 0; i < n; i++) if (s[i] != (char)pgm_read_byte(&f[i])) return false;
  return !pgm_read_byte(&f[n]);
}

// One side of the route (n chars at s): IATA when the table has it, else as sent.
void side(const char* s, int n, char* out) {
  for (const Apt& a : kApts)
    if (sameP(s, a.icao, n)) { for (int i = 0; i < 4; i++) out[i] = (char)pgm_read_byte(&a.iata[i]); return; }
  for (int i = 0; i < n; i++) out[i] = s[i];
  out[n] = 0;
}

}  // namespace

int16_t flightCall(const char* call, int16_t x, int16_t y, uint16_t fg, Rect area, uint16_t* buf) {
  if (hasPrefix(call)) {
    uint16_t c = kAirlineOther;
    char pre[4] = {call[0], call[1], call[2], 0};   // not in the table: the ICAO letters
    for (const Airline& a : kAirlines)
      if (sameP(call, a.icao, 3)) { c = pgm_read_word(&a.c); pre[0] = (char)pgm_read_byte(&a.iata[0]); pre[1] = (char)pgm_read_byte(&a.iata[1]); pre[2] = 0; break; }
    int16_t bw = (int16_t)(textWidth(kText16, pre) + 4);
    fill({(int16_t)(x - 2), (int16_t)(y - bandTy() + 1), bw, (int16_t)(kFlightBandH - 3)}, c, area, buf);
    drawText(kText16, x, y, pre, kUiFg, area, buf);   // on the box
    x += bw + 2;
    call += 3;
  }
  drawText(kText16, x, y, call, fg, area, buf);
  return (int16_t)(x + textWidth(kText16, call));
}

void flightRoute(const char* r, int16_t x, int16_t y, uint16_t c, Rect area, uint16_t* buf) {   // "AAAA-BBBB" as flightParse checked it
  int dash = 0, len = 0;
  for (; r[len]; len++) if (r[len] == '-') dash = len;
  if (!dash) return;
  char a[5], d[5];
  side(r, dash, a);
  side(r + dash + 1, len - dash - 1, d);
  drawText(kText16, x, y, a, c, area, buf);
  int16_t ax = x + textWidth(kText16, a) + 5, my = y + kText16.h / 2;   // the font has no arrow: drawn, 11 px
  fill({ax, my, 10, 1}, c, area, buf);
  for (int16_t i = 1; i <= 3; i++) {
    fill({(int16_t)(ax + 10 - i), (int16_t)(my - i), 1, 1}, c, area, buf);
    fill({(int16_t)(ax + 10 - i), (int16_t)(my + i), 1, 1}, c, area, buf);
  }
  drawText(kText16, (int16_t)(ax + 16), y, d, c, area, buf);
}

void flightBands(const FlightPlan& p, Rect area, uint16_t* buf) {
  const uint16_t kBandBg = role(kUiBg), kBandRule = role(kUiLine);
  const int16_t yb = kFlightTop + kFlightH;
  fill({0, 0, kScreenW, kFlightBandH}, kBandBg, area, buf);
  fill({0, yb, kScreenW, (int16_t)(kPaintH - yb)}, kBandBg, area, buf);
  fill({0, kFlightBandH - 1, kScreenW, 1}, kBandRule, area, buf);   // hairlines against the black land
  fill({0, yb, kScreenW, 1}, kBandRule, area, buf);
  if (!p.has) return;
  flightCall(p.t.call, kBandX, bandTy(), role(kUiFg), area, buf);
  int32_t b = altBucket(p.t.altFt);
  if (b >= 0) {
    char s[16] = " ft";   // "2400 ft" (the font has no comma); no libc here (wasm_check)
    int n = 0;
    for (int32_t v = b * 100; n == 0 || v; v /= 10) n++;
    for (int i = 4; i >= 0; i--) s[n + i] = s[i];
    for (int32_t v = b * 100, i = n - 1; i >= 0; i--, v /= 10) s[i] = (char)('0' + v % 10);
    drawText(kText16, (int16_t)(kScreenW - kBandX - textWidth(kText16, s)), bandTy(), s, flightAltColor(p.t.altFt, uiDay()), area, buf);
  }
  flightRoute(p.t.route, kBandX, (int16_t)(yb + 1 + bandTy()), role(kUiMuted), area, buf);   // below the hairline
}

uint32_t flightBandsKey(const FlightPlan& p) {
  uint32_t h = 2166136261u;
  auto add = [&h](uint8_t v) { h = (h ^ v) * 16777619u; };
  add(p.has);
  if (!p.has) return h;
  for (const char* c = p.t.call; *c; c++) add((uint8_t)*c);
  add(0);
  for (const char* c = p.t.route; *c; c++) add((uint8_t)*c);
  add(0);
  int32_t b = altBucket(p.t.altFt);
  for (int i = 0; i < 4; i++) add((uint8_t)(b >> (8 * i)));
  return h;   // ponytail: 32-bit hash, a collision skips one band redraw until the next change
}

void flightBadge(const FlightPlan& p, Rect area, uint16_t* buf) {
  Rect r = clipRect(area, {0, 0, kScreenW, kBadgeH});
  for (int16_t y = r.y; y < r.y + r.h; y++)
    for (int16_t x = r.x; x < r.x + r.w; x++) buf[(y - area.y) * area.w + (x - area.x)] = pgm_read_word(&kMapPal[uiDay()][0]);
  if (!r.w || !p.has) return;
  int16_t trk = p.t.trk < 0 ? 0 : p.t.trk;   // icon and text stay inside the strip
  drawIcon(14, kBadgeH / 2, trk, kBadgeIconPx + 4, role(kUiBg), area, buf);
  drawIcon(14, kBadgeH / 2, trk, kBadgeIconPx, flightAltColor(p.t.altFt, uiDay()), area, buf);
  drawText(kText16, 30, (kBadgeH - kText16.h) / 2, p.t.call, role(kUiFg), area, buf);
}
