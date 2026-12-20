// The feeds feature's portable part: the data format parser and the four components (no libc, no allocation: it
// builds for the device, pio test -e native and the studio's wasm).
#include "feeds.h"
#include "text.h"
#include "ui_tokens.h"

FeedSlot g_feeds[kSrcMax];
uint8_t g_feedArena[kFeedArena];

namespace {
constexpr uint16_t rgb(uint32_t c) { return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c & 0xFF) >> 3)); }
// UI colours are the shared roles (ui_tokens.h); the series colours below are data, not roles.
// Rows after the first (c), on a dark and on a light screen (render.h uiLight).
const uint16_t kPal[2][4] PROGMEM = {{0, rgb(0xF2B84B), rgb(0x9BE37A), rgb(0xC08BFF)}, {0, rgb(0xB07400), rgb(0x1A7F37), rgb(0x8250DF)}};   // tokens: data series
constexpr uint8_t kStrCap[kStrN] = {12, 12, 8, 6, 24, 96};   // l t c u r m, with the 0
const char kStrKey[] = "ltcurm";
// Mark words, code - 1 (kMark* order).
const char* const kMarkName[] = {"line", "area", "step", "bar", "dot", "candle", "heat", "gauge", "ring", "donut", "pie",
                                 "big", "ticker", "table"};

bool same(const char* p, uint32_t n, const char* w) {
  uint32_t k = 0;
  while (k < n && w[k] && p[k] == w[k]) k++;
  return k == n && !w[k];
}
uint8_t markCode(const char* p, uint32_t n) {
  for (uint8_t i = 0; i + 1 < kMarkEnd; i++) if (same(p, n, kMarkName[i])) return (uint8_t)(i + 1);
  return 0;
}
int hexv(char ch) {
  if (ch >= '0' && ch <= '9') return ch - '0';
  if (ch >= 'a' && ch <= 'f') return ch - 'a' + 10;
  if (ch >= 'A' && ch <= 'F') return ch - 'A' + 10;
  return -1;
}
uint16_t readNum(const char* p, const char* end) {
  uint32_t v = 0;
  while (p < end && *p >= '0' && *p <= '9') { v = v * 10 + (uint32_t)(*p - '0'); if (v > 65535) v = 65535; p++; }
  return (uint16_t)v;
}

// One pass over the body: what it holds (sizes only, or written at dst when dst is set).
struct Scan { bool any; uint8_t mark, rows, gw, base; uint16_t cols, age; uint16_t strLen[kStrN]; };
void scan(const char* body, uint32_t n, Scan* s, uint8_t* dst) {
  *s = Scan{};
  const char* p = body;
  const char* stop = body + (n > kFeedMax ? kFeedMax : n);
  const char* str[kStrN] = {};
  while (p < stop) {
    const char* eol = p;
    while (eol < stop && *eol != '\n') eol++;
    const char* end = eol > p && eol[-1] == '\r' ? eol - 1 : eol;
    if (end - p >= 2 && p[1] == '=') {
      const char* v = p + 2;
      char key = *p;
      bool known = true;
      if (key == 'k') s->mark = markCode(v, (uint32_t)(end - v));
      else if (key == 'g') s->gw = (uint8_t)(readNum(v, end) > 255 ? 255 : readNum(v, end));
      else if (key == 'b') s->base = (uint8_t)((readNum(v, end) > 255 ? 255 : readNum(v, end)) + 1);
      else if (key == 'a') { s->age = readNum(v, end); known = false; }   // an age alone is no answer
      else if (key == 'd') {
        if (s->rows < kFeedRows) {
          uint16_t k = 0;
          while (v + 1 < end && k < kFeedPoints && hexv(v[0]) >= 0 && hexv(v[1]) >= 0) {
            if (dst && (!s->rows || k < s->cols)) dst[s->rows * s->cols + k] = (uint8_t)(hexv(v[0]) * 16 + hexv(v[1]));
            v += 2; k++;
          }
          if (!s->rows) s->cols = k;
          else if (dst) for (; k < s->cols; k++) dst[s->rows * s->cols + k] = 0;   // a short row: zeros
          if (s->cols) s->rows++;
        }
      } else {
        known = false;
        for (uint8_t i = 0; i < kStrN; i++)
          if (key == kStrKey[i]) {
            known = true;
            uint16_t len = (uint16_t)(end - v);
            if (len > kStrCap[i] - 1) len = kStrCap[i] - 1;
            while (len && ((uint8_t)v[len] & 0xC0) == 0x80 && len < end - v) len--;   // no cut UTF-8 sequence
            s->strLen[i] = len;
            str[i] = v;
          }
      }
      s->any |= known;
    }
    p = eol + 1;
  }
  if (!dst) return;
  uint8_t* q = dst + s->rows * s->cols;
  for (uint8_t i = 0; i < kStrN; i++) {
    for (uint16_t k = 0; k < s->strLen[i]; k++) *q++ = (uint8_t)str[i][k];
    *q++ = 0;
  }
}
}  // namespace

void feedClear(uint8_t i) {
  FeedSlot& f = g_feeds[i];
  if (f.len) {   // close the gap: the parts after it move down
    for (uint16_t k = f.off; k + f.len < kFeedArena; k++) g_feedArena[k] = g_feedArena[k + f.len];
    for (uint8_t j = 0; j < kSrcMax; j++) if (j != i && g_feeds[j].len && g_feeds[j].off > f.off) g_feeds[j].off = (uint16_t)(g_feeds[j].off - f.len);
  }
  f.ok = false; f.off = f.len = 0;
  f.gen++;
}

const char* feedParse(const char* body, uint32_t n, uint8_t i) {
  Scan s;
  scan(body, n, &s, nullptr);
  if (!s.any) return "format";
  uint32_t need = (uint32_t)s.rows * s.cols;
  for (uint8_t k = 0; k < kStrN; k++) need += s.strLen[k] + 1u;
  uint32_t used = 0;
  for (uint8_t j = 0; j < kSrcMax; j++) if (j != i) used += g_feeds[j].len;
  if (used + need > kFeedArena) return "full";
  uint8_t gen = g_feeds[i].gen;
  feedClear(i);
  scan(body, n, &s, g_feedArena + used);
  FeedSlot& f = g_feeds[i];
  f.ok = true; f.gen = (uint8_t)(gen + 1);
  f.mark = s.mark; f.rows = s.rows; f.cols = s.cols; f.gw = s.gw; f.base = s.base; f.age = s.age;
  f.off = (uint16_t)used; f.len = (uint16_t)need;
  return nullptr;
}

const char* feedStr(const FeedSlot& s, uint8_t which) {
  if (!s.ok) return "";
  const char* p = (const char*)feedRow(s, s.rows);
  for (uint8_t i = 0; i < which; i++) while (*p++) {}
  return p;
}

namespace {
const FeedSlot* shown(const Item& it) {
  if (it.src < 1 || it.src > kSrcMax) return nullptr;
  const FeedSlot* s = &g_feeds[it.src - 1];
  return s->ok ? s : nullptr;
}
// Colours go through ui() (render.h): a light screen draws each role's light value.
uint16_t colorOf(const Item& it, uint16_t dflt) { return ui(it.c ? it.c : dflt); }   // c left out (or #000000)
uint16_t rowColor(const Item& it, uint8_t r) { return r ? pgm_read_word(&kPal[uiLight()][r & 3]) : colorOf(it, kUiAccent); }
Rect boxOf(const Item& it) { return {it.x, it.y, it.w, it.h}; }
void fill(Rect area, uint16_t* buf, Rect r, uint16_t c) { fillRect(area, buf, clipRect(r, area), c); }
void text(const FontU& f, int16_t x, int16_t y, const char* s, uint16_t c, Rect clip, Rect area, uint16_t* buf) {
  drawTextIn(f, x, y, s, c, clip, area, buf);
}

// The item's mark: its own, else the answer's, else the component's first (lo); one of lo..hi.
uint8_t markOf(const Item& it, const FeedSlot* s, uint8_t lo, uint8_t hi) {
  if (it.size >= lo && it.size <= hi) return it.size;
  if (s && s->mark >= lo && s->mark <= hi) return s->mark;
  return lo;
}
uint8_t markIn(const char* p, uint32_t n, uint8_t lo, uint8_t hi) {
  uint8_t m = markCode(p, n);
  return m >= lo && m <= hi ? m : 0xFF;
}

// The whole box when the slot's answer changed between the frames.
uint8_t feedDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (it.src < 1 || it.src > kSrcMax || frameFeeds(prev)[it.src - 1] == frameFeeds(cur)[it.src - 1]) return 0;
  *out = *span = boxOf(it);
  return 1;
}

// ---------------------------------------------------------------- series: bytes across the box, 255 at the top
struct Plot { Rect b; int32_t span; };
int32_t yOf(const Plot& p, int32_t v16) { return p.b.y + p.b.h - 2 - v16 * p.span / (255 * 16); }   // v16 = byte x 16
// Row value at column x of w (linear between points) x 16.
int32_t rowAt(const uint8_t* row, uint16_t n, int32_t x, int32_t w) {
  if (n == 1 || w <= 1) return row[n - 1] * 16;
  int32_t pos = x * (n - 1) * 16 / (w - 1), i = pos / 16, fr = pos % 16;
  if (i >= n - 1) return row[n - 1] * 16;
  return row[i] * 16 + (row[i + 1] - row[i]) * fr;
}

void drawLine(const Plot& p, const uint8_t* row, uint16_t n, bool step, bool area, uint16_t c, uint16_t under, Rect r,
              Rect area_, uint16_t* buf) {
  auto at = [&](int32_t x) -> int32_t {
    if (step) { int32_t j = (x - p.b.x) * n / p.b.w; return yOf(p, row[j < n ? j : n - 1] * 16); }
    return yOf(p, rowAt(row, n, x - p.b.x, p.b.w));
  };
  int32_t bottom = p.b.y + p.b.h - 1;
  for (int16_t x = r.x; x < r.x + r.w; x++) {
    int32_t y = at(x), top = y, bot = y + 1;
    if (x > p.b.x) { int32_t py = at(x - 1); if (py < top) top = py; if (py + 1 > bot) bot = py + 1; }   // steep: joined
    if (area) fill(area_, buf, clipRect({x, (int16_t)(bot + 1), 1, (int16_t)(bottom - bot)}, p.b), under);
    fill(area_, buf, clipRect({x, (int16_t)top, 1, (int16_t)(bot - top + 1)}, p.b), c);
  }
}

void seriesDraw(const Item& it, const Frame&, uint16_t bg, Rect area, uint16_t* buf) {
  Rect b = boxOf(it), r = clipRect(b, area);
  const FeedSlot* s = shown(it);
  Plot p{b, b.h - 3};
  if (!s || !s->cols || !s->rows) { fill(area, buf, clipRect({b.x, (int16_t)(b.y + b.h - 1), b.w, 1}, b), ui(kUiFaint)); return; }
  uint8_t mark = markOf(it, s, kMarkLine, kMarkCandle);
  if (mark == kMarkCandle && s->rows < 4) mark = kMarkLine;
  uint16_t n = s->cols;
  if (s->base) fill(area, buf, clipRect({b.x, (int16_t)yOf(p, (s->base - 1) * 16), b.w, 1}, b), mix565(bg, ui(kUiMuted), 6));
  if (mark == kMarkBar || mark == kMarkCandle) {
    for (uint16_t j = 0; j < n; j++) {
      int16_t x0 = (int16_t)(b.x + (int32_t)b.w * j / n), x1 = (int16_t)(b.x + (int32_t)b.w * (j + 1) / n);
      if (x1 <= r.x || x0 >= r.x + r.w) continue;
      int16_t gap = x1 - x0 >= 4 ? (x1 - x0 >= 8 ? 2 : 1) : 0, bw = (int16_t)(x1 - x0 - gap);
      if (bw < 1) bw = 1;
      if (mark == kMarkCandle) {   // rows: open, high, low, close
        uint8_t o = feedRow(*s, 0)[j], h = feedRow(*s, 1)[j], l = feedRow(*s, 2)[j], c = feedRow(*s, 3)[j];
        uint16_t col = c >= o ? ui(kUiOk) : ui(kUiErr);
        int16_t yh = (int16_t)yOf(p, h * 16), yl = (int16_t)yOf(p, l * 16);
        fill(area, buf, clipRect({(int16_t)(x0 + bw / 2), yh, 1, (int16_t)(yl - yh + 1)}, b), col);
        int16_t yt = (int16_t)yOf(p, (c > o ? c : o) * 16), yb = (int16_t)yOf(p, (c > o ? o : c) * 16);
        fill(area, buf, clipRect({x0, yt, bw, (int16_t)(yb - yt + 1)}, b), col);
        continue;
      }
      int32_t acc = 0;   // rows stack
      for (uint8_t k = 0; k < s->rows; k++) {
        int32_t h = feedRow(*s, k)[j] * (b.h - 1) / 255;
        if (!h && s->rows == 1) h = 1;
        uint16_t col = s->rows == 1 ? (j + 1 == n ? colorOf(it, kUiAccent) : mix565(bg, colorOf(it, kUiAccent), 9)) : rowColor(it, k);
        fill(area, buf, clipRect({x0, (int16_t)(b.y + b.h - acc - h), bw, (int16_t)h}, b), col);
        acc += h;
      }
    }
  } else if (mark == kMarkDot) {
    for (uint8_t k = 0; k < s->rows; k++)
      for (uint16_t j = 0; j < n; j++) {
        int16_t x = (int16_t)(b.x + 1 + (n > 1 ? (int32_t)(b.w - 3) * j / (n - 1) : (b.w - 3) / 2));
        fill(area, buf, clipRect({(int16_t)(x - 1), (int16_t)(yOf(p, feedRow(*s, k)[j] * 16) - 1), 3, 3}, b), rowColor(it, k));
      }
  } else {
    for (uint8_t k = s->rows; k-- > 0;)   // the first row last: on top
      drawLine(p, feedRow(*s, k), n, mark == kMarkStep, mark == kMarkArea && k == 0, rowColor(it, k),
               mix565(bg, rowColor(it, k), 3), r, area, buf);
    if (mark != kMarkStep)
      fill(area, buf, clipRect({(int16_t)(b.x + b.w - 4), (int16_t)(yOf(p, feedRow(*s, 0)[n - 1] * 16) - 1), 4, 4}, b), ui(kUiFg));
  }
  const char* rg = feedStr(*s, kStrR);   // "low|high": the range, faint, at the left
  if (*rg && b.h >= 40) {
    char lo[24];
    uint8_t k = 0;
    while (rg[k] && rg[k] != '|' && k < sizeof lo - 1) { lo[k] = rg[k]; k++; }
    lo[k] = 0;
    if (rg[k] == '|') text(kText16, (int16_t)(b.x + 2), b.y, rg + k + 1, ui(kUiMuted), b, area, buf);
    text(kText16, (int16_t)(b.x + 2), (int16_t)(b.y + b.h - 17), lo, ui(kUiMuted), b, area, buf);
  }
}

// ---------------------------------------------------------------- grid: cells row by row, brighter = more
void gridDraw(const Item& it, const Frame&, uint16_t bg, Rect area, uint16_t* buf) {
  Rect b = boxOf(it);
  const FeedSlot* s = shown(it);
  if (!s || !s->cols) { fill(area, buf, clipRect({b.x, (int16_t)(b.y + b.h - 1), b.w, 1}, b), ui(kUiFaint)); return; }
  uint16_t n = s->cols, gw = s->gw ? s->gw : n, gr = (uint16_t)((n + gw - 1) / gw);
  int16_t cw = (int16_t)(b.w / gw), ch = (int16_t)(b.h / gr);
  if (cw < 1 || ch < 1) return;
  int16_t gap = cw >= 4 && ch >= 4 ? 1 : 0;
  uint16_t c = colorOf(it, kUiOk);
  const uint8_t* row = feedRow(*s, 0);
  for (uint16_t k = 0; k < n; k++) {
    Rect cell{(int16_t)(b.x + (k % gw) * cw), (int16_t)(b.y + (k / gw) * ch), (int16_t)(cw - gap), (int16_t)(ch - gap)};
    fill(area, buf, clipRect(cell, b), row[k] ? mix565(bg, c, 5 + row[k] * 11 / 255) : mix565(bg, ui(kUiLine), 12));
  }
}

// ---------------------------------------------------------------- radial: angles clockwise from 12 o'clock
// Angle of (dx, dy) (screen axes: dy down) in 1/16 degrees, 0..5759; atan by x(pi/4) + 0.273 x (1 - x), within 0.3 deg.
int32_t angle16(int32_t dx, int32_t dy) {
  int32_t X = dx, Y = -dy, ax = X < 0 ? -X : X, ay = Y < 0 ? -Y : Y;
  if (!ax && !ay) return 0;
  int32_t t = (ay >= ax ? ax * 1024 / ay : ay * 1024 / ax);
  int32_t a = (720 * t + 250 * t * (1024 - t) / 1024) / 1024;
  int32_t base = ay >= ax ? a : 1440 - a;
  if (X >= 0) return Y >= 0 ? base : 2880 - base;
  return Y < 0 ? 2880 + base : (5760 - base) % 5760;
}

void radialDraw(const Item& it, const Frame&, uint16_t, Rect area, uint16_t* buf) {
  Rect b = boxOf(it), r = clipRect(b, area);
  const FeedSlot* s = shown(it);
  uint8_t mark = markOf(it, s, kMarkGauge, kMarkPie);
  bool half = mark == kMarkGauge;
  int32_t ro = half ? (b.w / 2 < b.h - 18 ? b.w / 2 : b.h - 18) :   // half: the label's 17 px row fits under the centre
                    (b.w < b.h ? b.w : b.h) / 2;
  int32_t ri = mark == kMarkPie ? 0 : ro * 72 / 100;
  int32_t cx = b.x + b.w / 2, cy = half ? b.y + ro : b.y + b.h / 2;
  const uint8_t* row = s && s->cols ? feedRow(*s, 0) : nullptr;
  uint16_t n = row ? s->cols : 0;
  uint32_t sum = 0;
  for (uint16_t k = 0; k < n; k++) sum += row[k];
  for (int32_t y = r.y; y < r.y + r.h; y++) {
    if (half && y > cy) break;
    for (int32_t x = r.x; x < r.x + r.w; x++) {
      int32_t dx = x - cx, dy = y - cy, d2 = dx * dx + dy * dy;
      if (d2 > ro * ro || d2 < ri * ri) continue;
      int32_t th = angle16(dx, dy);
      uint16_t col = ui(kUiLine);
      if (half) { if (row && (th + 1440) % 5760 < (int32_t)row[0] * 2880 / 255) col = colorOf(it, kUiAccent); }
      else if (mark == kMarkRing) { if (row && th < (int32_t)row[0] * 5760 / 255) col = colorOf(it, kUiAccent); }
      else if (sum) {   // donut, pie: one slice per byte
        uint32_t acc = 0;
        for (uint16_t k = 0; k < n; k++) {
          acc += row[k];
          if ((uint32_t)th * sum < acc * 5760u) { col = rowColor(it, (uint8_t)(k % 4)); break; }
        }
      }
      buf[(y - area.y) * area.w + (x - area.x)] = col;
    }
  }
  if (mark == kMarkPie) return;
  const char* t = s ? feedStr(*s, kStrT) : "-";
  const char* l = s ? feedStr(*s, kStrL) : "";
  int16_t ty = (int16_t)(half ? cy - 16 : cy - (*l ? 16 : 8));
  text(kText16, (int16_t)(cx - textWidth(kText16, t) / 2), ty, t, s ? ui(kUiFg) : ui(kUiFaint), b, area, buf);
  if (*l) text(kText16, (int16_t)(cx - textWidth(kText16, l) / 2), (int16_t)(ty + 17), l, ui(kUiMuted), b, area, buf);
}

// ---------------------------------------------------------------- text: big number, ticker, small table
constexpr uint16_t kTickerMs = 50;

void bigDraw(const Item& it, const FeedSlot* s, Rect b, Rect area, uint16_t* buf) {
  if (!s) { text(kText32, it.x, (int16_t)(it.y + 18), "-", ui(kUiFaint), b, area, buf); return; }
  text(kText16, it.x, it.y, feedStr(*s, kStrL), ui(kUiMuted), b, area, buf);
  const char* t = feedStr(*s, kStrT);
  text(kText32, it.x, (int16_t)(it.y + 18), t, colorOf(it, kUiFg), b, area, buf);
  text(kText16, (int16_t)(it.x + textWidth(kText32, t) + 4), (int16_t)(it.y + 32), feedStr(*s, kStrU), ui(kUiMuted), b, area, buf);
  const char* c = feedStr(*s, kStrC);
  if (!*c) return;
  bool down = c[0] == '-';
  uint16_t col = down ? ui(kUiErr) : ui(kUiOk);
  int16_t ay = (int16_t)(it.y + 56);
  for (int16_t k = 0; k < 7; k++) {   // a 13 x 7 triangle, point up or down
    int16_t row = down ? (int16_t)(ay + 4 + k) : (int16_t)(ay + 10 - k);
    fill(area, buf, clipRect({(int16_t)(it.x + k), row, (int16_t)(13 - 2 * k), 1}, b), col);
  }
  text(kText16, (int16_t)(it.x + 18), (int16_t)(it.y + 52), c, col, b, area, buf);
}

const char* tickerText(const FeedSlot* s, char* tmp, uint8_t cap) {
  if (!s) return "-";
  if (*feedStr(*s, kStrM)) return feedStr(*s, kStrM);
  uint8_t k = 0;
  for (uint8_t w = kStrL; w <= kStrC; w++)
    for (const char* p = feedStr(*s, w); *p && k < cap - 2; p++) { tmp[k++] = *p; if (!p[1]) tmp[k++] = ' '; }
  tmp[k] = 0;
  return tmp;
}

void tableDraw(const Item& it, const FeedSlot* s, Rect b, Rect area, uint16_t* buf) {
  const char* p = s ? feedStr(*s, kStrM) : "";
  for (uint8_t row = 0; *p && row < 6; row++) {
    char cell[2][48];
    for (uint8_t c = 0; c < 2; c++) {
      uint8_t k = 0;
      while (*p && *p != '|' && (c || *p != ';')) { if (k < 47) cell[c][k++] = *p; p++; }
      cell[c][k] = 0;
      if (*p == ';' && !c) p++;
    }
    if (*p == '|') p++;
    int16_t y = (int16_t)(b.y + row * 18);
    text(kText16, b.x, y, cell[0], ui(kUiMuted), b, area, buf);
    text(kText16, (int16_t)(b.x + b.w - textWidth(kText16, cell[1])), y, cell[1], colorOf(it, kUiFg), b, area, buf);
  }
}

void textDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  Rect b = boxOf(it);
  const FeedSlot* s = shown(it);
  uint8_t mark = markOf(it, s, kMarkBig, kMarkTable);
  if (mark == kMarkBig) { bigDraw(it, s, b, area, buf); return; }
  if (mark == kMarkTable) { tableDraw(it, s, b, area, buf); return; }
  char tmp[40];
  const char* t = tickerText(s, tmp, sizeof tmp);
  int32_t loop = textWidth(kText16, t) + b.w;   // off the right edge, across, off the left
  int32_t off = (int32_t)(f.ms / 25 % (uint32_t)(loop > 0 ? loop : 1));
  text(kText16, (int16_t)(b.x + b.w - off), (int16_t)(b.y + (b.h - 16) / 2), t, colorOf(it, kUiFg), b, area, buf);
}
uint8_t textDirty(const Item& it, uint16_t bg, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  if (prev.ms / kTickerMs != cur.ms / kTickerMs && markOf(it, shown(it), kMarkBig, kMarkTable) == kMarkTicker) {
    *out = *span = boxOf(it);
    return 1;
  }
  return feedDirty(it, bg, prev, cur, out, span);
}

uint8_t seriesMark(const char* p, uint32_t n) { return markIn(p, n, kMarkLine, kMarkCandle); }
uint8_t gridMark(const char* p, uint32_t n) { return markIn(p, n, kMarkHeat, kMarkHeat); }
uint8_t radialMark(const char* p, uint32_t n) { return markIn(p, n, kMarkGauge, kMarkPie); }
uint8_t textMark(const char* p, uint32_t n) { return markIn(p, n, kMarkBig, kMarkTable); }

constexpr uint16_t kNeed = kKeyT | kKeyX | kKeyY | kKeyW | kKeyH | kKeySrc, kMay = kNeed | kKeyC | kKeyMark;
}  // namespace

SMALLTV_COMPONENT(series) = {"series", kNeed, kMay, kCompThemed, 0, nullptr, feedDirty, seriesDraw, seriesMark};
SMALLTV_COMPONENT(grid) = {"grid", kNeed, kMay, kCompThemed, 0, nullptr, feedDirty, gridDraw, gridMark};
SMALLTV_COMPONENT(radial) = {"radial", kNeed, kMay, kCompThemed, 0, nullptr, feedDirty, radialDraw, radialMark};
SMALLTV_COMPONENT(text) = {"text", kNeed, kMay, kCompThemed, kTickerMs, nullptr, textDirty, textDraw, textMark};

#ifdef __wasm__
// The studio: a made-up or relay answer into slot i (the screen's i-th src name), as the device would hold it.
static char g_feedBuf[kFeedMax];
extern "C" __attribute__((export_name("feed_buf"))) char* feed_buf() { return g_feedBuf; }
extern "C" __attribute__((export_name("feed_set"))) int feed_set(int slot, uint32_t n) {
  if (slot < 0 || slot >= kSrcMax) return 0;
  if (n == 0) { feedClear((uint8_t)slot); return 1; }
  return feedParse(g_feedBuf, n, (uint8_t)slot) ? 0 : 1;
}
#endif
