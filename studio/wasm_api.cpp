// Renderer for the browser: lib/core compiled for wasm32-freestanding behind fixed buffers (no allocation).
#include <stdint.h>
#include "frame.h"
#include "screen_file.h"
#include "asset.h"
#include "companion.h"

// The compiler emits calls to these; there is no libc. Plain byte loops, kept from turning into
// calls to themselves by the attribute.
extern "C" {
__attribute__((optnone)) void* memset(void* d, int c, __SIZE_TYPE__ n) {
  uint8_t* p = (uint8_t*)d;
  while (n--) *p++ = (uint8_t)c;
  return d;
}
__attribute__((optnone)) void* memcpy(void* d, const void* s, __SIZE_TYPE__ n) {
  uint8_t* p = (uint8_t*)d; const uint8_t* q = (const uint8_t*)s;
  while (n--) *p++ = *q++;
  return d;
}
__attribute__((optnone)) void* memmove(void* d, const void* s, __SIZE_TYPE__ n) {
  uint8_t* p = (uint8_t*)d; const uint8_t* q = (const uint8_t*)s;
  if (p < q) while (n--) *p++ = *q++;
  else { p += n; q += n; while (n--) *--p = *--q; }
  return d;
}
int memcmp(const void* a, const void* b, __SIZE_TYPE__ n) {   // flight_poll.cpp, settings.cpp (through stub/string.h)
  const uint8_t* p = (const uint8_t*)a; const uint8_t* q = (const uint8_t*)b;
  for (; n--; p++, q++) if (*p != *q) return *p - *q;
  return 0;
}
}

static uint8_t g_in[kScreenMax];
static Screen g_screen;   // last good screen
static Frame g_frame;
static uint16_t g_out[240 * 240];

// Picture files (asset.h) live in memory here; the renderer reads them through the same callback as on the device.
static uint8_t g_asset[kAssetIds][kAssetMaxFileB];
static uint32_t g_assetLen[kAssetIds];
static int memRead(uint8_t id, uint32_t off, uint8_t* dst, uint16_t n) {
  if (id >= kAssetIds || off >= g_assetLen[id]) return 0;
  uint32_t k = g_assetLen[id] - off < n ? g_assetLen[id] - off : n;
  memcpy(dst, g_asset[id] + off, k);
  return (int)k;
}

extern "C" {
uint8_t* in_buf() { return g_in; }

int parse(uint32_t n) {
  Screen s;
  ScrErr e = screenParse((const char*)g_in, n, &s);
  if (e == ScrErr::Ok) g_screen = s;
  return (int)e;
}

const char* err_name(int e) { return scrErrName((ScrErr)e); }

void set_frame(int scenario, int hh, int mm) { g_frame = scenarioFrame(scenario, (uint8_t)hh, (uint8_t)mm); }
void set_ms(uint32_t ms) { g_frame.ms = ms; }   // the frame's clock: a generated background steps once per new tick
void set_theme(int t) { uiTheme((uint8_t)t); }   // Settings.theme (render.h); never called: the look before themes

const uint16_t* render() {
  uiThemeFlipped(g_frame);   // uiDay for what draws without a frame
  screenRender(g_screen, g_frame, {0, 0, 240, 240}, g_out);
  return g_out;
}

int item_box(int i, int16_t* xywh) {
  if (i >= 0 && i < g_screen.n) {
    const Item& it = g_screen.items[i];
    Rect r = componentBox(it);
    xywh[0] = r.x; xywh[1] = r.y; xywh[2] = r.w; xywh[3] = r.h;
  }
  return g_screen.n;
}

uint8_t* asset_buf(int id) { return g_asset[id & 1]; }

// The n bytes in asset_buf(id) as that file ("ok" or the device's reason), or n == 0: no file.
const char* asset_load(int id, uint32_t n) {
  assetSource(memRead);
  id &= 1;
  g_assetLen[id] = 0;
  assetSet((uint8_t)id, nullptr);
  if (n == 0) return "ok";
  if (n > kAssetMaxFileB) return "size";
  AssetCheck c;
  c.add(g_asset[id], n);
  AssetHead h;
  const char* e = c.end(&h);
  if (e[0] != 'o') return e;
  g_assetLen[id] = n;
  return assetSet((uint8_t)id, &h) ? "ok" : "range";
}

// Frame f of file id drawn at 0, 0 (no turn) over `under` into a w x h block of the output, for reading it back.
const uint16_t* asset_frame(int id, int f, int under) {
  const AssetHead* h = assetHead((uint8_t)(id & 1));
  if (!h) return nullptr;
  for (uint32_t i = 0; i < (uint32_t)h->w * h->h; i++) g_out[i] = (uint16_t)under;
  assetDraw((uint8_t)(id & 1), (uint16_t)f, 0, 0, 0, 0, {0, 0, (int16_t)h->w, (int16_t)h->h}, g_out);
  return g_out;
}

void set_companion(uint32_t tick) { g_frame.ms = tick * kCompanionTickMs; }   // the frame's clock at that walk tick
}

