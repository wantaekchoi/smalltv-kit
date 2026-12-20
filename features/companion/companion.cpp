#include "companion.h"
#include "asset.h"
// Another picture: a feature in custom_features with a companion_sprite.h (tools/gen_sprite.py ASSETS DIR BODY LINE,
// docs/make/personal.md) replaces the built-in sprite and its two colours; the walk, box and poses stay.
#if __has_include("companion_sprite.h")
#include "companion_sprite.h"
#else
#include "sprite_companion.h"
#define COMPANION_BODY_RGB 0xF0A040   // cabinet amber, and the face lit on the screen
#define COMPANION_LINE_RGB 0x3C5AA8   // outline and screen blue, seen on a black or navy bg and against the body
#define COMPANION_BODY_LIGHT_RGB 0xD98A2B   // the body on a light screen (render.h uiLight): a deeper amber, to stand off white
#endif
#ifndef COMPANION_BODY_LIGHT_RGB   // another picture's body, either theme
#define COMPANION_BODY_LIGHT_RGB COMPANION_BODY_RGB
#endif

namespace {
constexpr uint16_t rgb(uint32_t c) { return (uint16_t)(((c >> 8) & 0xF800) | ((c >> 5) & 0x07E0) | ((c & 0xFF) >> 3)); }
constexpr uint16_t kCompanionBody = rgb(COMPANION_BODY_RGB), kCompanionBodyLight = rgb(COMPANION_BODY_LIGHT_RGB),
                   kCompanionLine = rgb(COMPANION_LINE_RGB);

// Pose 0..5 of the sprite at the item's box; transparent pixels keep what is under. A pose out of range draws 0.
// The sprite turned by the place's rot, by mapping each box pixel back to a sprite pixel.
void drawCompanion(const Frame& f, Rect area, uint16_t* buf) {
  CompanionPlace pl = companionPlace(f.ms / kCompanionTickMs);
  if (assetHead(kAssetFeature)) { assetDraw(kAssetFeature, pl.pose, pl.x, pl.y, pl.rot, kCompanionPx, area, buf); return; }
  const uint8_t* bits = kCompanionBits + (uint32_t)pl.pose * (kCompanionPx * kCompanionPx / 4);
  Rect r = clipRect({pl.x, pl.y, kCompanionPx, kCompanionPx}, area);
  const int32_t n = kCompanionPx - 1;
  const uint16_t body = uiLight() ? kCompanionBodyLight : kCompanionBody;
  for (int32_t y = r.y; y < r.y + r.h; y++) {
    for (int32_t x = r.x; x < r.x + r.w; x++) {
      int32_t dx = x - pl.x, dy = y - pl.y, sx, sy;
      switch (pl.rot) {
        case 90: sx = n - dy; sy = dx; break;
        case 180: sx = n - dx; sy = n - dy; break;
        case 270: sx = dy; sy = n - dx; break;
        default: sx = dx; sy = dy; break;
      }
      uint8_t v = (pgm_read_byte(bits + sy * (kCompanionPx / 4) + sx / 4) >> (6 - 2 * (sx % 4))) & 3;
      if (v) buf[(y - area.y) * area.w + (x - area.x)] = v == 1 ? body : kCompanionLine;
    }
  }
}

Rect companionBox(const Item&) { return {0, kCompanionMaxY, kCompanionPx, kCompanionPx}; }   // where it stands at tick 0 (the studio)
// Moved or changed pose: the old and the new box together.
uint8_t companionDirty(const Item&, uint16_t, const Frame& prev, const Frame& cur, Rect* out, Rect* span) {
  CompanionPlace a = companionPlace(prev.ms / kCompanionTickMs), b = companionPlace(cur.ms / kCompanionTickMs);
  if (a.x == b.x && a.y == b.y && a.rot == b.rot && a.pose == b.pose) return 0;
  *out = *span = cover({a.x, a.y, kCompanionPx, kCompanionPx}, {b.x, b.y, kCompanionPx, kCompanionPx});
  return 1;
}
void companionDraw(const Item&, const Frame& f, uint16_t, Rect area, uint16_t* buf) { drawCompanion(f, area, buf); }
}  // namespace

CompanionPlace companionPlace(uint32_t tick) {
  static const uint8_t kEvent[3] = {3, 5, 4};   // hover, excited (the jump), click
  int32_t d = (int32_t)(tick * (uint32_t)kCompanionStepPx % (uint32_t)kCompanionPerimeter);
  CompanionPlace p;
  if (d < kCompanionMaxX) p = {(int16_t)d, kCompanionMaxY, 0, 0};   // bottom, left to right
  else if ((d -= kCompanionMaxX) < kCompanionMaxY) p = {kCompanionMaxX, (int16_t)(kCompanionMaxY - d), 90, 0};   // right wall, up
  else if ((d -= kCompanionMaxY) < kCompanionMaxX) p = {(int16_t)(kCompanionMaxX - d), 0, 180, 0};   // top, right to left
  else p = {0, (int16_t)(d - kCompanionMaxX), 270, 0};   // left wall, down
  uint8_t q = (uint8_t)(tick / kCompanionPoseTicks % kCompanionCycle);
  if (const AssetHead* h = assetHead(kAssetFeature)) p.pose = (uint8_t)assetFrameAt(*h, tick * kCompanionTickMs);   // n <= 255
  else if (q >= kCompanionCycle - 3) p.pose = kEvent[q - (kCompanionCycle - 3)];
  else p.pose = q % 6 == 5 ? 2 : q & 1;   // idle: alternate 0 and 1, now and then 2
  return p;
}

SMALLTV_COMPONENT(companion) = {"companion\0tomato", kKeyT, kKeyT,
                                kCompOnce | kCompBoxed | kCompThemed, (uint16_t)kCompanionTickMs,   // a light screen: a darker body
                                companionBox, companionDirty, companionDraw, nullptr};   // "tomato": its old name
