#include "weather.h"
#include "rain.h"
#include "sprite_wx.h"
#include "text.h"
#include "ui_tokens.h"
#include "weather_parse.h"

namespace {

// Colours: the shared roles (ui_tokens.h, docs/reference/design-tokens.ko.md), each through ui() (the light theme, render.h). Text
// is fg or muted; faint only for dimmed hours.
constexpr uint16_t kStaleMin = 180;      // older forecast: "예보 N시간 전"
constexpr int16_t kBarBase = 48, kBarMax = 44;   // bar bottom row and tallest bar, from the rainbars box top

// Strings live in flash; copied to a stack buffer before drawing (ESP8266 cannot read flash bytewise).
const char kSync[] PROGMEM = "시간 맞추는 중";
const char kNoWx[] PROGMEM = "예보 없음";
const char kDryS[] PROGMEM = "시간 비 없어요";
const char kFromS[] PROGMEM = "시부터 비";
const char kSnowS[] PROGMEM = "시부터 눈";
const char kDowK[] PROGMEM = "일월화수목금토";   // 3 UTF-8 bytes each, Sunday first
const char kWifiS[] PROGMEM = "와이파이 끊김";
const char kAgeA[] PROGMEM = "예보 ";
const char kAgeB[] PROGMEM = "시간 전";
const char kDow[] PROGMEM = "SUNMONTUEWEDTHUFRISAT";
const char kDeg[] PROGMEM = "\xC2\xB0";

constexpr uint8_t kTextBuf = 40;
char* putP(char* p, const char* s) { for (char c; (c = (char)pgm_read_byte(s)) != 0; s++) *p++ = c; *p = 0; return p; }
char* putNum(char* p, int v) {
  if (v < 0) { *p++ = '-'; v = -v; }
  char d[6]; int n = 0;
  do { d[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 6);
  while (n) *p++ = d[--n];
  *p = 0;
  return p;
}

// Tenths to whole degrees, half away from zero (like lroundf).
int whole(int16_t t10) { return (t10 >= 0 ? t10 + 5 : t10 - 5) / 10; }

// One line of text a component shows; font null = nothing.
struct TextView { const FontU* font; int16_t x, y; uint16_t c; char s[kTextBuf]; };

bool sameText(const TextView& a, const TextView& b) {
  if (a.font != b.font || a.c != b.c || a.x != b.x || a.y != b.y) return false;
  if (!a.font) return true;
  for (uint8_t i = 0; i < kTextBuf; i++) { if (a.s[i] != b.s[i]) return false; if (!a.s[i]) return true; }
  return true;
}

void centre(TextView* t) {
  if (t->font) t->x = (int16_t)(kScreenW / 2 - textWidth(*t->font, t->s) / 2);
}

void rainOf(const Frame& f, RainView* r) { rainView(frameWx(f).hp, frameWx(f).hpN, frameWx(f).hpHour, frameWx(f).firstUtc, f.nowUtc, frameWx(f).ageMin, r); }

void textClear(TextView* t) { t->font = nullptr; t->x = t->y = 0; t->c = 0; t->s[0] = 0; }

void dateView(const Item& it, const Frame& f, uint16_t, TextView* t) {
  textClear(t);
  if (!f.timeValid) {   // the date line says why there is no date (PoC: centred at box top + 11)
    t->font = &kText16; t->y = it.y; t->c = ui(kUiMuted); putP(t->s, kSync);
  } else {
    char* p = t->s;
    if (f.mon < 10) *p++ = '0';
    p = putNum(p, f.mon); *p++ = '/';
    if (f.mday < 10) *p++ = '0';
    p = putNum(p, f.mday); *p++ = ' ';
    for (uint8_t i = 0; i < 3; i++) *p++ = (char)pgm_read_byte(kDow + 3 * (f.wday % 7) + i);
    *p = 0;
    if (frameWx(f).ok) {
      *p++ = ' ';
      p = putP(putNum(p, whole(frameWx(f).tempC10)), kDeg);
      if (frameWx(f).tmaxC10 != kTempNone && frameWx(f).tminC10 != kTempNone) {   // " 12°/4°": today's high and low
        *p++ = ' ';
        p = putP(putNum(p, whole(frameWx(f).tmaxC10)), kDeg);
        *p++ = '/';
        putP(putNum(p, whole(frameWx(f).tminC10)), kDeg);
      }
    }
    t->font = &kText16; t->y = it.y; t->c = ui(kUiMuted);
  }
  centre(t);
}

void rainMsgView(const Item& it, const Frame& f, uint16_t bg, TextView* t) {
  textClear(t);
  if (!f.timeValid) return;
  RainView r;
  rainOf(f, &r);
  if (!frameWx(f).ok || r.msg == RainMsg::None) {
    t->font = &kText16; t->y = (int16_t)(it.y + kText32.h / 2 - kText16.h / 2); t->c = ui(kUiMuted); putP(t->s, kNoWx);
  } else {
    if (r.msg == RainMsg::Dry) putP(putNum(t->s, r.clear), kDryS);
    else putP(putNum(t->s, r.from), wmoIcon(frameWx(f).hc[r.fromAt]) == WxIcon::Snow ? kSnowS : kFromS);
    uint16_t c = ui(r.msg == RainMsg::Dry ? kUiOk : kUiAccent);
    t->font = &kText32; t->y = it.y; t->c = f.wifiLost ? mix565(bg, c, 8) : c;
  }
  centre(t);
}

void statusView(const Item& it, const Frame& f, uint16_t, TextView* t) {
  textClear(t);
  uint16_t age = frameWx(f).ageMin;
  if (f.wifiLost) putP(t->s, kWifiS);
  else if (frameWx(f).ok && age >= kStaleMin && age != 0xFFFF) putP(putNum(putP(t->s, kAgeA), age / 60 > 99 ? 99 : age / 60), kAgeB);
  else return;
  t->font = &kText16; t->y = it.y; t->c = ui(kUiWarn);
  t->x = (int16_t)(228 - textWidth(kText16, t->s));
}

typedef void (*ViewFn)(const Item&, const Frame&, uint16_t, TextView*);
uint8_t textDirty(ViewFn v, const Item& it, uint16_t bg, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  TextView a, b;
  v(it, prev, bg, &a); v(it, cur, bg, &b);
  if (sameText(a, b)) return 0;
  *out = *span = componentBox(it);
  return 1;
}
void textDraw(ViewFn v, const Item& it, const Frame& f, uint16_t bg, Rect area, uint16_t* buf) {
  TextView t;
  v(it, f, bg, &t);
  if (t.font) drawText(*t.font, t.x, t.y, t.s, t.c, area, buf);
}

// What rainbars shows: nothing (on false) or the window, dimmed or not.
struct BarsView { bool on, dim; RainView r; };
void barsView(const Frame& f, BarsView* b) {
  b->on = f.timeValid && frameWx(f).ok;
  b->dim = f.wifiLost;
  rainOf(f, &b->r);
  if (!b->on) b->r.n = 0;
}
bool sameBars(const BarsView& a, const BarsView& b) {
  if (a.on != b.on || a.r.n != b.r.n || (a.r.n && a.dim != b.dim)) return false;
  for (uint8_t k = 0; k < a.r.n; k++) if (a.r.pct[k] != b.r.pct[k] || a.r.hour[k] != b.r.hour[k]) return false;
  return true;
}

// What forecast shows: up to kFcCols days from today (days already over are dropped), dimmed or not.
constexpr int16_t kWxIconPx = 20, kFcColW = 48, kFcH = 56;
constexpr uint8_t kFcCols = 5;
struct ForecastView { uint8_t n; bool dim, today; uint8_t wday[kFcCols], icon[kFcCols]; int8_t hi[kFcCols], lo[kFcCols]; };
void forecastView(const Frame& f, ForecastView* v) {
  *v = {};
  v->dim = f.wifiLost;
  v->today = f.timeValid;
  if (!frameWx(f).ok) return;
  // ponytail: days of 86400 s; where clocks change, the row turns over an hour early or late that night.
  uint32_t gone = f.nowUtc > frameWx(f).day0Utc ? (f.nowUtc - frameWx(f).day0Utc) / 86400 : 0;
  for (uint32_t d = gone; d < frameWx(f).dN && v->n < kFcCols; d++, v->n++) {
    v->wday[v->n] = (uint8_t)((frameWx(f).dWday + d) % 7);
    v->icon[v->n] = (uint8_t)wmoIcon(frameWx(f).dCode[d]);
    v->hi[v->n] = frameWx(f).dMax[d];
    v->lo[v->n] = frameWx(f).dMin[d];
  }
}
bool sameForecast(const ForecastView& a, const ForecastView& b) {
  if (a.n != b.n || (a.n && (a.dim != b.dim || a.today != b.today))) return false;
  for (uint8_t k = 0; k < a.n; k++)
    if (a.wday[k] != b.wday[k] || a.icon[k] != b.icon[k] || a.hi[k] != b.hi[k] || a.lo[k] != b.lo[k]) return false;
  return true;
}


void drawBars(const Item& it, const Frame& f, uint16_t bg, Rect area, uint16_t* buf) {
  BarsView b;
  barsView(f, &b);
  int16_t base = (int16_t)(it.y + kBarBase);
  for (uint8_t k = 0; k < b.r.n; k++) {
    int16_t x = (int16_t)(12 + 18 * k), bh = rainBarHeight(b.r.pct[k], kBarMax);
    uint16_t c = ui(b.r.pct[k] != kRainNone && b.r.pct[k] >= kRainLimit ? kUiFill : kUiLine);
    if (b.dim) c = mix565(bg, c, 8);
    if (bh) fillRect(area, buf, clipRect({(int16_t)(x + 2), (int16_t)(base - bh), 15, (int16_t)(bh + 1)}, area), c);
    if (k % 3 == 0) {
      char h[4];
      putNum(h, b.r.hour[k]);
      drawText(kText16, (int16_t)(x + 1), (int16_t)(base + 3), h, ui(b.dim ? kUiFaint : kUiMuted), area, buf);
    }
  }
}

// Icon (WxIcon order) with its top-left at x, y; transparent pixels keep what is under. None draws nothing. A light
// screen takes the icons' light palette (white snow and pale cloud would vanish on white).
void drawIcon(uint8_t icon, int16_t x, int16_t y, bool dim, uint16_t bg, Rect area, uint16_t* buf) {
  if (icon >= (uint8_t)WxIcon::None) return;
  const uint8_t* bits = kWxIconBits + (uint32_t)icon * (kWxIconPx * kWxIconPx / 4);
  Rect r = clipRect({x, y, kWxIconPx, kWxIconPx}, area);
  for (int32_t py = r.y; py < r.y + r.h; py++)
    for (int32_t px = r.x; px < r.x + r.w; px++) {
      int32_t sx = px - x, sy = py - y;
      uint8_t v = (pgm_read_byte(bits + sy * (kWxIconPx / 4) + sx / 4) >> (6 - 2 * (sx % 4))) & 3;
      if (!v) continue;
      uint16_t c = pgm_read_word((uiLight() ? kWxIconPalLight : kWxIconPal) + icon * 3 + v - 1);
      buf[(py - area.y) * area.w + (px - area.x)] = dim ? mix565(bg, c, 8) : c;
    }
}

// One column per day, kFcColW wide from x 0: weekday (today brighter), icon, high in light grey and "/low" in grey.
void drawForecast(const Item& it, const Frame& f, uint16_t bg, Rect area, uint16_t* buf) {
  ForecastView v;
  forecastView(f, &v);
  for (uint8_t k = 0; k < v.n; k++) {
    int16_t cx = (int16_t)(kFcColW * k + kFcColW / 2);
    auto dim = [&](uint16_t c) { return v.dim ? mix565(bg, c, 8) : c; };
    char s[kTextBuf];
    for (uint8_t i = 0; i < 3; i++) s[i] = (char)pgm_read_byte(kDowK + 3 * v.wday[k] + i);
    s[3] = 0;
    drawText(kText16, (int16_t)(cx - textWidth(kText16, s) / 2), it.y, s, dim(ui(k == 0 && v.today ? kUiFg : kUiMuted)), area, buf);
    drawIcon(v.icon[k], (int16_t)(cx - kWxIconPx / 2), (int16_t)(it.y + 18), v.dim, bg, area, buf);
    char lo[kTextBuf];
    if (v.hi[k] == kDegNone) { s[0] = '-'; s[1] = 0; } else putNum(s, v.hi[k]);
    lo[0] = '/';
    if (v.lo[k] == kDegNone) { lo[1] = '-'; lo[2] = 0; } else putNum(lo + 1, v.lo[k]);
    int16_t w = textWidth(kText16, s), x = (int16_t)(cx - (w + textWidth(kText16, lo)) / 2), ty = (int16_t)(it.y + 40);
    drawText(kText16, x, ty, s, dim(ui(kUiMuted)), area, buf);
    drawText(kText16, (int16_t)(x + w), ty, lo, dim(ui(kUiMuted)), area, buf);
  }
}

Rect dateBox(const Item& it) { return {0, it.y, kScreenW, kText16.h}; }
uint8_t dateDirty(const Item& it, uint16_t bg, const Frame& p, const Frame& c, Rect* o, Rect* s) { return textDirty(dateView, it, bg, p, c, o, s); }
void dateDraw(const Item& it, const Frame& f, uint16_t bg, Rect a, uint16_t* b) { textDraw(dateView, it, f, bg, a, b); }
Rect rainMsgBox(const Item& it) { return {0, it.y, kScreenW, kText32.h}; }
uint8_t rainMsgDirty(const Item& it, uint16_t bg, const Frame& p, const Frame& c, Rect* o, Rect* s) { return textDirty(rainMsgView, it, bg, p, c, o, s); }
void rainMsgDraw(const Item& it, const Frame& f, uint16_t bg, Rect a, uint16_t* b) { textDraw(rainMsgView, it, f, bg, a, b); }
Rect statusBox(const Item& it) { return {100, it.y, 140, kText16.h}; }
uint8_t statusDirty(const Item& it, uint16_t bg, const Frame& p, const Frame& c, Rect* o, Rect* s) { return textDirty(statusView, it, bg, p, c, o, s); }
void statusDraw(const Item& it, const Frame& f, uint16_t bg, Rect a, uint16_t* b) { textDraw(statusView, it, f, bg, a, b); }

Rect barsBox(const Item& it) { return {0, it.y, kScreenW, 64}; }   // the hour labels' ink ends 62 rows down: at y 166, row 228
uint8_t barsDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  BarsView a, b;
  barsView(prev, &a); barsView(cur, &b);
  if (sameBars(a, b)) return 0;
  *out = *span = barsBox(it);
  return 1;
}
void barsDraw(const Item& it, const Frame& f, uint16_t bg, Rect area, uint16_t* buf) { drawBars(it, f, bg, area, buf); }

Rect forecastBox(const Item& it) { return {0, it.y, kScreenW, kFcH}; }
uint8_t forecastDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  ForecastView a, b;
  forecastView(prev, &a); forecastView(cur, &b);
  if (sameForecast(a, b)) return 0;
  *out = *span = forecastBox(it);
  return 1;
}
void forecastDraw(const Item& it, const Frame& f, uint16_t bg, Rect area, uint16_t* buf) { drawForecast(it, f, bg, area, buf); }
}  // namespace

constexpr uint8_t kBoxY = kKeyT | kKeyY;   // y only
constexpr uint8_t kFlags = kCompOnce | kCompBoxed | kCompThemed;
SMALLTV_COMPONENT(datetemp) = {"datetemp", kBoxY, kBoxY, kFlags, 0, dateBox, dateDirty, dateDraw, nullptr};
SMALLTV_COMPONENT(rainmsg) = {"rainmsg", kBoxY, kBoxY, kFlags, 0, rainMsgBox, rainMsgDirty, rainMsgDraw, nullptr};
SMALLTV_COMPONENT(rainbars) = {"rainbars", kBoxY, kBoxY, kFlags, 0, barsBox, barsDirty, barsDraw, nullptr};
SMALLTV_COMPONENT(status) = {"status", kBoxY, kBoxY, kFlags, 0, statusBox, statusDirty, statusDraw, nullptr};
SMALLTV_COMPONENT(forecast) = {"forecast", kBoxY, kBoxY, kFlags, 0, forecastBox, forecastDirty, forecastDraw, nullptr};
