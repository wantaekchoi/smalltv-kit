#include <unity.h>
#include <string.h>
#include "asset.h"
#include "crc32.h"
#include "screen_file.h"
#include "sprite_companion.h"

// Files are built here by a plain encoder (no row sharing); studio/asset.js shares rows and is checked against the
// same decoder through the wasm (test/page/asset_roundtrip.test.mjs).

static uint8_t g_file[kAssetIds][200000];
static uint32_t g_len[kAssetIds];
static int memRead(uint8_t id, uint32_t off, uint8_t* dst, uint16_t n) {
  if (off >= g_len[id]) return 0;
  uint32_t k = g_len[id] - off < n ? g_len[id] - off : n;
  memcpy(dst, g_file[id] + off, k);
  return (int)k;
}

static void put16(uint8_t* p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }
static void put32(uint8_t* p, uint32_t v) { put16(p, (uint16_t)v); put16(p + 2, (uint16_t)(v >> 16)); }

typedef uint8_t (*PixFn)(int f, int x, int y);
static uint32_t encode(uint8_t* o, int w, int h, int n, int ms, uint8_t flags, const uint16_t* pal, int nc, PixFn px) {
  memcpy(o, "STVA", 4); o[4] = 1; o[5] = flags; put16(o + 6, (uint16_t)w); put16(o + 8, (uint16_t)h);
  put16(o + 10, (uint16_t)n); put16(o + 12, (uint16_t)ms); o[14] = (uint8_t)nc; o[15] = 0;
  for (int i = 0; i < nc; i++) put16(o + 16 + 2 * i, pal[i]);
  uint32_t table = 16 + 2 * nc, at = table + 4u * n * h;
  for (int f = 0; f < n; f++)
    for (int y = 0; y < h; y++) {
      put32(o + table + 4u * (f * h + y), at);
      for (int x = 0; x < w;) {
        uint8_t v = px(f, x, y);
        int k = 1;
        while (x + k < w && k < 256 && px(f, x + k, y) == v) k++;
        o[at++] = (uint8_t)(k - 1); o[at++] = v;
        x += k;
      }
    }
  put32(o + at, crc32(o, at));
  return at + 4;
}

static uint8_t spritePx(int f, int x, int y) {
  return (kCompanionBits[f * (kCompanionPx * kCompanionPx / 4) + y * (kCompanionPx / 4) + x / 4] >> (6 - 2 * (x % 4))) & 3;
}
static const uint16_t kSpritePal[3] = {0, 0xF508, 0x3AD5};   // companion.cpp body #F0A040, line #3C5AA8

static bool load(uint8_t id, uint32_t len) {
  g_len[id] = len;
  AssetCheck c;
  c.add(g_file[id], len);
  AssetHead h;
  if (strcmp(c.end(&h), "ok") != 0) return false;
  return assetSet(id, &h);
}

void setUp() { assetSource(memRead); assetSet(kAssetFeature, nullptr); assetSet(kAssetPicture, nullptr); }
void tearDown() {}

void check_accepts_any_chunking_and_refuses_damage() {
  uint32_t n = encode(g_file[0], 36, 36, 6, 200, kAssetTransparent, kSpritePal, 3, spritePx);
  AssetCheck a, b;
  a.add(g_file[0], n);
  for (uint32_t i = 0; i < n; i += 7) b.add(g_file[0] + i, n - i < 7 ? n - i : 7);
  AssetHead ha, hb;
  TEST_ASSERT_EQUAL_STRING("ok", a.end(&ha));
  TEST_ASSERT_EQUAL_STRING("ok", b.end(&hb));
  TEST_ASSERT_EQUAL(36, ha.w); TEST_ASSERT_EQUAL(6, ha.n); TEST_ASSERT_EQUAL(3, ha.nc); TEST_ASSERT_EQUAL(n - 4, ha.size);
  uint8_t* f = g_file[0];
  auto why = [&](uint32_t len) { AssetCheck c; c.add(f, len); AssetHead h; return c.end(&h); };
  TEST_ASSERT_EQUAL_STRING("size", why(10));
  f[200] ^= 1; TEST_ASSERT_EQUAL_STRING("crc", why(n)); f[200] ^= 1;
  f[0] = 'X'; TEST_ASSERT_EQUAL_STRING("magic", why(n)); f[0] = 'S';
  f[4] = 2; TEST_ASSERT_EQUAL_STRING("version", why(n)); f[4] = 1;
  f[14] = 65; TEST_ASSERT_EQUAL_STRING("range", why(n)); f[14] = 3;
  TEST_ASSERT_EQUAL_STRING("ok", why(n));
}

void companion_over_the_box_is_refused() {
  static const uint16_t pal[1] = {0xFFFF};
  uint32_t n = encode(g_file[0], 37, 10, 1, 100, 0, pal, 1, [](int, int, int) -> uint8_t { return 0; });
  TEST_ASSERT_FALSE(load(kAssetFeature, n));
  TEST_ASSERT_NULL(assetHead(kAssetFeature));
  memcpy(g_file[1], g_file[0], n);
  TEST_ASSERT_TRUE(load(kAssetPicture, n));   // a picture may be any size up to the screen
}

// The built-in sprite as a file draws the same pixels as the built-in drawing, on every wall (every turn).
void file_companion_matches_built_in() {
  static uint16_t a[240 * 240], b[240 * 240];
  Screen s = {}; s.bg = 0x0010; s.n = 1; s.items[0].t = componentFind("companion");
  uint32_t n = encode(g_file[0], 36, 36, 6, 200, kAssetTransparent, kSpritePal, 3, spritePx);
  const uint32_t ticks[] = {0, 51, 102 + 30, 204 + 51, 306 + 40, 98 * 2};
  for (uint32_t t : ticks) {
    assetSet(kAssetFeature, nullptr);
    Frame f = {}; f.ms = t * kCompanionTickMs;
    CompanionPlace pl = companionPlace(t);
    screenRender(s, f, {0, 0, 240, 240}, a);
    TEST_ASSERT_TRUE(load(kAssetFeature, n));
    for (int i = 0; i < 240 * 240; i++) b[i] = s.bg;
    assetDraw(kAssetFeature, pl.pose, pl.x, pl.y, pl.rot, kCompanionPx, {0, 0, 240, 240}, b);
    TEST_ASSERT_EQUAL_MEMORY(a, b, sizeof a);
  }
}

// With a file the pose is the file's frame on the companion tick: 200 ms ticks, 400 ms frames, 3 frames.
void file_companion_frames_follow_the_tick() {
  static const uint16_t pal[2] = {0, 0xFFFF};
  uint32_t n = encode(g_file[0], 8, 8, 3, 400, kAssetTransparent, pal, 2, [](int, int, int) -> uint8_t { return 1; });
  TEST_ASSERT_TRUE(load(kAssetFeature, n));
  const uint8_t want[] = {0, 0, 1, 1, 2, 2, 0, 0};
  for (uint32_t t = 0; t < 8; t++) TEST_ASSERT_EQUAL(want[t], companionPlace(t).pose);
  AssetHead h = *assetHead(kAssetFeature);
  h.flags |= kAssetOnce;
  TEST_ASSERT_EQUAL(2, assetFrameAt(h, 400 * 50));
}

static uint8_t picPx(int f, int x, int y) { return (uint8_t)((f + x / 10 + y / 10) % 4); }

// A picture item: frame 0 at x, y, drawn the same in bands as in one go, clipped at the screen edge; bg elsewhere.
void picture_item_bands_and_clip() {
  static const uint16_t pal[4] = {0xF800, 0x07E0, 0x001F, 0xFFFF};
  uint32_t n = encode(g_file[1], 200, 120, 2, 100, 0, pal, 4, picPx);
  TEST_ASSERT_TRUE(load(kAssetPicture, n));
  const char* js = "{\"v\":1,\"bg\":\"#000000\",\"items\":[{\"t\":\"picture\",\"x\":60,\"y\":130}]}";
  Screen s;
  TEST_ASSERT_EQUAL((int)ScrErr::Ok, (int)screenParse(js, strlen(js), &s));
  TEST_ASSERT_EQUAL(60, s.items[0].x); TEST_ASSERT_EQUAL(130, s.items[0].y);
  Rect box = componentBox(s.items[0]);
  TEST_ASSERT_EQUAL(180, box.w); TEST_ASSERT_EQUAL(110, box.h);   // clipped to the screen
  static uint16_t full[240 * 240], band[kTilePx], split[240 * 240];
  Frame f = {};
  screenRender(s, f, {0, 0, 240, 240}, full);
  for (int16_t y = 0; y < 240; y += kTileRows) {
    screenRender(s, f, {0, y, 240, kTileRows}, band);
    memcpy(split + y * 240, band, sizeof band);
  }
  TEST_ASSERT_EQUAL_MEMORY(full, split, sizeof full);
  for (int y = 0; y < 240; y++)
    for (int x = 0; x < 240; x++) {
      bool in = x >= 60 && y >= 130;
      TEST_ASSERT_EQUAL_HEX16(in ? pal[picPx(0, x - 60, y - 130)] : 0, full[y * 240 + x]);
    }
  Rect out[4];
  TEST_ASSERT_EQUAL(0, screenDirty(s, f, f, out, 4));   // a still picture is never dirty
}

// A broken run (index past the palette) or an offset past the file stops that row; nothing outside is written.
void damaged_rows_stay_inside() {
  static const uint16_t pal[2] = {0x1111, 0x2222};
  uint32_t n = encode(g_file[1], 16, 4, 1, 100, 0, pal, 2, [](int, int x, int) -> uint8_t { return x < 8 ? 0 : 1; });
  uint32_t table = 16 + 4;
  uint8_t* f = g_file[1];
  uint32_t r1 = f[table + 4] | f[table + 5] << 8;
  f[r1 + 1] = 9;                         // row 1: first run's index out of range
  put32(f + table + 8, 0xFFFFFF00);      // row 2: offset past the end
  put32(f + n - 4, crc32(f, n - 4));
  TEST_ASSERT_TRUE(load(kAssetPicture, n));
  static uint16_t buf[18 * 6];
  for (auto& p : buf) p = 0x7777;
  assetDraw(kAssetPicture, 0, 1, 1, 0, 0, {0, 0, 18, 6}, buf);
  TEST_ASSERT_EQUAL_HEX16(0x1111, buf[1 * 18 + 1]); TEST_ASSERT_EQUAL_HEX16(0x2222, buf[1 * 18 + 16]);
  TEST_ASSERT_EQUAL_HEX16(0x7777, buf[2 * 18 + 1]); TEST_ASSERT_EQUAL_HEX16(0x7777, buf[3 * 18 + 16]);
  TEST_ASSERT_EQUAL_HEX16(0x1111, buf[4 * 18 + 1]);
  TEST_ASSERT_EQUAL_HEX16(0x7777, buf[0]); TEST_ASSERT_EQUAL_HEX16(0x7777, buf[5 * 18 + 17]);
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(check_accepts_any_chunking_and_refuses_damage);
  RUN_TEST(companion_over_the_box_is_refused);
  RUN_TEST(file_companion_matches_built_in);
  RUN_TEST(file_companion_frames_follow_the_tick);
  RUN_TEST(picture_item_bands_and_clip);
  RUN_TEST(damaged_rows_stay_inside);
  return UNITY_END();
}
