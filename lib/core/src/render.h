#pragma once
#include <stdint.h>

// Tile renderer for screen files: draws any rectangle of the 240x240 screen into a caller
// buffer (RGB565, row-major). Pure code: no libc, no allocation, so it also builds for wasm.

#ifdef ARDUINO
#include <pgmspace.h>
#include <string.h>   // the ESP32 core's memcpy_P is memcpy
#else
#define PROGMEM
#define pgm_read_byte(p) (*(const uint8_t*)(p))
#define pgm_read_word(p) (*(const uint16_t*)(p))
#define pgm_read_dword(p) (*(const uint32_t*)(p))
#endif

struct Rect { int16_t x, y, w, h; };
struct Glyph { uint8_t w; uint32_t off; };   // w: drawn width; 1bpp at 1/scale, (w/scale+7)/8 bytes per row, h/scale rows
struct Font { uint8_t h, asc, cell; const Glyph* g; const uint8_t* bits; uint8_t scale; };  // g order "0123456789:-"; h, asc, cell drawn px
extern const Font kFontClock88, kFontClock76;   // the screen-file sizes: 88 = 6x, 76 = 5x the same 16 px glyphs (font_clock.h)

// An item's t is an index into the component table kComponents[] (Component below; tools/features.py generates the
// table: the core's rect and clock, then each feature's components in custom_features order, then the core's picture).
// rect: x,y,w,h,c. clock: x,y,c,h12,size (76 or 88; 0 = 88); h12 missing = kH12Inherit,
// drawn as Frame.h12 (the system setting). For a component with kCompBoxed the parser
// sets x,w,h: the box the component never draws outside of (componentBox).
// picture: x, y (both optional, 0): frame 0 of /picture.stv (asset.h) with its top-left there; no file, nothing.
// src (a component with kKeySrc): the name of a data source, e.g. a relay adapter; the screen keeps up to kSrcMax
// distinct names (Screen.src) and Item.src is 1 + the index of its name there (0 = none).
// mark (a component with kKeyMark and a mark() hook): a word naming how it draws (e.g. "line", "bar"); the parser
// keeps the hook's code in Item.size, the byte only the clock uses otherwise (88 = not given).
static constexpr uint8_t kH12Off = 0, kH12On = 1, kH12Inherit = 2;   // Item.h12: a missing key inherits
struct Item { uint8_t t; uint8_t src; int16_t x, y, w, h; uint16_t c; uint8_t h12; uint8_t size; };
static constexpr uint8_t kItemsMax = 16;
static constexpr uint8_t kSrcMax = 3, kSrcName = 12;   // names [a-z0-9_-]{1,11}, 0-terminated
// dropped: items the parser left out because this build has no such component (screen_file.h).
struct Screen { uint16_t bg; uint8_t n; uint8_t dropped; Item items[kItemsMax]; char src[kSrcMax][kSrcName]; };
static_assert(sizeof(Item) == 14 && sizeof(Screen) == 264, "g_screen and the PUT copy are in RAM: keep the sizes");
// Data the components are bound to. mon 1..12, wday 0 = Sunday.
// ms: millis() of the frame, for animations (a component turns it into its own ticks), whatever timeValid is.
// nowUtc: Unix seconds, 0 unless timeValid.
// h12: the system 12-hour setting, for clock items that inherit (it sits in the padding after wifiLost).
// data: what features keep per frame (a forecast), each at the offset tools/features.py gives it (feature.json
// "frame": bytes); compared between frames by their components' dirty().
static constexpr uint8_t kFrameDataB = 68;
struct Frame { bool timeValid; uint8_t hh, mm; uint8_t mon, mday, wday; bool wifiLost; bool h12; uint32_t ms; uint32_t nowUtc;
               alignas(4) uint8_t data[kFrameDataB]; };
static_assert(sizeof(Frame) == 84, "h12 must stay in the padding: g_shown and the stack frames keep their size");

static constexpr int16_t kScreenW = 240, kScreenH = 240;
// Every row shows, but the case covers the bottom rows when the screen is seen from above (hardware.md). A picture (a
// generated face, a map, a background) fills the screen, down to kPaintH = the last row; what must be read (text,
// numbers, icons, a sprite) keeps a margin and stays in rows 0..kSafeH - 1.
static constexpr int16_t kSafeH = 230, kPaintH = 240;
static constexpr int16_t kTileRows = 16;
static constexpr uint32_t kTilePx = 240 * kTileRows;

// Intersection of a and b; {0,0,0,0} when they do not overlap.
inline Rect clipRect(Rect a, Rect b) {
  int16_t x0 = a.x > b.x ? a.x : b.x, y0 = a.y > b.y ? a.y : b.y;
  int16_t x1 = (a.x + a.w < b.x + b.w) ? a.x + a.w : b.x + b.w;
  int16_t y1 = (a.y + a.h < b.y + b.h) ? a.y + a.h : b.y + b.h;
  if (x1 <= x0 || y1 <= y0) return {0, 0, 0, 0};
  return {x0, y0, (int16_t)(x1 - x0), (int16_t)(y1 - y0)};
}

// One 5- or 6-bit field of an RGB565 pair, moved from a toward b by n/16: a + (b - a) * n / 16 with C
// division (truncates toward zero), placed back at its shift.
inline uint16_t mixField(uint16_t a, uint16_t b, int n, int shift, int mask) {
  int from = (a >> shift) & mask, to = (b >> shift) & mask;
  return (uint16_t)((from + (to - from) * n / 16) << shift);
}

// b over a by n/16 per channel, n clamped to 0..16 (0 = a, 16 = b); dims colors (wifi lost, a feature's map rings).
inline uint16_t mix565(uint16_t a, uint16_t b, int n) {
  n = n < 0 ? 0 : (n > 16 ? 16 : n);
  return mixField(a, b, n, 11, 31) | mixField(a, b, n, 5, 63) | mixField(a, b, n, 0, 31);
}

// Clock cells, left to right: hour tens, hour ones, colon, minute tens, minute ones.
// Digit cells are the font's cell wide whatever the digit, so a cell's place never moves.
uint8_t clockCells(const Item& it, Rect out[5]);
const Font& clockFont(const Item& it);
// Box of the item: its component's box() (clock: from its font; the others: fixed PoC sizes), else x, y, w, h.
Rect componentBox(const Item& it);
// Clock: cells whose glyph differs between prev and cur, in item order; all five when timeValid flips.
// Other components: the whole box when what it shows (text, color, bars) differs. If more than max,
// returns one rect: the bounding box of every item that changed. max == 0 returns 0.
uint8_t screenDirty(const Screen& s, const Frame& prev, const Frame& cur, Rect* out, uint8_t max);
// Animated components on s (Component.tickMs; ADR-0005 decision 8: only the ones on screen count): one is due a
// new picture between millis() a and b; ms from now to the next such tick (cap when there is none sooner).
bool screenTicked(const Screen& s, uint32_t a, uint32_t b);
uint32_t screenTickWaitMs(const Screen& s, uint32_t now, uint32_t cap);
// Draws area into buf (area.w*area.h pixels): bg, then items in order (later on top). Glyph edges are
// antialiased against the pixel already underneath (bg or an earlier item), not against bg.
void screenRender(const Screen& s, const Frame& f, Rect area, uint16_t* buf);

// A screen file component (docs/adr/0005-feature-modules.md decision 2), one "t". Lives in flash; the renderer and the
// parser know components only through these fields, so a feature adds one without touching the core.
enum : uint16_t { kKeyT = 1, kKeyX = 2, kKeyY = 4, kKeyW = 8, kKeyH = 16, kKeyC = 32, kKeyH12 = 64, kKeySize = 128,
                  kKeySrc = 256, kKeyMark = 512 };   // item keys
// at most once a screen; the parser sets x, w, h from box(); keeps a state block while its face is shown (gen_kit.h);
// draws its colours through ui() (a screen of only such components follows the theme, uiTheme below); has a light
// picture of its own (uiTheme below: a clock over it draws in the light fg)
enum : uint8_t { kCompOnce = 1, kCompBoxed = 2, kCompState = 4, kCompThemed = 8, kCompLightPic = 16 };
static constexpr uint8_t kDirtyMax = 5;             // rects one item may report
struct Component {
  char name[17];          // "t", then any older names it also reads, each 0-terminated ("new\0old")
  uint16_t need, may;     // kKey* bits the item must and may have
  uint8_t flags;          // kComp*
  uint16_t tickMs;        // redrawn every tickMs whatever the data (an animation); 0 = only when what it shows changes
  Rect (*box)(const Item& it);   // where it draws; nullptr = the item's x, y, w, h
  // What changed between two frames: up to kDirtyMax rects into out and their cover into *span; returns the count.
  // nullptr = never changes on its own (a new screen file redraws it).
  uint8_t (*dirty)(const Item& it, uint16_t bg, const Frame& prev, const Frame& cur, Rect* out, Rect* span);
  void (*draw)(const Item& it, const Frame& f, uint16_t bg, Rect area, uint16_t* buf);
  // "mark" word (n bytes) -> the component's code for it (< 88), or 0xFF: not one of its marks. nullptr = no marks.
  uint8_t (*mark)(const char* s, uint32_t n);
};
#define SMALLTV_COMPONENT(id) extern const Component component_##id PROGMEM; const Component component_##id PROGMEM

#ifndef ARDUINO
#define pgm_read_ptr(p) (*(const void* const*)(p))
#endif
// A flash struct copied out (the ESP8266 reads flash in whole words only; elsewhere a plain copy).
template <class T> T pgmGet(const T* p) {
#ifdef ARDUINO
  T v; memcpy_P(&v, p, sizeof v); return v;
#else
  return *p;
#endif
}
// Generated (tools/features.py, features_pure.cpp).
extern const Component* const kComponents[] PROGMEM;
extern const uint8_t kComponentsN PROGMEM;
inline uint8_t componentCount() { return pgm_read_byte(&kComponentsN); }
inline const Component* componentPtr(uint8_t i) { return (const Component*)pgm_read_ptr(&kComponents[i]); }
inline Component componentAt(uint8_t i) { return pgmGet(componentPtr(i)); }
inline uint16_t componentTickMs(uint8_t i) { return pgm_read_word(&componentPtr(i)->tickMs); }
inline uint8_t componentFlags(uint8_t i) { return pgm_read_byte(&componentPtr(i)->flags); }
// One function pointer of component i, read on its own: componentFn(i, &Component::draw).
template <class F> F componentFn(uint8_t i, F Component::*m) { return (F)pgm_read_ptr(&(componentPtr(i)->*m)); }
static constexpr uint8_t kNoComponent = 0xFF;
// Index of the component that reads "t" s (n bytes, need not be 0-terminated), or kNoComponent.
uint8_t componentFind(const char* s, uint32_t n);
uint8_t componentFind(const char* s);   // 0-terminated
// Theme (Settings.theme): auto (light from sunrise to sunset at the device place, sun.h, and before the clock is set),
// dark or light. uiTheme sets it (normal.cpp, every frame; the studio). kThemeNone, never set: the look from before
// themes (the goldens, the tests that do not ask for one).
// uiThemeLight(f): light now? Fixed: the setting; auto: the sun; none: no.
// A light screen: every item has kCompThemed and bg and every item's colour are colour roles (the clock face, a
// feature's face of such components): screenRender turns bg, and a component turns each role through ui(), to its
// light value (docs/reference/design-tokens.ko.md); uiLight() says so (for a component's own picture colours, e.g. icons). Every
// other screen (one colour of its own is enough) draws its colours as written; a component with a light picture of
// its own (kCompLightPic) picks it from uiThemeLight(f), and a clock on such a screen then draws in the light fg.
// uiThemeFlipped(f): keeps uiThemeLight(f) (uiDay()) and says when it changed: the device redraws the whole screen
// then, once at sunrise and once at sunset. uiDay() serves what draws without a Frame (a takeover, an overlay).
static constexpr uint8_t kThemeAuto = 0, kThemeDark = 1, kThemeLight = 2, kThemeNone = 255;
void uiTheme(uint8_t setting);
uint8_t uiThemeSetting();
bool uiThemeLight(const Frame& f);
bool uiThemeFlipped(const Frame& f);
bool uiDay();
bool uiLight();
uint16_t uiLightOf(uint16_t c);   // a role's light value, c if it is not a role's
uint16_t ui(uint16_t c);          // uiLightOf(c) on a light screen, else c
// The pieces components share (render.cpp).
Rect cover(Rect a, Rect b);   // smallest rect covering both; an empty a gives b
void fillRect(Rect area, uint16_t* buf, Rect r, uint16_t c);   // r inside area
