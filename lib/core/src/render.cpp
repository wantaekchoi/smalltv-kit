#include "render.h"
#include "gen_kit.h"   // genFace: a face entered takes its state block
#include "font_clock.h"
#include "asset.h"
#include "text.h"
#include "ui_tokens.h"   // kUiFaint: an unsynced clock; UI_THEME_PAIRS: ui()
#include "sun.h"         // uiThemeLight: auto

namespace {

int16_t lesser(int16_t p, int16_t q) { return p < q ? p : q; }
int16_t greater(int16_t p, int16_t q) { return p > q ? p : q; }

constexpr uint8_t kBlank = 0xFF;   // cell drawn as background only (12-hour leading zero)
constexpr uint8_t kColon = 10, kDash = 11;

// Glyph index per clock cell.
void clockGlyphs(const Item& it, const Frame& f, uint8_t g[5]) {
  g[2] = kColon;
  if (!f.timeValid || f.hh > 23 || f.mm > 59) { g[0] = g[1] = g[3] = g[4] = kDash; return; }
  uint8_t h = f.hh;
  bool h12 = it.h12 == kH12Inherit ? f.h12 : it.h12 == kH12On;
  if (h12) h = (h % 12 == 0) ? 12 : h % 12;
  g[0] = (h12 && h < 10) ? kBlank : h / 10;
  g[1] = h % 10;
  g[3] = f.mm / 10;
  g[4] = f.mm % 10;
}


// Glyph centred in its cell, cell clipped to area. Pixels outside the glyph keep what is under.
void drawGlyph(Rect area, uint16_t* buf, const Font& f, Rect cell, uint8_t gi, uint16_t c) {
  if (gi == kBlank) return;
  const Glyph& g = f.g[gi];
  Rect gr = {(int16_t)(cell.x + (cell.w - g.w) / 2), cell.y, g.w, f.h};
  Rect r = clipRect(clipRect(gr, cell), area);
  uint32_t stride = (g.w / f.scale + 7u) / 8u;
  for (int32_t y = r.y; y < r.y + r.h; y++) {
    const uint8_t* row = f.bits + g.off + (uint32_t)((y - gr.y) / f.scale) * stride;
    for (int32_t x = r.x; x < r.x + r.w; x++) {
      int32_t gx = (x - gr.x) / f.scale;
      if (pgm_read_byte(row + gx / 8) & (0x80 >> (gx % 8))) buf[(y - area.y) * area.w + (x - area.x)] = c;
    }
  }
}
}  // namespace

namespace {
uint8_t g_theme = kThemeNone;
bool g_light;   // the screen being drawn has its roles turned light (screenRender)
bool g_ink;     // the screen being drawn is a light picture (kCompLightPic): a clock on it in the light fg
bool g_day;     // uiThemeFlipped's last answer (uiDay)
const uint16_t kThemePairs[][2] PROGMEM = {UI_THEME_PAIRS};
constexpr uint8_t kThemeRoles = sizeof kThemePairs / sizeof *kThemePairs;
// Index of the role whose dark value is c, or kThemeRoles: not a role's colour.
uint8_t roleOf(uint16_t c) {
  uint8_t i = 0;
  while (i < kThemeRoles && pgm_read_word(&kThemePairs[i][0]) != c) i++;
  return i;
}
// s is a themed screen: every item's component has kCompThemed, and bg and every item's colour are roles' colours (an
// item without c holds 0, the bg role). A screen with its own colours (a yellow clock, a #FFFFFF one, a navy band)
// keeps them all: one of them turned and the rest kept could vanish on white.
bool themedScreen(const Screen& s, uint8_t items) {
  if (roleOf(s.bg) == kThemeRoles) return false;
  for (uint8_t i = 0; i < items; i++)
    if (!(componentFlags(s.items[i].t) & kCompThemed) || roleOf(s.items[i].c) == kThemeRoles) return false;
  return true;
}
}  // namespace

void uiTheme(uint8_t setting) { g_theme = setting; }
uint8_t uiThemeSetting() { return g_theme; }
bool uiThemeLight(const Frame& f) {
  if (g_theme != kThemeAuto) return g_theme == kThemeLight;
  if (!f.timeValid) return true;   // day until the clock is set, as a sky that follows the time
  int16_t rise, set;
  sunTimes(f, &rise, &set);
  return sunUp(f.hh * 60 + f.mm, rise, set);
}
bool uiThemeFlipped(const Frame& f) {
  bool d = uiThemeLight(f), was = g_day;
  g_day = d;
  return d != was;
}
bool uiDay() { return g_day; }
bool uiLight() { return g_light; }
uint16_t uiLightOf(uint16_t c) {
  uint8_t i = roleOf(c);
  return i < kThemeRoles ? pgm_read_word(&kThemePairs[i][1]) : c;
}
uint16_t ui(uint16_t c) { return g_light ? uiLightOf(c) : c; }

Rect cover(Rect a, Rect b) {
  if (a.w <= 0 || a.h <= 0) return b;
  int16_t x = lesser(a.x, b.x), y = lesser(a.y, b.y);
  return {x, y, (int16_t)(greater(a.x + a.w, b.x + b.w) - x), (int16_t)(greater(a.y + a.h, b.y + b.h) - y)};
}

void fillRect(Rect area, uint16_t* buf, Rect r, uint16_t c) {
  for (int32_t y = r.y; y < r.y + r.h; y++)
    for (int32_t x = r.x; x < r.x + r.w; x++) buf[(y - area.y) * area.w + (x - area.x)] = c;
}

const Font& clockFont(const Item& it) { return it.size == 76 ? kFontClock76 : kFontClock88; }

uint8_t clockCells(const Item& it, Rect out[5]) {
  const Font& f = clockFont(it);
  int16_t x = it.x;
  for (uint8_t i = 0; i < 5; i++) {
    int16_t w = (i == 2) ? f.g[kColon].w : f.cell;
    out[i] = {x, it.y, w, f.h};
    x += w;
  }
  return 5;
}

// --- the core's components (tools/features.py puts rect and clock first, picture last) ---
namespace {
void rectDraw(const Item& it, const Frame&, uint16_t, Rect area, uint16_t* buf) {
  fillRect(area, buf, clipRect({it.x, it.y, it.w, it.h}, area), ui(it.c));
}

Rect clockBox(const Item& it) {
  Rect c[5];
  clockCells(it, c);
  return {it.x, it.y, (int16_t)(c[4].x + c[4].w - it.x), clockFont(it).h};
}
// Cells whose glyph differs, in item order; all five when timeValid flips.
uint8_t clockDirty(const Item& it, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  uint8_t a[5], b[5];
  clockGlyphs(it, prev, a);
  clockGlyphs(it, cur, b);
  Rect cells[5];
  clockCells(it, cells);
  uint8_t n = 0;
  for (uint8_t k = 0; k < 5; k++)
    if (a[k] != b[k] || prev.timeValid != cur.timeValid) out[n++] = cells[k];
  *span = cover(cells[0], cells[4]);
  return n;
}
void clockDraw(const Item& it, const Frame& f, uint16_t, Rect area, uint16_t* buf) {
  uint8_t g[5];
  clockGlyphs(it, f, g);
  Rect cells[5];
  clockCells(it, cells);
  uint16_t c = ui(f.timeValid ? it.c : kUiFaint);   // --:-- in the PoC's faint grey
  if (g_ink) c = uiLightOf(f.timeValid ? kUiFg : kUiFaint);
  for (uint8_t k = 0; k < 5; k++) drawGlyph(area, buf, clockFont(it), cells[k], g[k], c);
}

Rect pictureBox(const Item& it) {
  const AssetHead* h = assetHead(kAssetPicture);
  return clipRect({it.x, it.y, (int16_t)(h ? h->w : 0), (int16_t)(h ? h->h : 0)}, {0, 0, kScreenW, kScreenH});
}
// One still frame: never dirty; a new file redraws all (normal.cpp).
void pictureDraw(const Item& it, const Frame&, uint16_t, Rect area, uint16_t* buf) {
  assetDraw(kAssetPicture, 0, it.x, it.y, 0, 0, area, buf);
}


}  // namespace

SMALLTV_COMPONENT(rect) = {"rect", kKeyT | kKeyX | kKeyY | kKeyW | kKeyH | kKeyC, kKeyT | kKeyX | kKeyY | kKeyW | kKeyH | kKeyC, kCompThemed, 0,
                           nullptr, nullptr, rectDraw, nullptr};
SMALLTV_COMPONENT(clock) = {"clock", kKeyT | kKeyX | kKeyY | kKeyC, kKeyT | kKeyX | kKeyY | kKeyC | kKeyH12 | kKeySize, kCompBoxed | kCompThemed, 0,
                            clockBox, clockDirty, clockDraw, nullptr};
SMALLTV_COMPONENT(picture) = {"picture", kKeyT, kKeyT | kKeyX | kKeyY, kCompOnce, 0, pictureBox, nullptr, pictureDraw, nullptr};

uint8_t componentFind(const char* s, uint32_t n) {
  for (uint8_t i = 0; i < componentCount(); i++) {
    const char* p = ((const Component*)pgm_read_ptr(&kComponents[i]))->name;
    const char* end = p + sizeof(Component::name);
    while (p < end && pgm_read_byte(p)) {   // each name in turn
      uint32_t k = 0;
      while (k < n && p + k < end && pgm_read_byte(p + k) == (uint8_t)s[k]) k++;
      if (k == n && (p + k == end || !pgm_read_byte(p + k))) return i;
      while (p < end && pgm_read_byte(p)) p++;
      p++;
    }
  }
  return kNoComponent;
}

uint8_t componentFind(const char* s) {
  uint32_t n = 0;
  while (s[n]) n++;
  return componentFind(s, n);
}

Rect componentBox(const Item& it) {
  auto box = componentFn(it.t, &Component::box);
  return box ? box(it) : Rect{it.x, it.y, it.w, it.h};
}

bool screenTicked(const Screen& s, uint32_t a, uint32_t b) {
  for (uint8_t i = 0; i < s.n; i++) {
    uint16_t ms = componentTickMs(s.items[i].t);
    if (ms && a / ms != b / ms) return true;
  }
  return false;
}

uint32_t screenTickWaitMs(const Screen& s, uint32_t now, uint32_t cap) {
  for (uint8_t i = 0; i < s.n; i++) {
    uint16_t ms = componentTickMs(s.items[i].t);
    if (ms && ms - now % ms < cap) cap = ms - now % ms;
  }
  return cap;
}

uint8_t screenDirty(const Screen& s, const Frame& prev, const Frame& cur, Rect* out, uint8_t max) {
  uint8_t n = 0;
  Rect all = {0, 0, 0, 0};
  uint8_t items = s.n > kItemsMax ? kItemsMax : s.n;
  for (uint8_t i = 0; i < items; i++) {
    const Item& it = s.items[i];
    auto dirty = componentFn(it.t, &Component::dirty);
    if (!dirty) continue;
    Rect r[kDirtyMax], span;
    uint8_t k = dirty(it, s.bg, prev, cur, r, &span);
    for (uint8_t j = 0; j < k; j++) {
      if (n < max) out[n] = r[j];
      if (n < 255) n++;
    }
    if (k) all = cover(all, span);
  }
  if (max == 0) return 0;
  if (n > max) { out[0] = all; return 1; }
  return n;
}

void screenRender(const Screen& s, const Frame& f, Rect area, uint16_t* buf) {
  if (area.w <= 0 || area.h <= 0) return;
  genFace(s);
  uint8_t items = s.n > kItemsMax ? kItemsMax : s.n;
  bool day = uiThemeLight(f), pic = false;
  for (uint8_t i = 0; i < items; i++) pic |= (componentFlags(s.items[i].t) & kCompLightPic) != 0;
  g_light = day && themedScreen(s, items);
  g_ink = day && pic;
  uint16_t bg = ui(s.bg);
  fillRect(area, buf, area, bg);
  for (uint8_t i = 0; i < items; i++) componentFn(s.items[i].t, &Component::draw)(s.items[i], f, bg, area, buf);
}
