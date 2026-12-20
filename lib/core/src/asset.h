#pragma once
#include <stdint.h>
#include "render.h"

// Picture files made by the studio (studio/asset.js, docs/reference/asset-format.md): palette + RLE rows, a frame is a table
// of row offsets, so a row that did not change since an earlier frame (or repeats anywhere) is stored once.
// The renderer streams rows straight from the file into the tile band: no frame buffer, no allocation.
// Little-endian:
//   0 "STVA"  4 version (1)  5 flags (kAssetTransparent, kAssetOnce)  6 w  8 h  10 n (frames)  12 ms per frame
//   14 nc (colors, 1..kAssetMaxColors)  15 0
//   16 palette: nc x RGB565
//   16 + 2nc: rows: n*h x uint32, the file offset of frame f row y's runs at (f*h + y)
//   then runs: (count - 1, index) byte pairs, w pixels per row
//   last 4 bytes: crc32 (crc32.h) of everything before
static constexpr uint32_t kAssetHeadB = 16;
static constexpr uint16_t kAssetMaxW = 240, kAssetMaxH = 240, kAssetMaxFrames = 255;
static constexpr uint8_t kAssetMaxColors = 64;
static constexpr uint32_t kAssetMaxFileB = 262144;   // the studio refuses to save more
enum : uint8_t { kAssetTransparent = 1, kAssetOnce = 2 };   // index 0 not drawn; stop on the last frame
// Slots: kAssetFeature is the one a feature claims in its feature.json, kAssetPicture the core's picture component.
enum : uint8_t { kAssetFeature = 0, kAssetPicture = 1, kAssetIds = 2 };
// Generated (tools/features.py): each slot's name (file /<name>.stv, POST /api/asset part, DELETE ?name=; "" = the
// feature slot is unclaimed) and the largest w and h its file may have.
extern const char kAssetName[kAssetIds][16] PROGMEM;
extern const uint16_t kAssetMaxPx[kAssetIds] PROGMEM;

struct AssetHead { uint16_t w, h, n, ms; uint8_t nc, flags; uint32_t size; };   // size: bytes before the crc

// Checks a file streamed through add() in any chunking (an upload, or the file read back at boot).
struct AssetCheck {
  uint32_t got = 0, crc = 0;
  uint8_t head[kAssetHeadB] = {}, tail[4] = {};   // tail: ring of the last 4 bytes at got % 4
  void add(const uint8_t* p, uint32_t n);
  // "ok" and *out filled, or why not: "size", "crc", "magic", "version", "range".
  const char* end(AssetHead* out) const;
};

// Reads n bytes at off of file id into dst; returns the count read (short or negative at the end or on an error).
typedef int (*AssetRead)(uint8_t id, uint32_t off, uint8_t* dst, uint16_t n);
void assetSource(AssetRead r);
// Head of a checked file, or nullptr: no file (the feature draws its built-in look, a picture draws nothing).
// A file over its slot's kAssetMaxPx in w or h is refused (false).
bool assetSet(uint8_t id, const AssetHead* h);
const AssetHead* assetHead(uint8_t id);
// Frame shown ms after the start: looped, or held on the last with kAssetOnce.
uint16_t assetFrameAt(const AssetHead& h, uint32_t ms);
// Frame f of file id: its pixel (sx, sy) at box pixel (ox + sx, oy + sy) of a box x, y, box x box, the box turned
// counter-clockwise by rot (0, 90, 180, 270); ox = (box - w) / 2, oy = box - h (feet down).
// box 0: no turn, the pixel at (x + sx, y + sy). Only pixels inside area are written.
void assetDraw(uint8_t id, uint16_t f, int16_t x, int16_t y, uint16_t rot, int16_t box, Rect area, uint16_t* buf);
