#include "asset.h"
#include "crc32.h"

namespace {
uint16_t le16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }
uint32_t le32(const uint8_t* p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

AssetRead g_read;
AssetHead g_head[kAssetIds];
bool g_has[kAssetIds];
}  // namespace

void AssetCheck::add(const uint8_t* p, uint32_t n) {
  for (uint32_t i = 0; i < n; i++, got++) {   // byte by byte: chunk edges may fall anywhere
    if (got > kAssetMaxFileB) continue;
    if (got < kAssetHeadB) head[got] = p[i];
    if (got >= 4) crc = crc32Add(crc, &tail[got % 4], 1);   // the last 4 bytes are the crc
    tail[got % 4] = p[i];
  }
}

const char* AssetCheck::end(AssetHead* out) const {
  if (got < kAssetHeadB + 4 || got > kAssetMaxFileB) return "size";
  if (head[0] != 'S' || head[1] != 'T' || head[2] != 'V' || head[3] != 'A') return "magic";
  if (head[4] != 1) return "version";
  AssetHead h{};
  h.flags = head[5]; h.w = le16(head + 6); h.h = le16(head + 8); h.n = le16(head + 10); h.ms = le16(head + 12);
  h.nc = head[14]; h.size = got - 4;
  if (!h.w || h.w > kAssetMaxW || !h.h || h.h > kAssetMaxH || !h.n || h.n > kAssetMaxFrames || !h.ms ||
      !h.nc || h.nc > kAssetMaxColors)
    return "range";
  if (h.size < kAssetHeadB + 2u * h.nc + 4u * h.n * h.h) return "size";   // runs past the table: the decoder checks
  uint8_t c[4];
  for (int k = 0; k < 4; k++) c[k] = tail[(got + k) % 4];   // oldest first
  if (le32(c) != crc) return "crc";
  *out = h;
  return "ok";
}

void assetSource(AssetRead r) { g_read = r; }

bool assetSet(uint8_t id, const AssetHead* h) {
  if (id >= kAssetIds) return false;
  g_has[id] = false;
  if (!h) return true;
  uint16_t max = pgm_read_word(&kAssetMaxPx[id]);
  if (h->w > max || h->h > max) return false;
  g_head[id] = *h;
  g_has[id] = true;
  return true;
}

const AssetHead* assetHead(uint8_t id) { return id < kAssetIds && g_has[id] && g_read ? &g_head[id] : nullptr; }

uint16_t assetFrameAt(const AssetHead& h, uint32_t ms) {
  uint32_t k = ms / h.ms;
  if (h.flags & kAssetOnce) return (uint16_t)(k < h.n ? k : h.n - 1u);
  return (uint16_t)(k % h.n);
}

void assetDraw(uint8_t id, uint16_t f, int16_t x, int16_t y, uint16_t rot, int16_t box, Rect area, uint16_t* buf) {
  const AssetHead* hp = assetHead(id);
  if (!hp || f >= hp->n) return;
  const AssetHead& h = *hp;
  uint16_t pal[kAssetMaxColors];
  uint8_t* pb = (uint8_t*)pal;
  if (g_read(id, kAssetHeadB, pb, (uint16_t)(2 * h.nc)) != 2 * h.nc) return;
  for (int i = 0; i < h.nc; i++) pal[i] = le16(pb + 2 * i);   // in place: entry i is read before it is written
  const bool clear = h.flags & kAssetTransparent;
  const int32_t n = box - 1, ox = box ? (box - h.w) / 2 : 0, oy = box ? box - h.h : 0;
  const int32_t ax1 = area.x + area.w, ay1 = area.y + area.h;
  const uint32_t table = kAssetHeadB + 2u * h.nc;
  for (int32_t sy = 0; sy < h.h; sy++) {
    int32_t by = oy + sy;
    // Each turn fixes one screen coordinate per sprite row: skip the rows that miss the area.
    int32_t fixed = rot == 90 ? x + by : rot == 180 ? y + n - by : rot == 270 ? x + n - by : y + by;
    bool alongY = rot == 0 || rot == 180;
    if (alongY ? (fixed < area.y || fixed >= ay1) : (fixed < area.x || fixed >= ax1)) continue;
    uint8_t ob[4];
    if (g_read(id, table + 4u * ((uint32_t)f * h.h + sy), ob, 4) != 4) return;
    uint32_t off = le32(ob);
    uint8_t rb[64];
    int got = 0, at = 0;
    for (int32_t sx = 0; sx < h.w;) {
      if (at + 2 > got) {   // refill; a pair never straddles a refill because reads start at a pair
        if (off >= h.size) break;
        uint32_t left = h.size - off;
        got = g_read(id, off, rb, (uint16_t)(left < sizeof rb ? left : sizeof rb));
        at = 0;
        if (got < 2) break;
        got &= ~1;
        off += (uint32_t)got;
      }
      int32_t len = rb[at] + 1;
      uint8_t idx = rb[at + 1];
      at += 2;
      if (idx >= h.nc) break;
      if (clear && idx == 0) { sx += len; continue; }
      uint16_t c = pal[idx];
      for (int32_t e = sx + len < h.w ? sx + len : h.w; sx < e; sx++) {
        int32_t bx = ox + sx, X, Y;
        switch (rot) {
          case 90: X = fixed; Y = y + n - bx; break;
          case 180: X = x + n - bx; Y = fixed; break;
          case 270: X = fixed; Y = y + bx; break;
          default: X = x + bx; Y = fixed; break;
        }
        if (X >= area.x && X < ax1 && Y >= area.y && Y < ay1) buf[(Y - area.y) * area.w + (X - area.x)] = c;
      }
    }
  }
}
